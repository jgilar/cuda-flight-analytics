#pragma once

#include <cuda_runtime.h>
#include <iostream>
#include <string>
#include <stdexcept>

// Comprueba el codigo que devuelve una llamada CUDA. Se usa a traves de la macro CUDA_CHECK.
inline void comprobarGpu(cudaError_t codigo, const char* archivo, int linea, bool abortar = true) {
    if (codigo != cudaSuccess) {
        std::string mensajeError = "Fallo transaccional CUDA: " + std::string(cudaGetErrorString(codigo)) +
            " | Archivo: " + std::string(archivo) +
            " | Linea: " + std::to_string(linea);

        if (abortar) {
            throw std::runtime_error(mensajeError);
        }
        else {
            std::cerr << "\n[Advertencia de Hardware] " << mensajeError << std::endl;
        }
    }
}

// Para llamadas sincronas (cudaMalloc, cudaMemcpy...)
#define CUDA_CHECK(ans) { comprobarGpu((ans), __FILE__, __LINE__); }

// Para los kernels: comprueba el lanzamiento y espera a que terminen.
#define CUDA_CHECK_ASYNC_ERROR() { \
    comprobarGpu(cudaPeekAtLastError(), __FILE__, __LINE__); \
    comprobarGpu(cudaDeviceSynchronize(), __FILE__, __LINE__); \
}
