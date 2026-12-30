#include <iostream>
#include <string>
#include <chrono>
#include <iomanip>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <sstream>
#include <cuda_runtime_api.h>
#include <filesystem>

#include "../../include/AnalizadorCSV.hpp"
#include "../../include/ContenedorMemoria.hpp"
#include "../../include/ResultadosFases.hpp"
#include "../../include/ClienteCloud.hpp"
#include "../../include/CargasCloud.hpp"
#include "../../include/UtilidadesCloud.hpp"
#include "../kernels/Kernels.cuh"
#include <cstdlib>

// Macros para cronometrar el tiempo que tarda un proceso
#define TIC(nombre) auto inicio_##nombre = std::chrono::high_resolution_clock::now();
#define TOC(nombre, texto) \
    auto fin_##nombre = std::chrono::high_resolution_clock::now(); \
    auto duracion_##nombre = std::chrono::duration_cast<std::chrono::microseconds>(fin_##nombre - inicio_##nombre).count(); \
    std::cout << "Tiempo transcurrido (" << texto << "): " << std::fixed << std::setprecision(3) << (duracion_##nombre / 1000.0) << " ms\n";

int main() {
    // Inicializamos el contexto CUDA para evitar latencias posteriores.
    cudaFree(0);

    // Aumentar buffer de printf en GPU para evitar retrasos en la impresion
    cudaDeviceSetLimit(cudaLimitPrintfFifoSize, 1024 * 1024 * 64);

    // Cliente Cloud para mandar resultados. PL2_CLOUD_URL permite apuntar a un backend local.
    const char* url_entorno = std::getenv("PL2_CLOUD_URL");
    ClienteCloud cliente_cloud(url_entorno ? url_entorno : "http://localhost");
    std::string cache_usuario;

    std::cout << "=========================================================\n";
    std::cout << "   PL2 AEROLINEAS - PARADIGMAS DE PROGRAMACION AVANZADA    \n";
    std::cout << "=========================================================\n\n";

    std::string ruta;
    std::cout << "Introduzca la ruta del dataset (Pulse Intro para por defecto: /data/Airline_dataset.csv): ";
    std::getline(std::cin, ruta);
    if (ruta.empty()) {
        std::filesystem::path rutaProyecto = std::filesystem::current_path();
        std::filesystem::path rutaDataset = rutaProyecto / ".." / "data" / "Airline_dataset.csv";
        ruta = rutaDataset.string();
    }

    try {
        bool salir_app = false;
        bool recargar_dataset = true;

        while (recargar_dataset && !salir_app) {
            recargar_dataset = false;

            // Parseamos el CSV. Lo dejamos en host hasta que cada opcion suba lo que necesite.
            std::cout << "\n[*] Mapeando archivo en el espacio virtual: " << ruta << "\n";
            TIC(parseo);
            AnalizadorCSV analizador(ruta);
            EstructuraBD bd = analizador.analizar();
            TOC(parseo, "Tiempo de lectura y parseo");

            size_t registrosTotales = bd.retraso_salida.size();
            std::cout << "[*] Registros procesados exitosamente: " << registrosTotales << "\n\n";

            if (registrosTotales == 0) {
                std::cerr << "Advertencia: El dataset esta vacio o no se pudo leer correctamente.\n";
                std::cout << "Desea intentar con otra ruta? (s/n): ";
                std::string reintento;
                std::getline(std::cin, reintento);
                if (reintento == "s" || reintento == "S") {
                    std::cout << "Nueva ruta de dataset: ";
                    std::getline(std::cin, ruta);
                    recargar_dataset = true;
                    continue;
                } else {
                    return 1;
                }
            }

            while (!salir_app && !recargar_dataset) {
                std::cout << "\nMenu de opciones:\n";
                std::cout << "  (1) Retraso en salida\n";
                std::cout << "  (2) Retraso en llegada\n";
                std::cout << "  (3) Reduccion de retrasos meteorologicos (Max/Min retraso)\n";
                std::cout << "  (4) Histograma de aeropuertos\n";
                std::cout << "  (5) Cambiar ruta CSV\n";
                std::cout << "  (x) Salir\n";
                std::cout << "Seleccione una opcion: ";

                std::string eleccion;
                std::getline(std::cin, eleccion);

                if (eleccion == "x" || eleccion == "X") {
                    salir_app = true;
                    continue;
                }

                if (eleccion == "1") {
                    int tipo_salida;
                    std::cout << "  [>] Indique el tipo de salida (1 = Retrasos, -1 = Adelantos): ";
                    std::cin >> tipo_salida;

                    float umbral;
                    std::cout << "  [>] Introduzca el umbral en minutos: ";
                    std::cin >> umbral;
                    std::cin.ignore();

                    // Solo subimos la columna que vamos a usar.
                    std::cout << "[*] Subiendo retraso_salida a VRAM...\n";
                    TIC(mem_f01);
                    ContenedorMemoria<float> d_retraso_salida(bd.retraso_salida);
                    TOC(mem_f01, "Latencia Host-to-Device (retraso_salida)");

                    // Buffers de salida del kernel
                    ContenedorMemoria<int>   d_salida_hilos(registrosTotales);
                    ContenedorMemoria<float> d_salida_retrasos(registrosTotales);
                    ContenedorMemoria<int>   d_salida_conteo(1);

                    TIC(fase01);
                    metodos_kernel::fase01_retraso_salida(
                        d_retraso_salida.obtener(), registrosTotales, umbral, tipo_salida,
                        d_salida_hilos.obtener(), d_salida_retrasos.obtener(), d_salida_conteo.obtener()
                    );
                    TOC(fase01, "Tiempo de ejecucion Fase 01");

                    std::vector<int>   h_conteo;   d_salida_conteo.copiaAHost(h_conteo);
                    std::vector<int>   h_hilos;    d_salida_hilos.copiaAHost(h_hilos);
                    std::vector<float> h_retr;     d_salida_retrasos.copiaAHost(h_retr);

                    const int total_f01 = h_conteo.empty() ? 0 : h_conteo[0];

                    ResultadoFase01 res1;
                    res1.registros_total = total_f01;
                    const int n_tomar_f01 = std::min(total_f01, MAX_MUESTRAS);
                    res1.muestras.reserve(n_tomar_f01);
                    for (int i = 0; i < n_tomar_f01; ++i) {
                        res1.muestras.emplace_back(h_hilos[i], h_retr[i]);
                    }
                    res1.truncado = (total_f01 > MAX_MUESTRAS);

                    std::cout << "  Resultados completados:\n";
                    std::cout << "  Se han encontrado " << total_f01
                              << " hilos infractores. Mostrando " << res1.muestras.size()
                              << " muestras.\n";

                    const auto dur_f01_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        fin_fase01 - inicio_fase01).count();

                    cargas_cloud::ParametrosFase01 p_f01{ tipo_salida, umbral };
                    utilidades_cloud::preguntarYSubir(
                        cliente_cloud, cargas_cloud::kFase01,
                        cargas_cloud::aJson(p_f01),
                        cargas_cloud::aJson(res1),
                        cache_usuario,
                        static_cast<int>(dur_f01_ms));
                }
                else if (eleccion == "2") {
                    int tipo_llegada;
                    std::cout << "  [>] Indique el tipo de llegada (1 = Retrasos, -1 = Adelantos): ";
                    std::cin >> tipo_llegada;

                    float umbral;
                    std::cout << "  [>] Introduzca el umbral en minutos: ";
                    std::cin >> umbral;
                    std::cin.ignore();

                    // Subimos las dos columnas que necesita la Fase 02.
                    std::cout << "[*] Subiendo retraso_llegada y matricula a VRAM...\n";
                    TIC(mem_f02);
                    ContenedorMemoria<float> d_retraso_llegada(bd.retraso_llegada);
                    ContenedorMemoria<uint32_t> d_matricula(bd.matricula);
                    TOC(mem_f02, "Latencia Host-to-Device (retraso_llegada + matricula)");

                    // Buffers de salida del kernel
                    ContenedorMemoria<uint32_t> d_salida_matriculas(registrosTotales);
                    ContenedorMemoria<float>    d_salida_retrasos(registrosTotales);
                    ContenedorMemoria<int>      d_salida_cantidad(1);

                    TIC(fase02);
                    metodos_kernel::fase02_retraso_llegada(
                        d_retraso_llegada.obtener(), d_matricula.obtener(), registrosTotales, umbral,
                        tipo_llegada, d_salida_matriculas.obtener(), d_salida_retrasos.obtener(), d_salida_cantidad.obtener()
                    );
                    TOC(fase02, "Tiempo de ejecucion Fase 02");

                    std::vector<int>      h_cantidad;    d_salida_cantidad.copiaAHost(h_cantidad);
                    std::vector<uint32_t> h_matriculas;  d_salida_matriculas.copiaAHost(h_matriculas);
                    std::vector<float>    h_retr;        d_salida_retrasos.copiaAHost(h_retr);

                    const int cantidadAviones = h_cantidad.empty() ? 0 : h_cantidad[0];

                    ResultadoFase02 res2;
                    res2.aviones_total = cantidadAviones;
                    const int n_tomar_f02 = std::min(cantidadAviones, MAX_MUESTRAS);
                    res2.muestras.reserve(n_tomar_f02);
                    for (int i = 0; i < n_tomar_f02; ++i) {
                        std::string matricula;
                        auto it = bd.mapa_matriculas.find(h_matriculas[i]);
                        if (it != bd.mapa_matriculas.end()) {
                            matricula = it->second;
                        } else {
                            std::ostringstream oss;
                            oss << "UNKN_" << std::hex << h_matriculas[i];
                            matricula = oss.str();
                        }
                        res2.muestras.emplace_back(std::move(matricula), h_retr[i]);
                    }
                    res2.truncado = (cantidadAviones > MAX_MUESTRAS);

                    std::cout << "  Resultados completados:\n";
                    std::cout << "  Se han encontrado " << cantidadAviones << " aviones infractores.\n";

                    const auto dur_f02_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        fin_fase02 - inicio_fase02).count();

                    cargas_cloud::ParametrosFase02 p_f02{ tipo_llegada, umbral };
                    utilidades_cloud::preguntarYSubir(
                        cliente_cloud, cargas_cloud::kFase02,
                        cargas_cloud::aJson(p_f02),
                        cargas_cloud::aJson(res2),
                        cache_usuario,
                        static_cast<int>(dur_f02_ms));
                }
                else if (eleccion == "3") {
                    std::cout << "\n  --- FASE 03: REDUCCIONES ---\n";
                    std::cout << "  Seleccione la columna a analizar:\n";
                    std::cout << "    (1) RETRASO_SALIDA (Retraso en salida)\n";
                    std::cout << "    (2) RETRASO_LLEGADA (Retraso en llegada)\n";
                    std::cout << "    (3) RETRASO_METEO (Retraso meteorologico)\n";
                    std::cout << "  [>] Columna o ID: ";
                    int col_opcion;
                    std::cin >> col_opcion;

                    if (col_opcion < 1 || col_opcion > 3) {
                        std::cout << "  [!] Opcion invalida.\n";
                        std::cin.ignore();
                        continue;
                    }

                    std::cout << "  [>] Seleccione buscar (1) Maximo o (2) Minimo: ";
                    int tipo;
                    std::cin >> tipo;
                    std::cin.ignore();

                    bool esMaximo = (tipo == 1);

                    // Subimos solo la columna elegida.
                    const std::vector<float>* col_host = nullptr;
                    const char* nombre_col = "";
                    if (col_opcion == 1)      { col_host = &bd.retraso_salida;  nombre_col = "retraso_salida"; }
                    else if (col_opcion == 2) { col_host = &bd.retraso_llegada; nombre_col = "retraso_llegada"; }
                    else                      { col_host = &bd.retraso_meteo;   nombre_col = "retraso_meteo"; }

                    std::cout << "[*] Subiendo " << nombre_col << " a VRAM...\n";
                    TIC(mem_f03);
                    ContenedorMemoria<float> d_columna(*col_host);
                    TOC(mem_f03, "Latencia Host-to-Device (columna seleccionada)");

                    TIC(fase03);
                    ResultadoFase03 res3 = metodos_kernel::fase03_reduccion(
                        d_columna.obtener(), registrosTotales, esMaximo
                    );
                    TOC(fase03, "Tiempo de ejecucion Fase 03");

                    const auto dur_f03_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        fin_fase03 - inicio_fase03).count();

                    const char* columna_str = (col_opcion == 1) ? "RETRASO_SALIDA"
                                            : (col_opcion == 2) ? "RETRASO_LLEGADA"
                                                                : "RETRASO_METEO";
                    const char* op_str = esMaximo ? "max" : "min";

                    cargas_cloud::ParametrosFase03 p_f03{ columna_str, op_str };
                    utilidades_cloud::preguntarYSubir(
                        cliente_cloud, cargas_cloud::kFase03,
                        cargas_cloud::aJson(p_f03),
                        cargas_cloud::aJson(res3),
                        cache_usuario,
                        static_cast<int>(dur_f03_ms));
                }
                else if (eleccion == "4") {
                    std::cout << "\n  --- FASE 04: HISTOGRAMA DE AEROPUERTOS ---\n";
                    std::cout << "  [>] Que columna desea analizar?\n";
                    std::cout << "    (1) Aeropuerto de Origen\n";
                    std::cout << "    (2) Aeropuerto de Destino\n";
                    std::cout << "  Seleccion: ";

                    int tipo_aero;
                    std::cin >> tipo_aero;

                    std::cout << "  [>] Introduzca el umbral minimo de vuelos para mostrar: ";
                    int umbral;
                    std::cin >> umbral;
                    std::cin.ignore();

                    TIC(fase04);

                    // La Fase 04 se encarga ella sola de la VRAM (ids densos + histograma).
                    ResultadoFase04 res4;
                    if (tipo_aero == 1) {
                        if (bd.id_origen.empty()) {
                            std::cerr << "  [!] Error: El vector de 'id_origen' esta vacio.\n";
                        } else {
                            res4 = metodos_kernel::fase04_histograma(
                                bd.id_origen, bd.mapa_aeropuertos, umbral
                            );
                        }
                    } else if (tipo_aero == 2) {
                        if (bd.id_destino.empty()) {
                            std::cerr << "  [!] Error: El vector de 'id_destino' esta vacio.\n";
                        } else {
                            res4 = metodos_kernel::fase04_histograma(
                                bd.id_destino, bd.mapa_aeropuertos, umbral
                            );
                        }
                    } else {
                        std::cout << "  [!] Opcion invalida. Por favor, seleccione 1 o 2.\n";
                    }

                    TOC(fase04, "Tiempo total de ejecucion de Fase 04");

                    if (tipo_aero == 1 || tipo_aero == 2) {
                        const auto dur_f04_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            fin_fase04 - inicio_fase04).count();

                        const char* tipo_aero_str = (tipo_aero == 1) ? "origen" : "destino";
                        cargas_cloud::ParametrosFase04 p_f04{ tipo_aero_str, umbral };
                        utilidades_cloud::preguntarYSubir(
                            cliente_cloud, cargas_cloud::kFase04,
                            cargas_cloud::aJson(p_f04),
                            cargas_cloud::aJson(res4),
                            cache_usuario,
                            static_cast<int>(dur_f04_ms));
                    }
                }
                else if (eleccion == "5") {
                    std::cout << "  [>] Introduzca la nueva ruta del CSV: ";
                    std::string nueva_ruta;

                    do {
                        std::getline(std::cin, nueva_ruta);
                    } while (nueva_ruta.empty());

                    std::replace(nueva_ruta.begin(), nueva_ruta.end(), '\\', '/');

                    if (nueva_ruta.front() == '"' && nueva_ruta.back() == '"') {
                        nueva_ruta = nueva_ruta.substr(1, nueva_ruta.size() - 2);
                    }

                    ruta = nueva_ruta;

                    std::cout << "  [!] Reiniciando el motor C++ CUDA y recargando dataset...\n";
                    recargar_dataset = true;
                }
                else {
                    std::cout << "  [!] Opcion no reconocida. Por favor intentelo de nuevo.\n";
                }
            }
        }
    }
    catch (const std::exception& e) {
        std::cerr << "\n[EXCEPCION FATAL INTERCEPTADA]\n" << e.what() << "\n";
        std::cerr << "El motor se apagara de forma segura.\n";
        return -1;
    }

    std::cout << "\n[*] Liberacion de recursos completada. Saliendo...\n";
    return 0;
}
