#include "../../include/AnalizadorCSV.hpp"

// Aligeramos windows.h y quitamos sus macros min/max
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <charconv>  // from_chars (rapido y sin excepciones)
#include <cmath>     // para NaN
#include <future>    // hilos con resultado
#include <vector>
#include <stdexcept>
#include <thread>

// Indices de las columnas en el CSV
#define COL_MATRICULA 3
#define COL_ID_ORIGEN 5
#define COL_AEROPUERTO_ORIGEN 6
#define COL_ID_DESTINO 7
#define COL_AEROPUERTO_DESTINO 8
#define COL_RETRASO_SALIDA 10
#define COL_RETRASO_LLEGADA 12
#define COL_RETRASO_METEO 13

AnalizadorCSV::AnalizadorCSV(const std::string& rutaCSV)
    : handleArchivo(INVALID_HANDLE_VALUE), handleMapa(NULL), direccionMapa(nullptr), tamanoArchivo(0) {

    // Abrimos el CSV en solo lectura
    handleArchivo = CreateFileA(rutaCSV.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (handleArchivo == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("No se pudo abrir el CSV. Error: " + std::to_string(GetLastError()));
    }

    LARGE_INTEGER size;
    GetFileSizeEx(handleArchivo, &size);
    tamanoArchivo = static_cast<size_t>(size.QuadPart);

    if (tamanoArchivo == 0) return;

    // Mapeamos el archivo en memoria para no leerlo byte a byte
    handleMapa = CreateFileMappingA(handleArchivo, NULL, PAGE_READONLY, 0, 0, NULL);
    if (handleMapa == NULL) {
        CloseHandle(handleArchivo);
        throw std::runtime_error("Imposible crear mapa de memoria.");
    }

    direccionMapa = static_cast<const char*>(MapViewOfFile(handleMapa, FILE_MAP_READ, 0, 0, 0));
    if (direccionMapa == nullptr) {
        CloseHandle(handleMapa);
        CloseHandle(handleArchivo);
        throw std::runtime_error("Imposible mapear la vista del archivo.");
    }
}

// Libera los handles que abrimos en el constructor
AnalizadorCSV::~AnalizadorCSV() {
    if (direccionMapa) UnmapViewOfFile(direccionMapa);
    if (handleMapa) CloseHandle(handleMapa);
    if (handleArchivo != INVALID_HANDLE_VALUE) CloseHandle(handleArchivo);
}

// Parser de string -> float casero. Devuelve NaN si esta vacio o tiene caracteres raros.
float AnalizadorCSV::charAFloat(const char* inicio, size_t tamano) {
    if (tamano == 0) return std::nanf("");
    if (tamano == 1 && (inicio[0] == '-' || inicio[0] == '.')) return std::nanf("");

    float resultado = 0.0f;
    float fraccion = 1.0f;       // se va multiplicando por 0.1 en los decimales
    bool negativo = false;
    bool tieneDecimal = false;

    size_t i = 0;
    if (inicio[0] == '-') {
        negativo = true;
        i = 1;
    }

    for (; i < tamano; ++i) {
        if (inicio[i] == '.') {
            if (tieneDecimal) return std::nanf(""); // dos puntos -> entrada corrupta
            tieneDecimal = true;
            continue;
        }

        // Si no es un digito ASCII, fuera
        if (inicio[i] < '0' || inicio[i] > '9') return std::nanf("");

        if (tieneDecimal) {
            fraccion *= 0.1f;
            resultado += (inicio[i] - '0') * fraccion;
        }
        else {
            resultado = resultado * 10.0f + (inicio[i] - '0');
        }
    }
    return negativo ? -resultado : resultado;
}

EstructuraBD AnalizadorCSV::analizar() {
    EstructuraBD bd;
    if (tamanoArchivo == 0 || direccionMapa == nullptr) return bd;

    unsigned numHilos = std::thread::hardware_concurrency();
    if (numHilos == 0) numHilos = 8; // por si acaso

    const char* inicioDatos = direccionMapa;
    const char* finArchivo = direccionMapa + tamanoArchivo;
    // Saltar la cabecera
    while (inicioDatos < finArchivo && *inicioDatos != '\n') inicioDatos++;
    if (inicioDatos < finArchivo) inicioDatos++;

    size_t tamanoBD = finArchivo - inicioDatos;
    if (tamanoBD == 0) return bd;

    // Dividimos el fichero en trozos, uno por hilo
    size_t tamanoChunk = tamanoBD / numHilos;

    std::vector<std::future<EstructuraBD>> futuros;

    for (unsigned i = 0; i < numHilos; ++i) {
        const char* inicioChunk = inicioDatos + i * tamanoChunk;

        // El ultimo hilo llega hasta el final del archivo
        const char* finChunk = (i == numHilos - 1) ? finArchivo : inicioChunk + tamanoChunk;

        futuros.push_back(std::async(std::launch::async, [this, inicioChunk, finChunk, finArchivo, i, numHilos]() {
            EstructuraBD bdHilo;

            // Reservamos un poco mas para tener margen
            bdHilo.reservarEspacio((1250000 / numHilos) + 10000);
            const char* p = inicioChunk;

            // Si no somos el primer hilo, saltamos hasta el siguiente '\n' para no cortar una linea por la mitad.
            if (i != 0) {
                while (p < finArchivo && *p != '\n') p++;
                if (p < finArchivo) p++;
            }

            while (p < finChunk) {
                float c_sal = std::nanf("");
                float c_lle = std::nanf("");
                float c_met = std::nanf("");
                int id_org = 0;
                int id_dst = 0;
                uint32_t id_matricula = 0;

                int iColumna = 0;
                const char* inicioItem = p;

                // Recorremos la linea quedandonos solo con las columnas que nos interesan
                while (p < finArchivo) {
                    if (*p == ',' || *p == '\n' || *p == '\r') {
                        size_t tamanoItem = p - inicioItem;

                        switch (iColumna) {
                            case COL_ID_ORIGEN: {
                                if (tamanoItem > 0) {
                                    int val = 0;
                                    auto res = std::from_chars(inicioItem, inicioItem + tamanoItem, val);
                                    if (res.ec == std::errc()) id_org = val;
                                }
                                break;
                            }
                            case COL_ID_DESTINO: {
                                if (tamanoItem > 0) {
                                    int val = 0;
                                    auto res = std::from_chars(inicioItem, inicioItem + tamanoItem, val);
                                    if (res.ec == std::errc()) id_dst = val;
                                }
                                break;
                            }
                            case COL_AEROPUERTO_ORIGEN: {
                                // El id viene antes (col 5 -> 6) asi que ya lo tenemos
                                if (tamanoItem > 0 && id_org != 0) {
                                    bdHilo.mapa_aeropuertos[id_org] = std::string(inicioItem, tamanoItem);
                                }
                                break;
                            }
                            case COL_AEROPUERTO_DESTINO: {
                                // Lo mismo para el destino (7 -> 8)
                                if (tamanoItem > 0 && id_dst != 0) {
                                    bdHilo.mapa_aeropuertos[id_dst] = std::string(inicioItem, tamanoItem);
                                }
                                break;
                            }
                            case COL_MATRICULA: {
                                // Le hacemos un hash a la matricula para que quepa en un uint32 y se pueda subir a la GPU
                                uint32_t h = 2166136261u;
                                for (size_t k = 0; k < tamanoItem; ++k) {
                                    h ^= static_cast<unsigned char>(inicioItem[k]);
                                    h *= 16777619u;
                                }
                                id_matricula = h;
                                // Guardamos hash -> matricula original para devolverla luego al Cloud
                                if (tamanoItem > 0 && bdHilo.mapa_matriculas.find(h) == bdHilo.mapa_matriculas.end()) {
                                    bdHilo.mapa_matriculas.emplace(h, std::string(inicioItem, tamanoItem));
                                }
                                break;
                            }
                            case COL_RETRASO_SALIDA:  c_sal = charAFloat(inicioItem, tamanoItem); break;
                            case COL_RETRASO_LLEGADA: c_lle = charAFloat(inicioItem, tamanoItem); break;
                            case COL_RETRASO_METEO:   c_met = charAFloat(inicioItem, tamanoItem); break;
                        }

                        // Fin de linea
                        if (*p == '\n' || *p == '\r') {
                            if (*p == '\r' && (p + 1 < finArchivo) && *(p + 1) == '\n') p++; // CRLF
                            p++;
                            break;
                        }

                        iColumna++;
                        p++;
                        inicioItem = p;
                    } else {
                        p++;
                    }
                }

                // Volcado al chunk local del hilo
                bdHilo.retraso_salida.push_back(c_sal);
                bdHilo.retraso_llegada.push_back(c_lle);
                bdHilo.retraso_meteo.push_back(c_met);
                bdHilo.matricula.push_back(id_matricula);
                bdHilo.id_origen.push_back(id_org);
                bdHilo.id_destino.push_back(id_dst);
            }
            return bdHilo;
            }));
    }


    // Juntamos los resultados de los hilos. Primero contamos para reservar de golpe.
    size_t registrosTotales = 0;
    std::vector<EstructuraBD> resultados;
    for (auto& f : futuros) {
        resultados.push_back(f.get());
        registrosTotales += resultados.back().retraso_salida.size();
    }

    bd.reservarEspacio(registrosTotales);

    for (auto& bdHilo : resultados) {
        bd.retraso_salida.insert(bd.retraso_salida.end(), bdHilo.retraso_salida.begin(), bdHilo.retraso_salida.end());
        bd.retraso_llegada.insert(bd.retraso_llegada.end(), bdHilo.retraso_llegada.begin(), bdHilo.retraso_llegada.end());
        bd.retraso_meteo.insert(bd.retraso_meteo.end(), bdHilo.retraso_meteo.begin(), bdHilo.retraso_meteo.end());
        bd.matricula.insert(bd.matricula.end(), bdHilo.matricula.begin(), bdHilo.matricula.end());
        bd.id_origen.insert(bd.id_origen.end(), bdHilo.id_origen.begin(), bdHilo.id_origen.end());
        bd.id_destino.insert(bd.id_destino.end(), bdHilo.id_destino.begin(), bdHilo.id_destino.end());

        // Fusion de los mapas
        for (const auto& par : bdHilo.mapa_aeropuertos) {
            bd.mapa_aeropuertos[par.first] = par.second;
        }
        for (const auto& par : bdHilo.mapa_matriculas) {
            bd.mapa_matriculas.emplace(par.first, par.second);
        }
    }

    return bd;
}
