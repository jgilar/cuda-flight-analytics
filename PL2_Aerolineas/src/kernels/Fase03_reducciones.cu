#include <stdio.h>
#include <cmath>
#include <cuda_runtime.h>
#include <chrono>
#include <iostream>
#include <vector>
#include <device_launch_parameters.h>

#include "../../include/LanzadorKernel.hpp"
#include "../../src/common/GestorErroresCuda.hpp"
#include "../../include/ContenedorMemoria.hpp"
#include "Kernels.cuh"

// Limites para inicializar el minimo y el maximo en enteros de comparacion
#define EXT_MIN -2147483647
#define EXT_MAX 2147483647

// Variante 3.1: Simple
__global__ void d_reduccion_v1(const float* d_col, int* d_resultado, size_t n, bool esMaximo) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;

    if (idx < n) {
        float fval = d_col[idx];
        if (!isnan(fval)) {
            int val = (int)fval; // Truncamos la parte decimal
            if (esMaximo) {
                atomicMax(d_resultado, val);
            } else {
                atomicMin(d_resultado, val);
            }
        }
    }
}

// Variante 3.2: Basica
__global__ void d_reduccion_v2(const float* d_col, int* d_resultado, size_t n, bool esMaximo) {
    extern __shared__ int s_mem[];
    int tid = threadIdx.x;
    int idx = blockIdx.x * blockDim.x + tid;
    int val_def = esMaximo ? EXT_MIN : EXT_MAX;

    // Inicializacion para evitar memoria sin inicializar en los bordes
    s_mem[tid + 1] = val_def;

    // Guardamos el valor de cada hilo en la memoria compartida
    if (idx < n) {
        float fval = d_col[idx];
        if (!isnan(fval)) {
            s_mem[tid + 1] = (int)fval;
        }
    }

    // El primer hilo establece el primer valor al del hilo anterior (ultimo del bloque anterior)
    if (tid == 0) {
        s_mem[0] = val_def;
        if (idx > 0) {
            float fval = d_col[idx - 1];
            if (!isnan(fval)) {
                s_mem[0] = (int)fval;
            }
        }
    }
    // El ultimo hilo establece el ultimo valor al del hilo siguiente (primero del bloque siguiente)
    if (tid == blockDim.x - 1) {
        s_mem[blockDim.x + 1] = val_def;
        if (idx + 1 < n) {
            float fval = d_col[idx + 1];
            if (!isnan(fval)) {
                s_mem[blockDim.x + 1] = (int)fval;
            }
        }
    }
    // Esperamos a que los hilos hayan cargado sus valores en memoria compartida.
    __syncthreads();

    // Calculamos el max/min de las 3 posiciones adyacentes.
    if (idx < n) {
        if (esMaximo) {
            int extremo_local = max(max(s_mem[tid], s_mem[tid + 1]), s_mem[tid + 2]);
            atomicMax(d_resultado, extremo_local);
        } else {
            int extremo_local = min(min(s_mem[tid], s_mem[tid + 1]), s_mem[tid + 2]);
            atomicMin(d_resultado, extremo_local);
        }
    }
}

// Variante 3.3: Intermedia
__global__ void d_reduccion_v3(const float* d_col, int* d_resultado, size_t n, bool esMaximo) {
    extern __shared__ int s_mem[];

    int tid = threadIdx.x;
    int idx = blockIdx.x * blockDim.x + tid;
    int val_def = esMaximo ? EXT_MIN : EXT_MAX;

    // Inicializacion para evitar memoria sin inicializar en los bordes
    s_mem[tid + 1] = val_def;

    // Guardamos el valor de cada hilo en la memoria compartida
    if (idx < n) {
        float fval = d_col[idx];
        if (!isnan(fval)) {
            s_mem[tid + 1] = (int)fval;
        }
    }

    // El primer hilo establece el primer valor al del hilo anterior (ultimo del bloque anterior)
    if (tid == 0) {
        s_mem[0] = val_def;
        if (idx > 0) {
            float fval = d_col[idx - 1];
            if (!isnan(fval)) s_mem[0] = (int)fval;
        }
    }

    // El ultimo hilo establece el ultimo valor al del hilo siguiente (primero del bloque siguiente)
    if (tid == blockDim.x - 1) {
        s_mem[blockDim.x + 1] = val_def;
        if (idx + 1 < n) {
            float fval = d_col[idx + 1];
            if (!isnan(fval)) s_mem[blockDim.x + 1] = (int)fval;
        }
    }
    // Esperamos a que los hilos hayan cargado sus valores en memoria compartida.
    __syncthreads();

    // Consulta de 3 posiciones y guardado en registro local
    int extremo_local = val_def;
    if (idx < n) {
        extremo_local = esMaximo ?
            max(max(s_mem[tid], s_mem[tid + 1]), s_mem[tid + 2]) :
            min(min(s_mem[tid], s_mem[tid + 1]), s_mem[tid + 2]);
    }

    // Espera a que todos lean antes de que ninguno sobreescriba (evita condicion de carrera)
    __syncthreads();

    // Guarda en memoria compartida (en su posicion)
    if (idx < n) {
        s_mem[tid + 1] = extremo_local;
    }

    // Esperamos a que todos hayan guardado su nuevo valor
    __syncthreads();

    // Hilos pares operan atomicamente a memoria global
    if (idx < n && (tid % 2 == 0)) {
        int mi_val = s_mem[tid + 1];
        int sig_val = val_def;

        if (tid + 1 < blockDim.x && idx + 1 < n) {
            sig_val = s_mem[tid + 2];
        }

        if (esMaximo) {
            int extremo_par = max(mi_val, sig_val);
            atomicMax(d_resultado, extremo_par);
        } else {
            int extremo_par = min(mi_val, sig_val);
            atomicMin(d_resultado, extremo_par);
        }
    }
}

// Variante 3.4: Patron de Reduccion Paralelo
// Desenrollado del ultimo warp. Plantilla para que se establezca en tiempo de compilacion el tamano del bloque y si buscamos maximo o minimo.
// Los hilos pertenecen al mismo warp debemos llamar a __syncwarp() para esperar a que todos acaben.
template <unsigned int tamanoBloque, bool buscarMaximo>
__device__ void reduccionWarp(volatile int *shMemDatos, unsigned int tid) {
    if (tamanoBloque >= 64) { shMemDatos[tid] = buscarMaximo ? max((int)shMemDatos[tid], (int)shMemDatos[tid + 32]) : min((int)shMemDatos[tid], (int)shMemDatos[tid + 32]); __syncwarp(); }
    if (tamanoBloque >= 32) { shMemDatos[tid] = buscarMaximo ? max((int)shMemDatos[tid], (int)shMemDatos[tid + 16]) : min((int)shMemDatos[tid], (int)shMemDatos[tid + 16]); __syncwarp(); }
    if (tamanoBloque >= 16) { shMemDatos[tid] = buscarMaximo ? max((int)shMemDatos[tid], (int)shMemDatos[tid + 8])  : min((int)shMemDatos[tid], (int)shMemDatos[tid + 8]); __syncwarp(); }
    if (tamanoBloque >= 8)  { shMemDatos[tid] = buscarMaximo ? max((int)shMemDatos[tid], (int)shMemDatos[tid + 4])  : min((int)shMemDatos[tid], (int)shMemDatos[tid + 4]); __syncwarp(); }
    if (tamanoBloque >= 4)  { shMemDatos[tid] = buscarMaximo ? max((int)shMemDatos[tid], (int)shMemDatos[tid + 2])  : min((int)shMemDatos[tid], (int)shMemDatos[tid + 2]); __syncwarp(); }
    if (tamanoBloque >= 2)  { shMemDatos[tid] = buscarMaximo ? max((int)shMemDatos[tid], (int)shMemDatos[tid + 1])  : min((int)shMemDatos[tid], (int)shMemDatos[tid + 1]); __syncwarp(); }
}

// Usamos una plantilla para establecer en tiempo de compilacion el tamano del bloque y si buscamos maximo o minimo.
template <unsigned int tamanoBloque, bool buscarMaximo>
// Informamos de que los punteros de entrada son de solo lectura para permitir optimizaciones del compilador con __restrict__.
// La funcion recibe un flag para saber si es la primera pasada (lectura de float) o las siguientes (lectura de int, ya que ya habremos truncado).
__global__ void d_reduccion_v4(const float* __restrict__ d_in_f, const int* __restrict__ d_in_i, int* __restrict__ d_out, size_t n, bool primeraPasada) {
    extern __shared__ int shMemDatos[];
    unsigned int tid = threadIdx.x;

    // El hilo procesa 2 elementos durante la carga global (duplica el trabajo por bloque)
    unsigned int i = blockIdx.x * (tamanoBloque * 2) + tid;
    int val_def = buscarMaximo ? EXT_MIN : EXT_MAX;

    int val1 = val_def;
    int val2 = val_def;

    // Carga desde memoria global con validacion de limites y truncamiento
    if (primeraPasada) {
        if (i < n && !isnan(d_in_f[i])) val1 = (int)d_in_f[i];
        if (i + tamanoBloque < n && !isnan(d_in_f[i + tamanoBloque])) val2 = (int)d_in_f[i + tamanoBloque];
    } else {
        if (i < n) val1 = d_in_i[i];
        if (i + tamanoBloque < n) val2 = d_in_i[i + tamanoBloque];
    }

    // Primera suma/reduccion ocurre al cargar en memoria compartida
    shMemDatos[tid] = buscarMaximo ? max(val1, val2) : min(val1, val2);
    __syncthreads();


    // Desenrollado de la reduccion en memoria compartida (los hilos aun pertenecen a distintos warps debemos llamar a __syncthreads() para esperar a que todos acaben)
    if (tamanoBloque >= 1024) { if (tid < 512) { shMemDatos[tid] = buscarMaximo ? max(shMemDatos[tid], shMemDatos[tid + 512]) : min(shMemDatos[tid], shMemDatos[tid + 512]); } __syncthreads(); }
    if (tamanoBloque >= 512) { if (tid < 256) { shMemDatos[tid] = buscarMaximo ? max(shMemDatos[tid], shMemDatos[tid + 256]) : min(shMemDatos[tid], shMemDatos[tid + 256]); } __syncthreads(); }
    if (tamanoBloque >= 256) { if (tid < 128) { shMemDatos[tid] = buscarMaximo ? max(shMemDatos[tid], shMemDatos[tid + 128]) : min(shMemDatos[tid], shMemDatos[tid + 128]); } __syncthreads(); }
    if (tamanoBloque >= 128) { if (tid < 64)  { shMemDatos[tid] = buscarMaximo ? max(shMemDatos[tid], shMemDatos[tid + 64])  : min(shMemDatos[tid], shMemDatos[tid + 64]);  } __syncthreads(); }

    // Desenrollado del ultimo warp
    if (tid < 32) reduccionWarp<tamanoBloque, buscarMaximo>(shMemDatos, tid);

    // Escritura del resultado del bloque a memoria global
    if (tid == 0) d_out[blockIdx.x] = shMemDatos[0];
}

// Funcion para comprimir la instanciacion de las plantillas de V4
template <unsigned int TamanoBloque>
void lanzar_v4(int grid, size_t memoria_compartida, bool esMaximo, const float* d_col, int* in, int* out, int n, bool primera) {
    if (esMaximo) {
        d_reduccion_v4<TamanoBloque, true><<<grid, TamanoBloque, memoria_compartida>>>(
            primera ? d_col : nullptr, primera ? nullptr : in, out, n, primera);
    } else {
        d_reduccion_v4<TamanoBloque, false><<<grid, TamanoBloque, memoria_compartida>>>(
            primera ? d_col : nullptr, primera ? nullptr : in, out, n, primera);
    }
}


namespace metodos_kernel {

    ResultadoFase03 fase03_reduccion(const float* d_columna, size_t num_elementos, bool esMaximo) {
        // Establecer un valor inicial para la reduccion dependiendo de si buscamos maximo o minimo
        int val_def = esMaximo ? EXT_MIN : EXT_MAX;

        ContenedorMemoria<int> mem_resultado(1);

        TamanoKernel config = LanzadorKernel::calcularTamano((const void*)d_reduccion_v1, num_elementos);
        int grids = config.tamanoGrid;

        // Contenedores para la version V4 (Patron de Reduccion Sucesivo)
        ContenedorMemoria<int> mem_v4_out1(grids);
        ContenedorMemoria<int> mem_v4_out2(grids);

        // Obtencion de los punteros crudos para interoperar con los kernels CUDA
        int* d_resultado = mem_resultado.obtener();
        int* d_v4_out1   = mem_v4_out1.obtener();
        int* d_v4_out2   = mem_v4_out2.obtener();

        const auto imprimirTiempo = [](const char* nombre, auto inicio, auto fin, int res) {
            auto ms = std::chrono::duration_cast<std::chrono::microseconds>(fin - inicio).count() / 1000.0;
            printf("  - %s: %d minutos (%.3f ms)\n", nombre, res, ms);
        };

        printf("\n  Iniciando FASE 03:\n");

        // V1
        int h_resultado_v1 = val_def;
        CUDA_CHECK(cudaMemcpy(d_resultado, &h_resultado_v1, sizeof(int), cudaMemcpyHostToDevice));

        auto t0_v1 = std::chrono::high_resolution_clock::now();
        d_reduccion_v1<<<config.tamanoGrid, config.tamanoBloque>>>(d_columna, d_resultado, num_elementos, esMaximo);
        CUDA_CHECK_ASYNC_ERROR();

        auto t1_v1 = std::chrono::high_resolution_clock::now();
        CUDA_CHECK(cudaMemcpy(&h_resultado_v1, d_resultado, sizeof(int), cudaMemcpyDeviceToHost));
        imprimirTiempo("[V1] Simple         ", t0_v1, t1_v1, h_resultado_v1);

        // V2
        int h_res_v2 = val_def;
        CUDA_CHECK(cudaMemcpy(d_resultado, &h_res_v2, sizeof(int), cudaMemcpyHostToDevice));
        // necesitamos sharedMem = n hilos + 1 por la izquierda para el primer hilo y + 1 por la derecha para el ultimo
        size_t memoria_compartida2 = (config.tamanoBloque + 2) * sizeof(int);

        auto t0_v2 = std::chrono::high_resolution_clock::now();
        d_reduccion_v2<<<config.tamanoGrid, config.tamanoBloque, memoria_compartida2>>>(d_columna, d_resultado, num_elementos, esMaximo);
        CUDA_CHECK_ASYNC_ERROR();

        auto t1_v2 = std::chrono::high_resolution_clock::now();
        CUDA_CHECK(cudaMemcpy(&h_res_v2, d_resultado, sizeof(int), cudaMemcpyDeviceToHost));
        imprimirTiempo("[V2] Basica         ", t0_v2, t1_v2, h_res_v2);

        // V3
        int h_res_v3 = val_def;
        CUDA_CHECK(cudaMemcpy(d_resultado, &h_res_v3, sizeof(int), cudaMemcpyHostToDevice));
        // necesitamos sharedMem = n hilos + 1 por la izquierda para el primer hilo y + 1 por la derecha para el ultimo
        size_t memoria_compartida3 = (config.tamanoBloque + 2)* sizeof(int);

        auto t0_v3 = std::chrono::high_resolution_clock::now();
        d_reduccion_v3<<<config.tamanoGrid, config.tamanoBloque, memoria_compartida3>>>(d_columna, d_resultado, num_elementos, esMaximo);
        CUDA_CHECK_ASYNC_ERROR();

        auto t1_v3 = std::chrono::high_resolution_clock::now();
        CUDA_CHECK(cudaMemcpy(&h_res_v3, d_resultado, sizeof(int), cudaMemcpyDeviceToHost));
        imprimirTiempo("[V3] Intermedia     ", t0_v3, t1_v3, h_res_v3);

        // V4
        size_t memoria_compartida4 = config.tamanoBloque * sizeof(int);
        auto t0_v4 = std::chrono::high_resolution_clock::now();

        int elementos_hoy = num_elementos;
        int* arr_entrada = d_v4_out1;
        int* arr_salida = d_v4_out1;
        bool primera_iteracion = true;

        // Reducciones hasta obtener un vector de tamano <= 10
        while (elementos_hoy > 10) {
            // Cada hilo procesa 2 elementos en la carga global, por lo que el numero de bloques necesarios se reduce a la mitad.
            int grid_lanzamiento = (elementos_hoy + (config.tamanoBloque * 2) - 1) / (config.tamanoBloque * 2);

            // Permitimos que el parametro tamanoBloque se calcule en tiempo de compilacion.
            switch (config.tamanoBloque) {
                case 1024: lanzar_v4<1024>(grid_lanzamiento, memoria_compartida4, esMaximo, d_columna, arr_entrada, arr_salida, elementos_hoy, primera_iteracion); break;
                case 512: lanzar_v4<512>(grid_lanzamiento, memoria_compartida4, esMaximo, d_columna, arr_entrada, arr_salida, elementos_hoy, primera_iteracion); break;
                case 256: lanzar_v4<256>(grid_lanzamiento, memoria_compartida4, esMaximo, d_columna, arr_entrada, arr_salida, elementos_hoy, primera_iteracion); break;
                case 128: lanzar_v4<128>(grid_lanzamiento, memoria_compartida4, esMaximo, d_columna, arr_entrada, arr_salida, elementos_hoy, primera_iteracion); break;
                case 64:  lanzar_v4<64>(grid_lanzamiento, memoria_compartida4, esMaximo, d_columna, arr_entrada, arr_salida, elementos_hoy, primera_iteracion); break;
                case 32:  lanzar_v4<32>(grid_lanzamiento, memoria_compartida4, esMaximo, d_columna, arr_entrada, arr_salida, elementos_hoy, primera_iteracion); break;
                default: break;
            }
            CUDA_CHECK_ASYNC_ERROR();

            elementos_hoy = grid_lanzamiento;
            primera_iteracion = false;

            // Intercambio de buffers para reducciones sucesivas
            arr_entrada = arr_salida;
            arr_salida = (arr_salida == d_v4_out1) ? d_v4_out2 : d_v4_out1;
        }

        auto t1_v4 = std::chrono::high_resolution_clock::now();

        // Resolucion final en CPU iterando los ultimos valores residuales
        std::vector<int> arr_final(elementos_hoy);
        CUDA_CHECK(cudaMemcpy(arr_final.data(), arr_entrada, elementos_hoy * sizeof(int), cudaMemcpyDeviceToHost));

        int res_v4 = val_def;
        for (int i = 0; i < elementos_hoy; i++) {
            res_v4 = esMaximo ? std::max(res_v4, arr_final[i]) : std::min(res_v4, arr_final[i]);
        }

        imprimirTiempo("[V4] Patron Red.    ", t0_v4, t1_v4, res_v4);

        ResultadoFase03 out;
        out.simple     = h_resultado_v1;
        out.basica     = h_res_v2;
        out.intermedia = h_res_v3;
        out.reduccion  = res_v4;
        return out;
    }
}
