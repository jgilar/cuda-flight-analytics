#include <device_launch_parameters.h>
#include <stdio.h>
#include <cstdint>
#include <cuda_runtime.h>
#include <cmath>

#include "../../include/LanzadorKernel.hpp"
#include "../../src/common/GestorErroresCuda.hpp"
#include "Kernels.cuh"

// Umbral de retraso/adelanto compartido entre todos los hilos
__constant__ float c_umbral;
// Tipo de llegada: 1 (retrasos), -1 (adelantos)
__constant__ int c_tipo_llegada_salida;

// Fase 01: imprime por consola los despegues que pasan el umbral y los va guardando
// en los buffers de salida para que el host pueda mandarlos al Cloud.
__global__ void d_fase01_retraso_despegue(
    const float* d_retraso_despegue,
    size_t num_elementos,
    int* d_salida_hilos,
    float* d_salida_retrasos,
    int* d_salida_conteo)
{
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    int stride = blockDim.x * gridDim.x;

    for (int i = idx; i < num_elementos; i += stride) {
        float retraso = d_retraso_despegue[i];

        // Filtrar valores NaN
        if (retraso != retraso) return;

        bool cumple = false;
        // Buscar retrasos (positivos) o adelantos (negativos) segun la constante global compartida
        if (c_tipo_llegada_salida == 1) {
            if (retraso >= c_umbral && c_umbral > 0.0f) {
                printf("- Hilo #%d:\n    Retraso de %.0f minutos\n", i, retraso);
                cumple = true;
            }
        }
        else if (c_tipo_llegada_salida == -1) { // -1 = ADELANTOS
            float umbral_negativo = (c_umbral > 0.0f) ? -c_umbral : c_umbral;

            if (retraso < 0.0f && retraso <= umbral_negativo) {
                printf("- Hilo #%d:\n    Adelanto de %.0f minutos\n", i, -retraso);
                cumple = true;
            }
        }

        if (cumple) {
            int slot = atomicAdd(d_salida_conteo, 1);
            if (slot < (int)num_elementos) {
                d_salida_hilos[slot]    = i;
                d_salida_retrasos[slot] = retraso;
            }
        }
    }
}

// Fase 02: Extrae retrasos o adelantos en aterrizajes
__global__ void d_fase02_retraso_aterrizaje(
    const float* d_retraso_aterrizaje,
    const uint32_t* d_matriculas,
    size_t num_elementos,
    uint32_t* d_matriculas_salida,
    float* d_retrasos_salida,
    int* d_cantidad_salida)
{
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    int stride = blockDim.x * gridDim.x;

    for (int i = idx; i < num_elementos; i += stride) {
        float tiempo = d_retraso_aterrizaje[i];

        // Filtro NaN e infinitos
        if (tiempo != tiempo || isinf(tiempo)) continue;

        bool cumple_condicion = false;

        if (c_tipo_llegada_salida == 1) {
            if (tiempo > 0.0f && tiempo >= c_umbral) {
                cumple_condicion = true;
            }
        }
        else if (c_tipo_llegada_salida == -1) {
            // Nos aseguramos que el numero sea negativo se haya introducido como n o -n.
            float umbral_negativo = (c_umbral > 0.0f) ? -c_umbral : c_umbral;

            if (tiempo < 0.0f && tiempo <= umbral_negativo) {
                cumple_condicion = true;
            }
        }

        if (cumple_condicion) {
            int indice_salida = atomicAdd(d_cantidad_salida, 1);

            if (indice_salida < num_elementos) {
                d_matriculas_salida[indice_salida] = d_matriculas[i];
                d_retrasos_salida[indice_salida] = tiempo;

                if (c_tipo_llegada_salida == 1) {
                    printf("- Hilo #%d | Matricula ID: %u | Retraso: %.0f min\n",
                           idx, d_matriculas[i], tiempo);
                } else {
                    // Imprimimos en positivo para que se lea mejor en los adelantos.
                    printf("- Hilo #%d | Matricula ID: %u | Adelanto: %.0f min\n",
                           idx, d_matriculas[i], -tiempo);
                }
            }
        }
    }
}


namespace metodos_kernel {

    void fase01_retraso_salida(
        const float* d_retraso_despegue,
        size_t num_elementos,
        float umbral_minutos,
        int tipo_llegada,
        int* d_salida_hilos,
        float* d_salida_retrasos,
        int* d_salida_conteo)
    {
        // Copiar umbral y retraso/adelanto a memoria constante
        CUDA_CHECK(cudaMemcpyToSymbol(c_umbral, &umbral_minutos, sizeof(float)));
        CUDA_CHECK(cudaMemcpyToSymbol(c_tipo_llegada_salida, &tipo_llegada, sizeof(int)));

        // Limpiar contador atomico de salida
        CUDA_CHECK(cudaMemset(d_salida_conteo, 0, sizeof(int)));

        // Calcular configuracion optima de bloques e hilos
        TamanoKernel cfg = LanzadorKernel::calcularTamano((const void*)d_fase01_retraso_despegue, num_elementos);

        printf("\n[CUDA] Fase 01: %d bloques x %d hilos/bloque\n\n", cfg.tamanoGrid, cfg.tamanoBloque);

        d_fase01_retraso_despegue<<<cfg.tamanoGrid, cfg.tamanoBloque>>>(
            d_retraso_despegue, num_elementos,
            d_salida_hilos, d_salida_retrasos, d_salida_conteo
        );

        // Verificar errores
        CUDA_CHECK_ASYNC_ERROR();
    }

    void fase02_retraso_llegada(
        const float* d_retraso_aterrizaje,
        const uint32_t* d_matriculas,
        size_t num_elementos,
        float umbral,
        int tipo_llegada,
        uint32_t* d_matriculas_salida,
        float* d_retrasos_salida,
        int* d_cantidad_salida)
    {
        // Copiar parametros a memoria de constantes
        CUDA_CHECK(cudaMemcpyToSymbol(c_umbral, &umbral, sizeof(float)));
        CUDA_CHECK(cudaMemcpyToSymbol(c_tipo_llegada_salida, &tipo_llegada, sizeof(int)));

        // Limpiar contador
        CUDA_CHECK(cudaMemset(d_cantidad_salida, 0, sizeof(int)));

        // Calcular configuracion optima
        TamanoKernel cfg = LanzadorKernel::calcularTamano(
            reinterpret_cast<const void*>(d_fase02_retraso_aterrizaje),
            num_elementos
        );

        printf("\n Fase 02 -> Bloques: %d, Hilos/bloque: %d\n",
               cfg.tamanoGrid, cfg.tamanoBloque);

        d_fase02_retraso_aterrizaje<<<cfg.tamanoGrid, cfg.tamanoBloque>>>(
            d_retraso_aterrizaje, d_matriculas, num_elementos,
            d_matriculas_salida, d_retrasos_salida, d_cantidad_salida
        );

        // Sincronizar (ya captura los errores)
        CUDA_CHECK(cudaDeviceSynchronize())
    }

}
