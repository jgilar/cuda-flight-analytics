#include "../../include/ClienteCloud.hpp"

// httplib mete winsock, asi que lo incluimos solo aqui para no romper main.cpp.
#include "../../include/third_party/httplib.h"

#include <chrono>
#include <sstream>

ClienteCloud::ClienteCloud(const std::string& url_base)
    : url_base_(url_base) {}

bool ClienteCloud::enviarEjecucion(const nlohmann::json& carga,
                                   std::string* err_salida) {
    httplib::Client cli(url_base_);
    cli.set_connection_timeout(std::chrono::seconds(5));
    cli.set_read_timeout(std::chrono::seconds(10));
    cli.set_write_timeout(std::chrono::seconds(10));

    const std::string cuerpo = carga.dump();
    auto res = cli.Post("/api/ejecuciones", cuerpo, "application/json");

    if (!res) {
        if (err_salida) {
            std::ostringstream os;
            os << "[ClienteCloud] error de red: "
               << httplib::to_string(res.error());
            *err_salida = os.str();
        }
        return false;
    }
    if (res->status < 200 || res->status >= 300) {
        if (err_salida) {
            std::ostringstream os;
            os << "[ClienteCloud] HTTP " << res->status
               << ": " << res->body;
            *err_salida = os.str();
        }
        return false;
    }
    return true;
}
