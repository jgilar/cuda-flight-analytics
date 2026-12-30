#pragma once

#include <cuda_runtime.h>
#include <vector>
#include <cstddef>
#include "../src/common/GestorErroresCuda.hpp"

// Reserva memoria en la GPU al construir y la libera sola al destruir.
template <typename T>
class ContenedorMemoria {
private:
    T* d_ptr;                   // Puntero en VRAM
    size_t num_elementos;       // Numero de elementos
    size_t tamanoContenedor;    // Bytes totales

public:
    // Reserva memoria sin inicializar.
    explicit ContenedorMemoria(size_t elementos)
        : d_ptr(nullptr), num_elementos(elementos), tamanoContenedor(elementos * sizeof(T)) {
        if (elementos > 0) {
            CUDA_CHECK(cudaMalloc(reinterpret_cast<void**>(&d_ptr), tamanoContenedor));
        }
    }

    // Reserva y copia los datos desde la CPU.
    explicit ContenedorMemoria(const std::vector<T>& h_vec)
        : d_ptr(nullptr), num_elementos(h_vec.size()), tamanoContenedor(h_vec.size() * sizeof(T)) {
        if (num_elementos > 0) {
            CUDA_CHECK(cudaMalloc(reinterpret_cast<void**>(&d_ptr), tamanoContenedor));
            CUDA_CHECK(cudaMemcpy(d_ptr, h_vec.data(), tamanoContenedor, cudaMemcpyHostToDevice));
        }
    }

    ~ContenedorMemoria() {
        if (d_ptr != nullptr) {
            cudaFree(d_ptr);
            d_ptr = nullptr;
        }
    }

    // Sin copia (dos punteros apuntando a la misma VRAM seria un lio)
    ContenedorMemoria(const ContenedorMemoria&) = delete;
    ContenedorMemoria& operator=(const ContenedorMemoria&) = delete;

    // Pero si permitimos move
    ContenedorMemoria(ContenedorMemoria&& otro) noexcept
        : d_ptr(otro.d_ptr), num_elementos(otro.num_elementos), tamanoContenedor(otro.tamanoContenedor) {
        otro.d_ptr = nullptr;
        otro.num_elementos = 0;
        otro.tamanoContenedor = 0;
    }

    ContenedorMemoria& operator=(ContenedorMemoria&& otro) noexcept {
        if (this != &otro) {
            if (d_ptr != nullptr) {
                cudaFree(d_ptr);
            }
            d_ptr = otro.d_ptr;
            num_elementos = otro.num_elementos;
            tamanoContenedor = otro.tamanoContenedor;

            otro.d_ptr = nullptr;
            otro.num_elementos = 0;
            otro.tamanoContenedor = 0;
        }
        return *this;
    }

    // Copia el contenido de la GPU al vector de CPU.
    void copiaAHost(std::vector<T>& h_vec) const {
        if (num_elementos > 0 && d_ptr != nullptr) {
            h_vec.resize(num_elementos);
            CUDA_CHECK(cudaMemcpy(h_vec.data(), d_ptr, tamanoContenedor, cudaMemcpyDeviceToHost));
        }
    }

    // Rellena toda la memoria con un valor.
    void inicializar(T valor) {
        if (d_ptr != nullptr) {
            CUDA_CHECK(cudaMemset(d_ptr, valor, tamanoContenedor));
        }
    }

    T* obtener() const { return d_ptr; }
    size_t tamano() const { return num_elementos; }
};
