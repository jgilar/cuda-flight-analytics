#pragma once

#include <cuda_runtime.h>
#include <string>

// Singleton que guarda las propiedades de la GPU.
class GestorPropiedadesCUDA {
private:
    int idDispositivo;
    cudaDeviceProp propiedadesDispositivo;

    GestorPropiedadesCUDA();

public:
    // Sin copia ni movimiento (singleton)
    GestorPropiedadesCUDA(const GestorPropiedadesCUDA&) = delete;
    GestorPropiedadesCUDA& operator=(const GestorPropiedadesCUDA&) = delete;
    GestorPropiedadesCUDA(GestorPropiedadesCUDA&&) = delete;
    GestorPropiedadesCUDA& operator=(GestorPropiedadesCUDA&&) = delete;

    static const GestorPropiedadesCUDA& obtenerInstancia();

    // Datos del dispositivo
    int obtenerIdDispositivo() const { return idDispositivo; }
    std::string obtenerNombreDispositivo() const { return std::string(propiedadesDispositivo.name); }

    // Paralelismo
    int obtenerMaxHilosPorBloque() const { return propiedadesDispositivo.maxThreadsPerBlock; }
    int obtenerNumMultiprocesadores() const { return propiedadesDispositivo.multiProcessorCount; }
    int obtenerTamanoWarp() const { return propiedadesDispositivo.warpSize; }

    // Memoria
    size_t obtenerMemCompartidaPorBloque() const { return propiedadesDispositivo.sharedMemPerBlock; }
    size_t obtenerMemGlobalTotal() const { return propiedadesDispositivo.totalGlobalMem; }

    // Numero de bloques que necesitamos para n elementos
    int calcularTamanoGrid(int numElementos, int tamanoBloque) const;

    void imprimirEspecificaciones() const;
};
