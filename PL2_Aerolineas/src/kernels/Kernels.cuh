#include <iostream>
#include <cstdint>
#include <vector>
#include <unordered_map>
#include <string>

#include "../../include/ResultadosFases.hpp"

namespace metodos_kernel {
    // Fase 01: detecta retrasos/adelantos en salidas y rellena buffers de salida para enviar al Cloud.
    extern void fase01_retraso_salida(
        const float* d_retraso_salida,
        size_t num_elementos,
        float umbral_minutos,
        int tipo_llegada,
        int* d_salida_hilos,
        float* d_salida_retrasos,
        int* d_salida_conteo
    );

    extern void fase02_retraso_llegada(
        const float* d_retraso_llegada,
        const uint32_t* d_matriculas,
        size_t num_elementos,
        float umbral_minutos,
        int tipo_llegada,
        uint32_t* d_salida_matriculas,
        float* d_salida_retrasos,
        int* d_salida_conteo
    );

    extern ResultadoFase03 fase03_reduccion(const float* d_columna, size_t num_elementos, bool esMaximo);

    extern ResultadoFase04 fase04_histograma(
        const std::vector<int>& host_id_secuencia,
        const std::unordered_map<int, std::string>& mapa_id_a_codigo,
        int umbral
    );
}
