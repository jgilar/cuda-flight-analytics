#pragma once

#include <string>
#include <string_view>
#include "EstructuraBD.hpp"

class AnalizadorCSV {
private:
    void* handleArchivo;     // void* para no incluir windows.h aqui
    void* handleMapa;
    const char* direccionMapa;
    size_t tamanoArchivo;

    float charAFloat(const char* inicio, size_t tamano);

public:
    explicit AnalizadorCSV(const std::string& rutaArchivo);
    ~AnalizadorCSV();

    // Sin copia
    AnalizadorCSV(const AnalizadorCSV&) = delete;
    AnalizadorCSV& operator = (const AnalizadorCSV&) = delete;

    EstructuraBD analizar();
};
