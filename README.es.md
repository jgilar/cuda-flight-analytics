# cuda-flight-analytics

Análisis en GPU de unos 1,2 millones de vuelos de Estados Unidos, escrito en CUDA y C++17, con un pequeño servicio en la nube que guarda cada ejecución y la muestra en un visor web.

[English](README.md) · **Español**

El programa carga un CSV de puntualidad de vuelos, ejecuta cuatro análisis en una GPU de NVIDIA desde un menú interactivo de consola y puede subir cada resultado a una API REST respaldada por PostgreSQL. El núcleo del proyecto son los kernels de CUDA escritos a mano (filtrado con compactación, cuatro implementaciones de una reducción paralela, un histograma en memoria compartida) y el lector de CSV multihilo que los alimenta, que carga el fichero de 126 MB en torno a una décima de segundo.

## Qué hace

| Fase | Análisis | Técnica en GPU |
|---|---|---|
| 1 | Salidas con retraso, o adelanto, por encima de un umbral | Filtro con sus parámetros en memoria constante; las coincidencias se compactan con un contador atómico |
| 2 | Llegadas con retraso, o adelanto, por encima de un umbral, por avión | El mismo filtro sobre dos columnas: retraso y matrícula convertida en hash |
| 3 | Máximo o mínimo de una columna de retrasos | Cuatro implementaciones de la reducción, ejecutadas seguidas y cronometradas |
| 4 | Número de vuelos por aeropuerto de origen o de destino | Histogramas por bloque en memoria compartida, fusionados en uno global |

Al terminar cada fase, el programa ofrece subir el resultado. Las ejecuciones subidas se pueden recorrer, filtrar e inspeccionar en el visor web.

## Arquitectura

```mermaid
flowchart LR
    csv[("CSV de vuelos")] --> parser["Lector paralelo de CSV"]
    subgraph client ["Cliente Windows: C++17 y CUDA"]
        parser --> kernels["Kernels de CUDA, 4 fases"]
        kernels --> results["Resultados en el host"]
    end
    results -- "JSON por HTTP" --> proxy["Proxy inverso nginx"]
    subgraph cloud ["Pila de Docker Compose"]
        proxy --> api["FastAPI"]
        api --> db[("PostgreSQL 16")]
        proxy --> web["Visor web estático"]
    end
```

## Rendimiento medido

Medido en un portátil con una NVIDIA GeForce RTX 2070 (8 GB) y un Intel Core i7-10875H (8 núcleos, 16 hilos), con una compilación Release x64, sobre el dataset completo de 1.204.825 vuelos. Todos los tiempos son tiempo real transcurrido, medido por el propio programa.

**Carga del CSV (CPU).** Proyectar en memoria y analizar el fichero entero llevó entre 90 y 98 ms en tres ejecuciones, unos 13 millones de filas por segundo. Como referencia, el mismo fichero se cargó en la misma máquina con tres bibliotecas de Python (pandas 3.1.2, Polars 2.2.0 y PyArrow 27.0.0), tomando la mejor de tres ejecuciones de cada una:

| Lector | Las mismas ocho columnas | Las catorce columnas |
|---|---|---|
| Polars | 65 ms | 83 ms |
| PyArrow | 83 ms | 105 ms |
| Este lector (C++, 16 hilos) | 90 ms | no aplica |
| pandas | 470 ms | 300 ms |

El lector queda en el mismo rango que PyArrow, algo por detrás de Polars y entre tres y cinco veces más rápido que pandas. A diferencia de las bibliotecas, además calcula el hash de cada matrícula y construye las tablas de aeropuertos y matrículas mientras lee.

Copiar una columna (4,8 MB) a la GPU lleva unos 3,5 ms.

**Fase 3: cuatro reducciones.** Cinco pasadas consecutivas calculando el máximo de la columna de retraso en la salida. Cada tiempo incluye los lanzamientos de kernel de una variante y la sincronización del dispositivo posterior.

| Variante | Mediana | Más rápida | Más lenta |
|---|---|---|---|
| V1, una operación atómica por elemento | 3,5 ms | 1,4 ms | 5,2 ms |
| V2, memoria compartida con vecindario | 4,6 ms | 2,6 ms | 6,3 ms |
| V3, vecindario y emparejado | 9,3 ms | 7,1 ms | 9,8 ms |
| V4, reducción en árbol | 3,8 ms | 2,2 ms | 7,0 ms |

La V3 es siempre la más lenta. Con este tamaño de entrada las otras tres terminan en pocos milisegundos y sus diferencias quedan dentro de la variación entre pasadas. La fase completa, con las cuatro variantes, tarda entre 19 y 29 ms cuando el programa ya está en marcha; la primera llamada tardó 252 ms por costes de arranque que solo se pagan una vez.

**Fases 1 y 2: filtros.** Los dos kernels se ejecutan con 1.177 bloques de 1.024 hilos.

| Fase | Consulta | Coincidencias | Tiempo |
|---|---|---|---|
| 1 | Salidas con 600 minutos o más de retraso | 710 | 105 ms |
| 1 | Salidas con 600 minutos o más de adelanto | 0 | 3,0 ms |
| 2 | Llegadas con 600 minutos o más de retraso | 682 | 75 ms |
| 2 | Llegadas con 600 minutos o más de adelanto | 0 | 3,2 ms |

Las dos ejecuciones sin coincidencias muestran el coste del recorrido en sí, unos 3 ms. Las otras dos imprimen además cada coincidencia desde dentro del kernel, lo que explica la diferencia.

**Fase 4: histograma.** El tiempo incluye la reasignación de identificadores en la CPU, la copia a la GPU, el kernel, la copia de vuelta, la ordenación y la impresión del gráfico.

| Columna | Identificadores de aeropuerto distintos | Con al menos 5.000 vuelos | Tiempo |
|---|---|---|---|
| Destino | 409 | 52 | 54 ms |
| Origen | 409 | 53 | 37 ms |

Los destinos con más tráfico fueron ATL (63.801), DFW (44.344), DEN (42.123), CLT (37.995), LAX (37.830) y ORD (34.301).

## Cómo funciona la parte de GPU

**Disposición de los datos.** El lector genera un array contiguo por columna (estructura de arrays). Cada fase copia al dispositivo solo las columnas que necesita. Las matrículas se convierten en un hash de 32 bits con FNV-1a en la CPU para que quepan en una columna numérica; la tabla que traduce cada hash a su texto se queda en el host y sirve para descodificar los resultados.

**Memoria del dispositivo y errores.** Los búferes del dispositivo pertenecen a una pequeña plantilla RAII, movible pero no copiable, `ContenedorMemoria<T>`, que reserva en el constructor y libera en el destructor. Las llamadas a CUDA pasan por macros de comprobación que convierten los códigos de error en excepciones de C++ con el fichero y la línea. Los tamaños de bloque y de malla (grid) se obtienen de `cudaOccupancyMaxPotentialBlockSize`.

**Fases 1 y 2: filtrar y compactar.** El umbral y el modo (retrasos o adelantos) están en memoria `__constant__`. Cada elemento que cumple la condición reserva una posición de salida con `atomicAdd` sobre un contador global y escribe ahí su valor, de modo que el host recibe una lista densa de coincidencias y su número. Los valores ausentes (NaN) se omiten.

**Fase 3: cuatro reducciones.** El mismo máximo o mínimo se calcula de cuatro maneras, y los cuatro resultados tienen que coincidir:

| Variante | Planteamiento |
|---|---|
| V1 | Cada hilo lanza un `atomicMax` o `atomicMin` sobre una única celda global |
| V2 | Cada bloque carga sus valores en memoria compartida con una celda de borde a cada lado; cada hilo calcula el extremo de su vecindario de tres celdas antes de la operación atómica |
| V3 | Como la V2, y después los vecinos se emparejan en memoria compartida para que solo los hilos pares toquen la memoria global, con la mitad de operaciones atómicas |
| V4 | Reducción en árbol en memoria compartida. Cada hilo carga dos elementos, el tamaño de bloque es un parámetro de plantilla para que el bucle se desenrolle en compilación, y el último warp se desenrolla con `__syncwarp`. Las pasadas se repiten hasta que quedan 10 valores como máximo, que termina la CPU |

**Fase 4: histograma.** Los identificadores de aeropuerto son dispersos, así que el host los reasigna primero a índices densos. Después cada bloque cuenta en su propio histograma de memoria compartida con `atomicAdd` y lo vuelca al histograma global una sola vez al final, lo que reduce la contención en memoria global. El host ordena el resultado, aplica el umbral mínimo de vuelos e imprime un gráfico de barras.

**Lector de CSV.** El fichero se proyecta en memoria y se divide en un tramo por hilo de hardware. Cada tramo se alinea con un salto de línea y lo procesa su propia tarea `std::async` sobre columnas locales, que se concatenan al final. Los enteros se convierten con `std::from_chars`; los números en coma flotante, con un pequeño analizador escrito a mano.

## Cómo funciona la parte de nube

- **Cliente.** Tras cada fase el programa construye un sobre JSON (usuario, marca de tiempo UTC, fase, parámetros, resultados, duración) y lo envía con cpp-httplib.
- **API.** FastAPI con asyncpg. El cuerpo de la petición se valida con una unión discriminada de Pydantic según la fase, que rechaza los campos desconocidos, de modo que cualquier desajuste entre cliente y servidor falla en el momento de la subida con un 422. Rutas: `POST /api/ejecuciones`, `GET /api/ejecuciones` (filtros, ordenación restringida a una lista de columnas, paginación), `GET /api/ejecuciones/{id}`, `GET /api/health` y Swagger UI en `/api/docs`.
- **Base de datos.** PostgreSQL 16 con una sola tabla. Los parámetros y los resultados cambian con la fase y se guardan como JSONB; la marca de tiempo, el usuario y la fase tienen índice.
- **Proxy y visor.** nginx envía `/api/` a la API y el resto a un visor estático hecho con DataTables en modo servidor y Pico.css. El visor tiene filtros por usuario, fase y rango de fechas, ordenación, paginación, refresco automático cada 30 segundos y un diálogo de detalle por ejecución.
- **Operación.** Docker Compose define los cuatro servicios con comprobaciones de salud y orden de arranque. En `cloud/server-bootstrap/` están los scripts y la unidad de systemd con los que se desplegó la pila en un servidor Linux ARM64.

## Compilar y ejecutar

Requisitos:

- Windows 10 u 11 (x64) con una GPU de NVIDIA
- Visual Studio 2022 con el conjunto de herramientas MSVC v143, versión 14.39
- CUDA Toolkit 12.3 con su integración en Visual Studio
- Docker, solo para el backend opcional

El proyecto fija MSVC 14.39 porque CUDA 12.3 no compila con versiones más recientes de la biblioteca estándar de MSVC (error `STL1002`). Esa versión se instala desde el instalador de Visual Studio como componente individual.

Pasos:

1. Clona el repositorio.
2. Descarga el dataset (ver [Dataset](#dataset)) y guárdalo como `data/Airline_dataset.csv` en la raíz del repositorio.
3. Abre `PL2_Aerolineas.sln`, elige `Release | x64`, compila y ejecuta.
4. En la primera pregunta pulsa Intro para usar la ruta por defecto del dataset, o escribe otra, y elige una fase en el menú.

La ruta por defecto se resuelve desde el directorio de trabajo, que es la carpeta del proyecto cuando el programa se lanza desde Visual Studio.

### Opcional: levantar el backend en local

```powershell
cd cloud
cp .env.example .env    # y después pon POSTGRES_PASSWORD en .env
docker compose up -d
```

El visor queda en `http://localhost/` y la documentación de la API en `http://localhost/api/docs`. El cliente sube a `http://localhost` por defecto; para usar otra dirección, define la variable de entorno `PL2_CLOUD_URL`.

La API no tiene autenticación, que quedaba fuera del alcance de la práctica. No la expongas a internet tal como está.

## Dataset

El programa se desarrolló con el [US Airline Dataset](https://www.kaggle.com/datasets/shaivyac/us-airline-dataset) publicado en Kaggle: un único fichero, `Airline_dataset.csv` (126 MB, 14 columnas, unos 1,2 millones de vuelos nacionales de Estados Unidos), elaborado a partir de los datos de puntualidad de la Oficina de Estadísticas de Transporte de Estados Unidos (BTS). El fichero no se incluye en el repositorio.

El programa salta la fila de cabecera y lee estas columnas por posición, contadas desde 0 (la columna 0 es un número de fila):

| Columna | Nombre | Contenido |
|---|---|---|
| 3 | `TAIL_NUM` | Matrícula del avión |
| 5 | `ORIGIN_SEQ_ID` | Aeropuerto de origen, identificador numérico |
| 6 | `ORIGIN_AIRPORT` | Aeropuerto de origen, código |
| 7 | `DEST_SEQ_ID` | Aeropuerto de destino, identificador numérico |
| 8 | `DEST_AIRPORT` | Aeropuerto de destino, código |
| 10 | `DEP_DELAY` | Retraso en la salida, en minutos (negativo significa adelanto) |
| 12 | `ARR_DELAY` | Retraso en la llegada, en minutos |
| 13 | `WEATHER_DELAY` | Retraso por meteorología, en minutos |

Las celdas vacías se cargan como valores ausentes. Sirve cualquier otro CSV con las mismas posiciones de columna.

## Estructura del repositorio

```text
PL2_Aerolineas.sln          Solución de Visual Studio
PL2_Aerolineas/
  include/                  Cabeceras: búfer RAII del dispositivo, lanzador de kernels, lector de CSV, cliente de nube
    third_party/            cpp-httplib y nlohmann/json
  src/host/                 Parte de CPU: menú, lector de CSV, cliente HTTP
  src/kernels/              Kernels de CUDA
  src/common/               Macros de comprobación de errores de CUDA
cloud/
  api/                      Servicio FastAPI y su Dockerfile
  db/                       Esquema de PostgreSQL
  proxy/                    Configuración de nginx
  web/                      Visor estático
  server-bootstrap/         Scripts de despliegue y unidad de systemd
  docker-compose.yml
```

## Notas

El proyecto funciona solo en Windows: el lector usa la proyección de ficheros de Win32 y la compilación es un proyecto de Visual Studio.

Los identificadores, los comentarios y los textos en pantalla están en español. `PL2` en los nombres de fichero es la etiqueta de esta práctica en la asignatura.

## Contexto

Práctica individual de la asignatura Paradigmas Avanzados de Programación, del Grado en Matemáticas y Computación de la Universidad de Alcalá, curso 2025/26.

## Licencia

El código del proyecto se publica con la [licencia MIT](LICENSE). El repositorio incluye además [cpp-httplib](https://github.com/yhirose/cpp-httplib) 0.18.5 y [nlohmann/json](https://github.com/nlohmann/json) 3.11.3 en `PL2_Aerolineas/include/third_party/`, ambas con licencia MIT de sus autores.

## Autor

Juan Gil Aragonés · [LinkedIn](https://www.linkedin.com/in/juangilaragones)
