#include <iostream>
#include <vector>
#include <unordered_map>
#include <string>
#include <algorithm>
#include <iomanip>
#include <cuda_runtime.h>
#include "../../include/ContenedorMemoria.hpp"
#include "../../include/LanzadorKernel.hpp"
#include "Kernels.cuh"

__global__ void kernelHistogramaAeropuertos(const int* d_ids_densos, int* d_histograma, size_t num_elementos, int num_bins) {
    // Cada bloque computa frecuencias parciales en la memoria compartida que posteriormente son pasadas a memoria global.
    extern __shared__ int hist_compartido[];

    // Inicializacion de la memoria compartida del bloque.
    for (int i = threadIdx.x; i < num_bins; i += blockDim.x) {
        hist_compartido[i] = 0;
    }

    // Esperamos a que se inicialice la memoria compartida.
    __syncthreads();

    // Procesamiento basado en Grid-Stride Loop
    size_t tid = blockIdx.x * blockDim.x + threadIdx.x;
    size_t stride = blockDim.x * gridDim.x;

    for (size_t i = tid; i < num_elementos; i += stride) {
        int id = d_ids_densos[i];
        if (id >= 0 && id < num_bins) {
            atomicAdd(&hist_compartido[id], 1);
        }
    }

    // Esperamos a que se completen los conteos parciales en memoria compartida.
    __syncthreads();

    // Volcado reducciones parciales a memoria global
    for (int i = threadIdx.x; i < num_bins; i += blockDim.x) {
        if (hist_compartido[i] > 0) {
            atomicAdd(&d_histograma[i], hist_compartido[i]);
        }
    }
}

namespace metodos_kernel {
    // Pasamos el mapa que traduce los IDs reales a codigos de aeropuertos, y el umbral para filtrar resultados.
    ResultadoFase04 fase04_histograma(
        const std::vector<int>& host_id_secuencia,
        const std::unordered_map<int, std::string>& mapa_id_a_codigo,
        int umbral) {

        ResultadoFase04 salida;

        if (host_id_secuencia.empty()) {
            std::cerr << "No hay datos para procesar el histograma." << std::endl;
            return salida;
        }

        // Mapeo Denso Preliminar en la CPU
        // Reduce un rango amplio y/o disperso de identificadores a una serie consecutiva (0 hasta NumUnicos - 1).
        // Su proposito es acotar eficientemente la cantidad de memoria compartida.
        std::unordered_map<int, int> id_real_a_denso;
        std::unordered_map<int, int> denso_a_id_real;
        int denso_actual = 0;

        std::vector<int> host_ids_densos(host_id_secuencia.size());
        for (size_t i = 0; i < host_id_secuencia.size(); ++i) {
            int id_real = host_id_secuencia[i];
            if (id_real_a_denso.find(id_real) == id_real_a_denso.end()) {
                id_real_a_denso[id_real] = denso_actual;
                denso_a_id_real[denso_actual] = id_real;
                denso_actual++;
            }
            host_ids_densos[i] = id_real_a_denso[id_real];
        }

        int num_bins = denso_actual;
        size_t total_elementos = host_ids_densos.size();
        size_t mem_compartida_requerida = num_bins * sizeof(int);

        ContenedorMemoria<int> d_ids(host_ids_densos);
        ContenedorMemoria<int> d_histograma(num_bins);
        d_histograma.inicializar(0);

        TamanoKernel config = LanzadorKernel::calcularTamano(
            reinterpret_cast<const void*>(kernelHistogramaAeropuertos),
            total_elementos,
            mem_compartida_requerida
        );

        kernelHistogramaAeropuertos<<<config.tamanoGrid, config.tamanoBloque, mem_compartida_requerida>>>(
            d_ids.obtener(),
            d_histograma.obtener(),
            total_elementos,
            num_bins
        );

        CUDA_CHECK_ASYNC_ERROR();

        // Copia el histograma resultante a la CPU para su procesamiento posterior.
        std::vector<int> host_histograma;
        d_histograma.copiaAHost(host_histograma);

        // Traduce los IDs densos de vuelta a sus IDs reales y luego a codigos de aeropuertos, aplicando el umbral para filtrar resultados.
        std::vector<EntradaHistograma> resultados;
        int conteo_max = 0;

        for (int i = 0; i < num_bins; ++i) {
            if (host_histograma[i] >= umbral) {
                int id_real = denso_a_id_real[i];
                std::string codigo = "UNKN";

                if (mapa_id_a_codigo.find(id_real) != mapa_id_a_codigo.end()) {
                    codigo = mapa_id_a_codigo.at(id_real);
                }

                resultados.push_back({codigo, host_histograma[i]});
                if (host_histograma[i] > conteo_max) {
                    conteo_max = host_histograma[i];
                }
            }
        }

        // Los ordena descendentemente para mejor visualizacion.
        std::sort(resultados.begin(), resultados.end(), [](const EntradaHistograma& a, const EntradaHistograma& b) {
            return a.ocurrencias > b.ocurrencias;
        });

        std::cout << "\n=== Fase 04: Histograma de Aeropuertos ===" << std::endl;
        std::cout << "Numero de Aeropuertos unicos reconocidos: " << num_bins << std::endl;
        std::cout << "Umbral configurado >= " << umbral << " | Muestras validas para este rango: " << resultados.size() << std::endl;
        std::cout << std::string(70, '-') << std::endl;

        const int longitud_barra_max = 50;
        for (const auto& res : resultados) {
            // Establece el numero de # porcentualmente segun el peso maximo encontrado
            int longitud_barra = conteo_max > 0 ? (res.ocurrencias * longitud_barra_max) / conteo_max : 0;

            std::string barra(longitud_barra, '#');

            std::cout << "[" << std::setw(5) << std::left << res.codigo << "] "
                      << "(" << std::setw(7) << std::right << res.ocurrencias << ")  | "
                      << barra << std::endl;
        }
        std::cout << std::string(70, '-') << std::endl;

        salida.aeropuertos_unicos_total = num_bins;
        salida.aeropuertos_filtrados    = static_cast<int>(resultados.size());
        salida.ranking                  = std::move(resultados);
        return salida;
    }

}
