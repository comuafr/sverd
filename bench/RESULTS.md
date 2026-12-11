# M-1 : résultats de l'expérience oracle

Produit par `bench/run.py` le 2026-12-11. Ne pas modifier à la main.

- Machine : Intel Core Processor (Haswell, no TSX), x86_64, cœur 2, meilleur temps sur 2 passes
- Ubuntu clang version 23.1.8 (++20261201073802+07d1eed783f3-1~exp1~20261201193827.102)
- Ubuntu flang version 23.1.8 (++20261201073802+07d1eed783f3-1~exp1~20261201193827.102)
- GNU Fortran (Ubuntu 15.2.0-16ubuntu1) 15.2.0

## Variantes

- **1** : C++ idiomatique, `-O3 -march=native`
- **2** : C++ expert (`__restrict`, `omp simd`, `-fno-math-errno`, libmvec)
- **3f** : Fortran, flang `-O3 -march=native`
- **3g** : Fortran, gfortran `-O3 -march=native`
- **3f+** : Fortran, flang `-O3 -ffast-math -march=native -fveclib=libmvec`
- **3g+** : Fortran, gfortran `-Ofast -march=native`
- **4** : LLVM IR annoté à la main (cible de `sverdc`), `opt -O3` puis `llc`
- **S** : Sverd compilé par `sverdc -O3 -march=native -fveclib=libmvec`, sans ce qu'il ne sait pas encore faire (`parallel for`, `[[pure]]`)
- **5p** : plafond : source de (2) avec Polly
- **5h** : plafond : tuilage à la main

Les variantes 6 (Mojo) et 7 (Chapel) ne sont pas encore mesurées.

## Temps, taille en cache (ns par unité de travail)

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy (n = 1000) | 0.126 | 0.128 | 0.129 | 0.167 | 0.127 | 0.169 | 0.128 | 0.127 | – | – |
| dot (n = 1000) | 1.349 | 0.124 | 1.408 | 0.940 | 0.117 | 0.394 | 0.119 | 0.120 | – | – |
| norm (n = 2000) | 1.358 | 0.109 | 1.371 | 0.946 | 0.110 | 0.400 | 0.108 | 0.108 | – | – |
| expsum (n = 2000) | 6.242 | 1.479 | 6.109 | 1.753 | 1.498 | 1.584 | 1.466 | 1.513 | – | – |
| prefix (n = 1000) | 0.837 | 0.816 | 0.811 | 0.815 | 0.811 | 0.806 | 0.810 | 0.815 | – | – |
| stencil (n = 40) | 0.511 | 0.413 | 0.462 | 0.427 | 0.464 | 0.437 | 0.460 | 0.459 | 0.583 | 0.545 |
| dgemm (n = 32) | 0.148 | 0.149 | 0.149 | 0.140 | 0.153 | 0.141 | 0.151 | 0.148 | 0.175 | 0.060 |
| spmv (n = 200) | 0.646 | 0.725 | 0.667 | 0.967 | 0.740 | 0.837 | 0.719 | 0.718 | – | – |
| nbody (n = 256) | 3.362 | 3.512 | 3.382 | 3.510 | 3.506 | 3.533 | 3.508 | 3.504 | – | – |
| integrate (n = 1000) | 2.999 | 0.911 | 1.362 | 1.355 | 0.887 | 1.355 | 0.919 | 0.921 | – | – |
| transpose (n = 40) | 0.347 | 0.293 | 0.241 | 0.460 | 0.239 | 0.570 | 0.287 | 0.286 | – | – |

## Accélération par rapport à (1), taille en cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 0.985 | 0.978 | 0.754 | 0.992 | 0.745 | 0.982 | 0.990 | – | – |
| dot | 1.000 | 10.87 | 0.958 | 1.435 | 11.51 | 3.426 | 11.36 | 11.22 | – | – |
| norm | 1.000 | 12.50 | 0.991 | 1.436 | 12.37 | 3.399 | 12.61 | 12.61 | – | – |
| expsum | 1.000 | 4.222 | 1.022 | 3.561 | 4.167 | 3.941 | 4.257 | 4.126 | – | – |
| prefix | 1.000 | 1.025 | 1.032 | 1.027 | 1.032 | 1.038 | 1.034 | 1.027 | – | – |
| stencil | 1.000 | 1.238 | 1.106 | 1.197 | 1.100 | 1.168 | 1.111 | 1.112 | 0.875 | 0.937 |
| dgemm | 1.000 | 0.996 | 0.990 | 1.053 | 0.965 | 1.053 | 0.978 | 1.000 | 0.844 | 2.459 |
| spmv | 1.000 | 0.891 | 0.968 | 0.668 | 0.874 | 0.772 | 0.898 | 0.900 | – | – |
| nbody | 1.000 | 0.957 | 0.994 | 0.958 | 0.959 | 0.952 | 0.958 | 0.959 | – | – |
| integrate | 1.000 | 3.291 | 2.202 | 2.214 | 3.380 | 2.214 | 3.265 | 3.256 | – | – |
| transpose | 1.000 | 1.185 | 1.441 | 0.756 | 1.451 | 0.610 | 1.208 | 1.213 | – | – |

## Temps, taille hors cache (ns par unité de travail)

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy (n = 8000000) | 1.879 | 1.847 | 1.822 | 1.867 | 1.853 | 1.857 | 1.809 | 1.784 | – | – |
| dot (n = 8000000) | 1.964 | 1.645 | 1.862 | 1.742 | 1.622 | 1.658 | 1.615 | 1.627 | – | – |
| norm (n = 16000000) | 1.560 | 0.969 | 1.570 | 1.281 | 0.960 | 0.982 | 0.980 | 0.979 | – | – |
| expsum (n = 16000000) | 6.364 | 1.703 | 6.116 | 1.891 | 1.654 | 1.793 | 1.644 | 1.656 | – | – |
| prefix (n = 8000000) | 1.949 | 1.875 | 1.779 | 1.821 | 1.799 | 1.795 | 1.815 | 1.814 | – | – |
| stencil (n = 2000) | 2.111 | 2.106 | 2.043 | 2.163 | 2.058 | 2.098 | 2.098 | 2.132 | 5.220 | 0.954 |
| dgemm (n = 1000) | 0.269 | 0.281 | 0.270 | 0.251 | 0.282 | 0.239 | 0.263 | 0.274 | 0.136 | 0.109 |
| spmv (n = 2000000) | 6.313 | 6.525 | 6.126 | 6.707 | 6.038 | 5.876 | 6.513 | 6.382 | – | – |
| nbody (n = 4096) | 3.414 | 3.523 | 3.414 | 3.509 | 3.505 | 3.525 | 3.513 | 3.508 | – | – |
| integrate (n = 10000000) | 3.005 | 0.894 | 1.365 | 1.366 | 0.887 | 1.366 | 0.900 | 0.900 | – | – |
| transpose (n = 4000) | 17.89 | 18.66 | 18.21 | 17.92 | 18.95 | 17.08 | 17.57 | 17.71 | – | – |

## Accélération par rapport à (1), taille hors cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 1.017 | 1.031 | 1.007 | 1.014 | 1.012 | 1.039 | 1.053 | – | – |
| dot | 1.000 | 1.194 | 1.055 | 1.127 | 1.211 | 1.185 | 1.216 | 1.207 | – | – |
| norm | 1.000 | 1.610 | 0.993 | 1.217 | 1.624 | 1.588 | 1.592 | 1.593 | – | – |
| expsum | 1.000 | 3.738 | 1.041 | 3.366 | 3.847 | 3.550 | 3.870 | 3.844 | – | – |
| prefix | 1.000 | 1.039 | 1.096 | 1.070 | 1.083 | 1.085 | 1.073 | 1.074 | – | – |
| stencil | 1.000 | 1.002 | 1.033 | 0.976 | 1.026 | 1.006 | 1.006 | 0.990 | 0.404 | 2.212 |
| dgemm | 1.000 | 0.959 | 0.997 | 1.072 | 0.954 | 1.126 | 1.023 | 0.983 | 1.984 | 2.461 |
| spmv | 1.000 | 0.968 | 1.030 | 0.941 | 1.046 | 1.074 | 0.969 | 0.989 | – | – |
| nbody | 1.000 | 0.969 | 1.000 | 0.973 | 0.974 | 0.968 | 0.972 | 0.973 | – | – |
| integrate | 1.000 | 3.363 | 2.202 | 2.201 | 3.388 | 2.200 | 3.338 | 3.341 | – | – |
| transpose | 1.000 | 0.959 | 0.983 | 0.998 | 0.944 | 1.047 | 1.018 | 1.010 | – | – |

## Vectorisation et taille de code

Largeur du plus grand registre vectoriel utilisé (bits, 0 = scalaire) et taille de la section `.text` de l'objet (octets).

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 256 / 489 | 256 / 249 | 256 / 300 | 256 / 189 | 256 / 300 | 256 / 189 | 256 / 249 | 256 / 249 | – | – |
| dot | 0 / 212 | 256 / 322 | 0 / 180 | 256 / 226 | 256 / 311 | 256 / 214 | 256 / 273 | 256 / 273 | – | – |
| norm | 0 / 193 | 256 / 307 | 0 / 215 | 256 / 224 | 256 / 314 | 256 / 230 | 256 / 258 | 256 / 258 | – | – |
| expsum | 0 / 94 | 256 / 546 | 0 / 379 | 256 / 305 | 256 / 563 | 256 / 306 | 256 / 505 | 256 / 505 | – | – |
| prefix | 0 / 211 | 0 / 211 | 0 / 227 | 0 / 53 | 0 / 227 | 0 / 53 | 0 / 211 | 0 / 211 | – | – |
| stencil | 256 / 1874 | 256 / 1330 | 256 / 824 | 256 / 641 | 256 / 824 | 256 / 657 | 256 / 995 | 256 / 979 | 256 / 1967 | 256 / 931 |
| dgemm | 256 / 725 | 256 / 412 | 256 / 478 | 256 / 1031 | 256 / 478 | 256 / 1031 | 256 / 412 | 256 / 412 | 256 / 5909 | 256 / 2493 |
| spmv | 0 / 310 | 256 / 747 | 0 / 237 | 256 / 460 | 256 / 736 | 256 / 424 | 256 / 714 | 256 / 714 | – | – |
| nbody | 0 / 413 | 256 / 536 | 0 / 457 | 256 / 483 | 256 / 513 | 256 / 494 | 256 / 473 | 256 / 473 | – | – |
| integrate | 0 / 369 | 256 / 968 | 0 / 488 | 0 / 377 | 256 / 1151 | 0 / 369 | 256 / 948 | 256 / 948 | – | – |
| transpose | 0 / 971 | 0 / 582 | 0 / 262 | 0 / 100 | 0 / 262 | 0 / 100 | 0 / 582 | 0 / 582 | – | – |

## Critères de décision (plan §9, M-1)

- **A, parité** contre le meilleur de (2), (3f), (3g) : performance de (4) = **98 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : transpose small (0.84), stencil small (0.90), spmv small (0.93).
- **A, parité** contre le meilleur de (2) et les quatre Fortran, fast-math compris : performance de (4) = **96 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : transpose small (0.83), stencil small (0.90), spmv large (0.90).
- **B, valeur par défaut** : (4) dépasse (1) d'au moins 30 % sur **4 kernels** en cache (seuil : 3) : norm (×12.61), dot (×11.36), expsum (×4.26), integrate (×3.27).
- **C, plafond** dgemm en cache : (4) / (5h) = **2.51** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** dgemm hors cache : (4) / (5h) = **2.41** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil en cache : (4) / (5h) = **0.84** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil hors cache : (4) / (5h) = **2.20** (au-delà de 2, l'étude MLIR est avancée).
- **D, positionnement** : non mesuré (variantes 6 et 7 absentes).

## Code généré par `sverdc` contre l'IR oracle (plan §9, M4)

Performance de (S) rapportée à celle de (4) : 1 est la parité, moins de 1 est plus lent.

| kernel | en cache | hors cache |
|---|---:|---:|
| daxpy | 1.01 | 1.01 |
| dot | 0.99 | 0.99 |
| norm | 1.00 | 1.00 |
| expsum | 0.97 | 0.99 |
| prefix | 0.99 | 1.00 |
| stencil | 1.00 | 0.98 |
| dgemm | 1.02 | 0.96 |
| spmv | 1.00 | 1.02 |
| nbody | 1.00 | 1.00 |
| integrate | 1.00 | 1.00 |
| transpose | 1.00 | 0.99 |

- **M4, critère 1** : performance de (S) = **100 %** de (4) en moyenne géométrique (cible : 90 %).

## Sverd contre Fortran

Temps du Fortran rapporté à celui de (S) : plus de 1, Sverd est plus rapide. (3f) et (3g) suivent IEEE comme Sverd ; (3f+) et (3g+) sont en fast-math global.

| kernel | 3f | 3g | 3f+ | 3g+ |
|---|---:|---:|---:|---:|
| daxpy, en cache | 1.01 | 1.31 | 1.00 | 1.33 |
| daxpy, hors cache | 1.02 | 1.05 | 1.04 | 1.04 |
| dot, en cache | 11.72 | 7.82 | 0.98 | 3.28 |
| dot, hors cache | 1.14 | 1.07 | 1.00 | 1.02 |
| norm, en cache | 12.73 | 8.78 | 1.02 | 3.71 |
| norm, hors cache | 1.60 | 1.31 | 0.98 | 1.00 |
| expsum, en cache | 4.04 | 1.16 | 0.99 | 1.05 |
| expsum, hors cache | 3.69 | 1.14 | 1.00 | 1.08 |
| prefix, en cache | 1.00 | 1.00 | 1.00 | 0.99 |
| prefix, hors cache | 0.98 | 1.00 | 0.99 | 0.99 |
| stencil, en cache | 1.01 | 0.93 | 1.01 | 0.95 |
| stencil, hors cache | 0.96 | 1.01 | 0.97 | 0.98 |
| dgemm, en cache | 1.01 | 0.95 | 1.04 | 0.95 |
| dgemm, hors cache | 0.99 | 0.92 | 1.03 | 0.87 |
| spmv, en cache | 0.93 | 1.35 | 1.03 | 1.17 |
| spmv, hors cache | 0.96 | 1.05 | 0.95 | 0.92 |
| nbody, en cache | 0.97 | 1.00 | 1.00 | 1.01 |
| nbody, hors cache | 0.97 | 1.00 | 1.00 | 1.00 |
| integrate, en cache | 1.48 | 1.47 | 0.96 | 1.47 |
| integrate, hors cache | 1.52 | 1.52 | 0.99 | 1.52 |
| transpose, en cache | 0.84 | 1.60 | 0.84 | 1.99 |
| transpose, hors cache | 1.03 | 1.01 | 1.07 | 0.96 |
| **moyenne géométrique** | **1.49** | **1.35** | **0.99** | **1.21** |

- Contre le meilleur Fortran de chaque cas (IEEE, (3f) et (3g)) : **1.26** en moyenne géométrique. Cas les moins favorables à Sverd : transpose small (0.84), dgemm large (0.92), stencil small (0.93).
- Contre le meilleur Fortran de chaque cas (tous, fast-math compris) : **0.96** en moyenne géométrique. Cas les moins favorables à Sverd : transpose small (0.84), dgemm large (0.87), spmv large (0.92).

## Contrôle des résultats

Toutes les variantes rendent la même somme de contrôle (tolérance relative 1e-9).
