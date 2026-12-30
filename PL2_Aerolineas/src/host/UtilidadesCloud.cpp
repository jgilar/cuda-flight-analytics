#include "../../include/UtilidadesCloud.hpp"

#include <iostream>
#include <string>

namespace utilidades_cloud {

namespace {

// Pasa a minusculas para aceptar respuestas tipo "S", "Si", "YES"...
std::string aMinusculasAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    }
    return s;
}

bool esSi(const std::string& crudo) {
    std::string s = aMinusculasAscii(crudo);
    // Quitamos espacios y \r al final por si acaso.
    while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    return s == "s" || s == "si" || s == "sí" || s == "y" || s == "yes";
}

} // namespace

std::string pedir_usuario(std::string& cache) {
    while (true) {
        if (cache.empty()) {
            std::cout << "  [>] Introduzca un nombre de usuario (alfanumerico, _-, 1..64): ";
        } else {
            std::cout << "  [>] Usuario [" << cache << "] (ENTER para reutilizar): ";
        }

        std::string in;
        std::getline(std::cin, in);

        if (in.empty() && !cache.empty()) {
            return cache;
        }
        if (cargas_cloud::usuarioValido(in)) {
            cache = in;
            return cache;
        }
        std::cout << "  [!] Usuario invalido. Caracteres permitidos: A-Z a-z 0-9 _ -, hasta 64.\n";
    }
}

void preguntarYSubir(ClienteCloud& cliente,
                     const std::string& fase,
                     const nlohmann::json& parametros_json,
                     const nlohmann::json& resultados_json,
                     std::string& cache_usuario,
                     int duracion_ms) {
    std::cout << "\n  [?] Subir resultados al Cloud? (s/n): ";
    std::string resp;
    std::getline(std::cin, resp);

    if (!esSi(resp)) {
        return;
    }

    const std::string usuario = pedir_usuario(cache_usuario);

    cargas_cloud::Sobre sobre;
    sobre.usuario     = usuario;
    sobre.ts_cliente  = cargas_cloud::ahoraIsoUtc();
    sobre.fase        = fase;
    if (duracion_ms >= 0) sobre.duracion_ms = duracion_ms;
    sobre.parametros  = parametros_json;
    sobre.resultados  = resultados_json;

    const nlohmann::json cuerpo = cargas_cloud::aJson(sobre);

    std::string err;
    if (cliente.enviarEjecucion(cuerpo, &err)) {
        std::cout << "  [OK] subido exitosamente.\n";
    } else {
        std::cerr << "  [ERR] " << err << "\n";
    }
}

}
