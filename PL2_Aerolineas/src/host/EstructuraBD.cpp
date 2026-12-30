#include "../../include/EstructuraBD.hpp"

void EstructuraBD::reservarEspacio(size_t columnasEsperadas) {
    id_origen.reserve(columnasEsperadas);
    id_destino.reserve(columnasEsperadas);
    retraso_salida.reserve(columnasEsperadas);
    retraso_llegada.reserve(columnasEsperadas);
    retraso_meteo.reserve(columnasEsperadas);
    matricula.reserve(columnasEsperadas);
}
