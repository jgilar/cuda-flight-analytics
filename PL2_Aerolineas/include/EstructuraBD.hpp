#pragma once

#include <vector>
#include <cstdint>
#include <unordered_map>
#include <string>

struct EstructuraBD {
    // Variables relacionales
    std::vector<int> id_origen;
    std::vector<int> id_destino;
    std::unordered_map<int, std::string> mapa_aeropuertos;

    // Variables con NaN permitido
    std::vector<float> retraso_salida;
    std::vector<float> retraso_llegada;
    std::vector<float> retraso_meteo;

    // Matricula como hash (para meterla rapido en GPU)
    std::vector<uint32_t> matricula;
    // Mapa hash -> matricula original (para devolver la string en la Fase 02)
    std::unordered_map<uint32_t, std::string> mapa_matriculas;

    // Reserva inicial para no estar redimensionando los vectores
    void reservarEspacio(size_t columnasEsperadas);
};
