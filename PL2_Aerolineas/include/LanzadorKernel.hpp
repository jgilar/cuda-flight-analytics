#pragma once

#include <cuda_runtime.h>
#include "../src/common/GestorErroresCuda.hpp" 

struct TamanoKernel {
    int tamanoBloque;           // Hilos por bloque
    int tamanoGrid;             // Bloques necesarios
    size_t memoriaCompartida;   // Memoria compartida estatica (bytes)
};

class LanzadorKernel {
public:

    // Calcula el tamano de bloque y grid optimo para el kernel.
    static TamanoKernel calcularTamano(const void* ptr_kernel, size_t elementosTotales, size_t memoriaCompartida = 0) {
        TamanoKernel config = { 0, 0, memoriaCompartida };
        int tamanoMinBloque = 0;

        // Usamos la API de CUDA para sacar el tamano de bloque que da maxima ocupacion.
        CUDA_CHECK(cudaOccupancyMaxPotentialBlockSize(
            &tamanoMinBloque,
            &config.tamanoBloque,
            ptr_kernel,
            memoriaCompartida,
            0
        ));

        // grid = ceil(elementos / bloque)
        config.tamanoGrid = (elementosTotales + config.tamanoBloque - 1) / config.tamanoBloque;

        return config;
    }
};