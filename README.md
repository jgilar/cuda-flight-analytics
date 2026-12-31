# cuda-flight-analytics

GPU analytics over about 1.2 million US flight records, written in CUDA and C++17, with a small cloud service that stores every run and shows it in a web viewer.

**English** · [Español](README.es.md)

The program loads a flight on-time CSV, runs four analyses on an NVIDIA GPU from an interactive console menu, and can upload each result to a REST API backed by PostgreSQL. The core of the project is a set of hand-written CUDA kernels (filtering with compaction, four implementations of a parallel reduction, a shared-memory histogram) and the multithreaded CSV parser that feeds them, which loads the 126 MB file in about a tenth of a second.

## What it does

| Phase | Analysis | GPU technique |
|---|---|---|
| 1 | Departures delayed, or early, beyond a threshold | Filter with its parameters in constant memory; matches compacted through an atomic counter |
| 2 | Arrivals delayed, or early, beyond a threshold, reported per aircraft | Same filter over two columns: delay and hashed tail number |
| 3 | Maximum or minimum of a delay column | Four reduction implementations, run back to back and timed |
| 4 | Number of flights per origin or destination airport | Per-block histograms in shared memory, merged into a global histogram |

After each phase the program offers to upload the result. Uploaded runs can be browsed, filtered and inspected in the web viewer.

## Architecture

```mermaid
flowchart LR
    csv[("Flight CSV")] --> parser["Parallel CSV parser"]
    subgraph client ["Windows client: C++17 and CUDA"]
        parser --> kernels["CUDA kernels, 4 phases"]
        kernels --> results["Results on the host"]
    end
    results -- "JSON over HTTP" --> proxy["nginx reverse proxy"]
    subgraph cloud ["Docker Compose stack"]
        proxy --> api["FastAPI"]
        api --> db[("PostgreSQL 16")]
        proxy --> web["Static web viewer"]
    end
```

## Measured performance

Measured on a laptop with an NVIDIA GeForce RTX 2070 (8 GB) and an Intel Core i7-10875H (8 cores, 16 threads), with a Release x64 build, over the full dataset of 1,204,825 flights. All times are wall-clock times taken by the program itself.

**CSV load (CPU).** Memory-mapping and parsing the whole file took 90 to 98 ms over three runs, about 13 million rows per second. For reference, the same file was loaded on the same machine with three Python libraries (pandas 3.1.2, Polars 2.2.0 and PyArrow 27.0.0), taking the best of three runs each:

| Reader | Same eight columns | All fourteen columns |
|---|---|---|
| Polars | 65 ms | 83 ms |
| PyArrow | 83 ms | 105 ms |
| This parser (C++, 16 threads) | 90 ms | not applicable |
| pandas | 470 ms | 300 ms |

The parser is in the same range as PyArrow, somewhat behind Polars, and three to five times faster than pandas. Unlike the libraries, it also hashes every tail number and builds the airport and tail-number lookup tables while it reads.

Copying one column (4.8 MB) to the GPU takes about 3.5 ms.

**Phase 3: four reductions.** Five consecutive passes computing the maximum of the departure-delay column. Each time covers the kernel launches of one variant and the device synchronisation that follows.

| Variant | Median | Fastest | Slowest |
|---|---|---|---|
| V1, one atomic per element | 3.5 ms | 1.4 ms | 5.2 ms |
| V2, shared memory with neighbourhood | 4.6 ms | 2.6 ms | 6.3 ms |
| V3, neighbourhood and pairing | 9.3 ms | 7.1 ms | 9.8 ms |
| V4, tree reduction | 3.8 ms | 2.2 ms | 7.0 ms |

V3 is consistently the slowest. At this input size the other three finish in a few milliseconds and their differences are within run-to-run variation. The whole phase, with all four variants, takes 19 to 29 ms once the program is warm; the first call took 252 ms because of one-off start-up costs.

**Phases 1 and 2: filters.** Both kernels run on 1,177 blocks of 1,024 threads.

| Phase | Query | Matches | Time |
|---|---|---|---|
| 1 | Departures delayed 600 minutes or more | 710 | 105 ms |
| 1 | Departures early by 600 minutes or more | 0 | 3.0 ms |
| 2 | Arrivals delayed 600 minutes or more | 682 | 75 ms |
| 2 | Arrivals early by 600 minutes or more | 0 | 3.2 ms |

The two runs without matches show the cost of the scan itself, about 3 ms. The other two also print every match from inside the kernel, which accounts for the difference.

**Phase 4: histogram.** The time covers the ID remapping on the CPU, the upload, the kernel, the download, the sort and the printed chart.

| Column | Distinct airport IDs | With at least 5,000 flights | Time |
|---|---|---|---|
| Destination | 409 | 52 | 54 ms |
| Origin | 409 | 53 | 37 ms |

The busiest destinations were ATL (63,801), DFW (44,344), DEN (42,123), CLT (37,995), LAX (37,830) and ORD (34,301).

## How the GPU side works

**Data layout.** The parser produces one contiguous array per column (structure of arrays). Each phase copies only the columns it needs to the device. Tail numbers are hashed to 32 bits with FNV-1a on the CPU so they fit in a numeric column; the hash-to-string map stays on the host and is used to decode results.

**Device memory and errors.** Device buffers are owned by a small move-only RAII template, `ContenedorMemoria<T>`, which allocates in its constructor and frees in its destructor. CUDA calls go through checking macros that turn error codes into C++ exceptions carrying the file and line. Block and grid sizes come from `cudaOccupancyMaxPotentialBlockSize`.

**Phases 1 and 2: filter and compact.** The threshold and the mode (delays or early flights) live in `__constant__` memory. Each matching element reserves an output slot with `atomicAdd` on a global counter and writes its value there, so the host receives a dense list of matches and their count. Missing values (NaN) are skipped.

**Phase 3: four reductions.** The same maximum or minimum is computed four ways, and the four results must agree:

| Variant | Approach |
|---|---|
| V1 | Every thread issues one `atomicMax` or `atomicMin` on a single global cell |
| V2 | Each block loads its values into shared memory with one halo cell per side; every thread takes the extreme of its three-cell neighbourhood before the atomic |
| V3 | As V2, then neighbours are paired in shared memory so only even threads touch global memory, halving the atomic operations |
| V4 | Tree reduction in shared memory. Each thread loads two elements, the block size is a template parameter so the loop is unrolled at compile time, and the last warp is unrolled with `__syncwarp`. Passes repeat until at most 10 values remain, which the CPU finishes |

**Phase 4: histogram.** Airport IDs are sparse, so the host first remaps them to dense bin indices. Each block then counts into its own shared-memory histogram with `atomicAdd` and merges it into the global histogram once at the end, which keeps contention on global memory low. The host sorts the result, applies the minimum-flights threshold and prints a bar chart.

**CSV parser.** The file is memory-mapped and split into one chunk per hardware thread. Each chunk is aligned to a line boundary and parsed by its own `std::async` task into thread-local columns, which are concatenated at the end. Integers use `std::from_chars`; floats use a small hand-written parser.

## How the cloud side works

- **Client.** After each phase the program builds a JSON envelope (user, UTC timestamp, phase, parameters, results, duration) and posts it with cpp-httplib.
- **API.** FastAPI with asyncpg. The payload is validated by a Pydantic discriminated union keyed on the phase, with unknown fields rejected, so any mismatch between client and server fails at upload time with a 422. Endpoints: `POST /api/ejecuciones`, `GET /api/ejecuciones` (filters, whitelisted sorting, pagination), `GET /api/ejecuciones/{id}`, `GET /api/health`, and Swagger UI at `/api/docs`.
- **Database.** PostgreSQL 16 with a single table. Parameters and results differ per phase and are stored as JSONB; timestamp, user and phase are indexed.
- **Proxy and viewer.** nginx routes `/api/` to the API and everything else to a static viewer built with DataTables in server-side mode and Pico.css. The viewer offers filters by user, phase and date range, sorting, pagination, a 30-second auto-refresh and a detail dialog per run.
- **Operations.** Docker Compose defines the four services with health checks and start-up ordering. `cloud/server-bootstrap/` holds the scripts and the systemd unit used to deploy the stack on an ARM64 Linux server.

## Build and run

Requirements:

- Windows 10 or 11 (x64) with an NVIDIA GPU
- Visual Studio 2022 with the MSVC v143 toolset, version 14.39
- CUDA Toolkit 12.3 with its Visual Studio integration
- Docker, only for the optional backend

The project pins MSVC 14.39 because CUDA 12.3 does not build against newer versions of the MSVC standard library (error `STL1002`). That toolset version is available in the Visual Studio Installer as an individual component.

Steps:

1. Clone the repository.
2. Download the dataset (see [Dataset](#dataset)) and save it as `data/Airline_dataset.csv` in the repository root.
3. Open `PL2_Aerolineas.sln`, select `Release | x64`, then build and run.
4. Press Enter at the first prompt to use the default dataset path, or type another path, and pick a phase from the menu.

The default path is resolved from the working directory, which is the project folder when the program is started from Visual Studio.

### Optional: run the backend locally

```powershell
cd cloud
cp .env.example .env    # then set POSTGRES_PASSWORD in .env
docker compose up -d
```

The viewer is served at `http://localhost/` and the API documentation at `http://localhost/api/docs`. The client uploads to `http://localhost` by default; set the `PL2_CLOUD_URL` environment variable to use another address.

The API has no authentication, which was outside the scope of the assignment. Do not expose it to the internet as it is.

## Dataset

The program was developed against the [US Airline Dataset](https://www.kaggle.com/datasets/shaivyac/us-airline-dataset) published on Kaggle: a single file, `Airline_dataset.csv` (126 MB, 14 columns, about 1.2 million US domestic flights), built from the on-time performance data of the US Bureau of Transportation Statistics. The file is not included in the repository.

The program skips the header row and reads these columns by position, counted from 0 (column 0 is a row number):

| Column | Name | Content |
|---|---|---|
| 3 | `TAIL_NUM` | Aircraft tail number |
| 5 | `ORIGIN_SEQ_ID` | Origin airport, numeric ID |
| 6 | `ORIGIN_AIRPORT` | Origin airport code |
| 7 | `DEST_SEQ_ID` | Destination airport, numeric ID |
| 8 | `DEST_AIRPORT` | Destination airport code |
| 10 | `DEP_DELAY` | Departure delay in minutes (negative means early) |
| 12 | `ARR_DELAY` | Arrival delay in minutes |
| 13 | `WEATHER_DELAY` | Weather delay in minutes |

Empty cells are loaded as missing values. Any other CSV with the same column positions works too.

## Repository layout

```text
PL2_Aerolineas.sln          Visual Studio solution
PL2_Aerolineas/
  include/                  Headers: RAII device buffer, kernel launcher, CSV parser, cloud client
    third_party/            cpp-httplib and nlohmann/json
  src/host/                 CPU side: menu, CSV parser, HTTP client
  src/kernels/              CUDA kernels
  src/common/               CUDA error-checking macros
cloud/
  api/                      FastAPI service and its Dockerfile
  db/                       PostgreSQL schema
  proxy/                    nginx configuration
  web/                      Static viewer
  server-bootstrap/         Deployment scripts and systemd unit
  docker-compose.yml
```

## Notes for readers

The project targets Windows only: the parser uses Win32 file mapping and the build is a Visual Studio project.

Identifiers, comments and on-screen text are in Spanish, the language of the course. `PL2` in file names is the course's label for this assignment. A short glossary:

| Spanish | English |
|---|---|
| retraso | delay |
| salida, llegada | departure, arrival |
| matrícula | tail number |
| aeropuerto | airport |
| umbral | threshold |
| hilo | thread |
| fase | phase |
| ejecución | run |

## Context

Individual coursework for Advanced Programming Paradigms, part of the degree in Mathematics and Computing (Grado en Matemáticas y Computación) at the University of Alcalá, 2025/26.

## License

The project code is released under the [MIT License](LICENSE). The repository also includes [cpp-httplib](https://github.com/yhirose/cpp-httplib) 0.18.5 and [nlohmann/json](https://github.com/nlohmann/json) 3.11.3 under `PL2_Aerolineas/include/third_party/`, both MIT-licensed by their authors.

## Author

Juan Gil Aragonés · [LinkedIn](https://www.linkedin.com/in/juangilaragones)
