#include "../../include/GestorPropiedadesCUDA.hpp"
#include <stdexcept>
#include <iostream>
#include <cmath>

// La instancia se crea la primera vez que la pedimos.
const GestorPropiedadesCUDA& GestorPropiedadesCUDA::obtenerInstancia() {
    static GestorPropiedadesCUDA instancia;
    return instancia;
}

GestorPropiedadesCUDA::GestorPropiedadesCUDA() : idDispositivo(0) {
    int numDispositivos = 0;
    cudaError_t err = cudaGetDeviceCount(&numDispositivos);

    if (err != cudaSuccess || numDispositivos == 0) {
        throw std::runtime_error("No se detecto ninguna GPU compatible con CUDA.");
    }

    // Usamos el primer dispositivo (suele ser el dedicado)
    err = cudaSetDevice(idDispositivo);
    if (err != cudaSuccess) {
        throw std::runtime_error("Imposible establecer el contexto en la GPU.");
    }

    err = cudaGetDeviceProperties(&propiedadesDispositivo, idDispositivo);
    if (err != cudaSuccess) {
        throw std::runtime_error("Imposible leer las propiedades de la GPU.");
    }
}

int GestorPropiedadesCUDA::calcularTamanoGrid(int numElementos, int tamanoBloque) const {
    if (tamanoBloque <= 0) {
        throw std::invalid_argument("El tamano del bloque debe ser estrictamente positivo.");
    }
    // ceil(n / b) con aritmetica entera
    return (numElementos + tamanoBloque - 1) / tamanoBloque;
}

// Imprime las especificaciones por consola (debug)
void GestorPropiedadesCUDA::imprimirEspecificaciones() const {
    std::cout << "\n=================================================\n";
    std::cout << "   PROPIEDADES DEL DISPOSITIVO CUDA (GPU)         \n";
    std::cout << "=================================================\n";
    std::cout << "Modelo: " << propiedadesDispositivo.name << "\n";
    std::cout << "Capacidad de Computo: " << propiedadesDispositivo.major << "." << propiedadesDispositivo.minor << "\n";
    std::cout << "Multiprocesadores (SMs): " << propiedadesDispositivo.multiProcessorCount << "\n";
    std::cout << "Max Hilos por Bloque: " << propiedadesDispositivo.maxThreadsPerBlock << "\n";
    std::cout << "Tamano de Warp: " << propiedadesDispositivo.warpSize << " hilos\n";
    std::cout << "Memoria Global Total: " << (propiedadesDispositivo.totalGlobalMem / (1024 * 1024)) << " MB\n";
    std::cout << "Memoria Compartida por Bloque: " << (propiedadesDispositivo.sharedMemPerBlock / 1024) << " KB\n";
    std::cout << "=================================================\n\n";
}
