#pragma once

#include <chrono>
#include <ctime>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>

#include "ResultadosFases.hpp"
#include "third_party/json.hpp"

// Construye el JSON que se manda al backend.
namespace cargas_cloud {

// Etiquetas de fase
inline constexpr const char* kFase01 = "fase_01";
inline constexpr const char* kFase02 = "fase_02";
inline constexpr const char* kFase03 = "fase_03";
inline constexpr const char* kFase04 = "fase_04";

// Parametros de entrada por fase
struct ParametrosFase01 { int         tipo_salida;     float       umbral_minutos;    };
struct ParametrosFase02 { int         tipo_llegada;    float       umbral_minutos;    };
struct ParametrosFase03 { std::string columna;         std::string operacion;         };
struct ParametrosFase04 { std::string tipo_aero;       int         umbral_min_vuelos; };

// Conversion a JSON de los parametros
inline nlohmann::json aJson(const ParametrosFase01& p) {
    return { {"tipo_salida", p.tipo_salida}, {"umbral_minutos", p.umbral_minutos} };
}
inline nlohmann::json aJson(const ParametrosFase02& p) {
    return { {"tipo_llegada", p.tipo_llegada}, {"umbral_minutos", p.umbral_minutos} };
}
inline nlohmann::json aJson(const ParametrosFase03& p) {
    return { {"columna", p.columna}, {"operacion", p.operacion} };
}
inline nlohmann::json aJson(const ParametrosFase04& p) {
    return { {"tipo_aero", p.tipo_aero}, {"umbral_min_vuelos", p.umbral_min_vuelos} };
}

// Conversion a JSON de los resultados de cada fase
inline nlohmann::json aJson(const ResultadoFase01& r) {
    nlohmann::json muestras = nlohmann::json::array();
    for (const auto& m : r.muestras)
        muestras.push_back({ {"hilo_id", m.first}, {"retraso_minutos", m.second} });
    return {
        {"registros_total", r.registros_total},
        {"muestras",        std::move(muestras)},
        {"truncado",        r.truncado}
    };
}

inline nlohmann::json aJson(const ResultadoFase02& r) {
    nlohmann::json muestras = nlohmann::json::array();
    for (const auto& m : r.muestras)
        muestras.push_back({ {"matricula", m.first}, {"retraso_minutos", m.second} });
    return {
        {"aviones_total", r.aviones_total},
        {"muestras",      std::move(muestras)},
        {"truncado",      r.truncado}
    };
}

inline nlohmann::json aJson(const ResultadoFase03& r) {
    const bool coinciden = (r.simple == r.basica
                         && r.basica == r.intermedia
                         && r.intermedia == r.reduccion);
    return {
        {"valor_simple",     r.simple},
        {"valor_basica",     r.basica},
        {"valor_intermedia", r.intermedia},
        {"valor_reduccion",  r.reduccion},
        {"coinciden",        coinciden}
    };
}

inline nlohmann::json aJson(const ResultadoFase04& r) {
    nlohmann::json ranking = nlohmann::json::array();
    for (const auto& e : r.ranking)
        ranking.push_back({ {"codigo", e.codigo}, {"ocurrencias", e.ocurrencias} });
    return {
        {"aeropuertos_unicos_total", r.aeropuertos_unicos_total},
        {"aeropuertos_filtrados",    r.aeropuertos_filtrados},
        {"ranking",                  std::move(ranking)}
    };
}

// Sobre común que se manda en cada peticion
struct Sobre {
    std::string        usuario;
    std::string        ts_cliente;    // fecha UTC en ISO-8601
    std::string        fase;          // kFaseNN
    std::optional<int> duracion_ms;   // opcional
    nlohmann::json     parametros;
    nlohmann::json     resultados;
};

inline nlohmann::json aJson(const Sobre& s) {
    nlohmann::json j = {
        {"usuario",     s.usuario},
        {"ts_cliente",  s.ts_cliente},
        {"fase",        s.fase},
        {"parametros",  s.parametros},
        {"resultados",  s.resultados}
    };
    if (s.duracion_ms.has_value())
        j["duracion_ms"] = *s.duracion_ms;
    return j;
}

// Devuelve la fecha actual en UTC con formato ISO-8601 (con milisegundos)
inline std::string ahoraIsoUtc() {
    using namespace std::chrono;
    const auto now    = system_clock::now();
    const auto t      = system_clock::to_time_t(now);
    const auto millis = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    std::ostringstream os;
    os << std::put_time(&tm, "%Y-%m-%dT%H:%M:%S")
       << '.' << std::setw(3) << std::setfill('0') << millis.count() << 'Z';
    return os.str();
}

// Comprueba que el usuario solo contenga letras, numeros, guion y guion bajo.
inline bool usuarioValido(const std::string& u) {
    if (u.empty()) return false;
    for (char c : u) {
        const bool ok = (c >= 'A' && c <= 'Z')
                     || (c >= 'a' && c <= 'z')
                     || (c >= '0' && c <= '9')
                     || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

}
