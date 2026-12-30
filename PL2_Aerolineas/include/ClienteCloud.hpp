#pragma once

#include <string>
#include "third_party/json.hpp"

// Cliente HTTP simple para mandar resultados al backend.
// Si hay error de red devuelve false y escribe el motivo en err_salida.
class ClienteCloud {
public:
    explicit ClienteCloud(const std::string& url_base);
    ~ClienteCloud() = default;

    ClienteCloud(const ClienteCloud&)            = delete;
    ClienteCloud& operator=(const ClienteCloud&) = delete;

    // Hace POST a /api/ejecuciones. Devuelve true si la respuesta es 2xx.
    bool enviarEjecucion(const nlohmann::json& carga,
                         std::string* err_salida = nullptr);

private:
    std::string url_base_;
};
