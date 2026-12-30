#pragma once

#include <string>

#include "ClienteCloud.hpp"
#include "CargasCloud.hpp"

// Pega el menu de main.cpp con el envio al backend.
namespace utilidades_cloud {

// Pide un usuario valido por consola. ENTER reutiliza el ultimo si lo hay.
std::string pedir_usuario(std::string& cache);

// Pregunta si queremos subir los resultados y, en caso afirmativo, los manda.
// Si duracion_ms es < 0 ese campo no se envia.
void preguntarYSubir(ClienteCloud& cliente,
                     const std::string& fase,
                     const nlohmann::json& parametros_json,
                     const nlohmann::json& resultados_json,
                     std::string& cache_usuario,
                     int duracion_ms = -1);

}
