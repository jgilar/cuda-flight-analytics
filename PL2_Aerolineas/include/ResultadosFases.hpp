#pragma once

#include <string>
#include <utility>
#include <vector>

// Maximo de muestras que mandamos al Cloud para no saturar el backend.
static constexpr int MAX_MUESTRAS = 1000;

struct ResultadoFase01 {
    int registros_total = 0;
    std::vector<std::pair<int, float>> muestras;          // (hilo_id, retraso_minutos)
    bool truncado = false;
};

struct ResultadoFase02 {
    int aviones_total = 0;
    std::vector<std::pair<std::string, float>> muestras;  // (matricula, retraso_minutos)
    bool truncado = false;
};

struct ResultadoFase03 {
    int simple = 0;
    int basica = 0;
    int intermedia = 0;
    int reduccion = 0;
};

struct EntradaHistograma {
    std::string codigo;
    int ocurrencias = 0;
};

struct ResultadoFase04 {
    int aeropuertos_unicos_total = 0;                     // bins distintos
    int aeropuertos_filtrados = 0;                        // los que pasan el umbral
    std::vector<EntradaHistograma> ranking;               // ordenado por ocurrencias
};
