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
- **S** : Sverd compilé par `sverdc -O3 -march=native -fveclib=libmvec`, sans ce qu'il ne sait pas encore faire (`parallel for`)
- **5p** : plafond : source de (2) avec Polly
- **5h** : plafond : tuilage à la main

Les variantes 6 (Mojo) et 7 (Chapel) ne sont pas encore mesurées.

## Temps, taille en cache (ns par unité de travail)

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy (n = 1000) | 0.127 | 0.131 | 0.128 | 0.166 | 0.127 | 0.167 | 0.127 | 0.127 | – | – |
| dot (n = 1000) | 1.357 | 0.119 | 1.366 | 0.942 | 0.117 | 0.394 | 0.117 | 0.118 | – | – |
| norm (n = 2000) | 1.385 | 0.111 | 1.369 | 0.949 | 0.109 | 0.398 | 0.108 | 0.107 | – | – |
| expsum (n = 2000) | 7.344 | 1.478 | 6.074 | 1.751 | 1.508 | 1.588 | 1.479 | 1.488 | – | – |
| prefix (n = 1000) | 0.819 | 0.815 | 0.812 | 0.813 | 0.815 | 0.811 | 0.814 | 0.814 | – | – |
| stencil (n = 40) | 0.516 | 0.411 | 0.458 | 0.422 | 0.461 | 0.437 | 0.455 | 0.458 | 0.580 | 0.534 |
| dgemm (n = 32) | 0.150 | 0.146 | 0.150 | 0.143 | 0.151 | 0.141 | 0.145 | 0.147 | 0.177 | 0.060 |
| spmv (n = 200) | 0.656 | 0.749 | 0.652 | 0.969 | 0.730 | 0.844 | 0.716 | 0.724 | – | – |
| nbody (n = 256) | 3.373 | 3.531 | 3.432 | 3.514 | 3.509 | 3.525 | 3.518 | 3.498 | – | – |
| integrate (n = 1000) | 2.997 | 0.912 | 1.363 | 1.362 | 0.889 | 1.354 | 0.926 | 0.942 | – | – |
| transpose (n = 40) | 0.346 | 0.292 | 0.240 | 0.450 | 0.240 | 0.578 | 0.293 | 0.289 | – | – |

## Accélération par rapport à (1), taille en cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 0.972 | 0.993 | 0.762 | 0.998 | 0.760 | 0.998 | 0.996 | – | – |
| dot | 1.000 | 11.39 | 0.993 | 1.440 | 11.58 | 3.445 | 11.64 | 11.51 | – | – |
| norm | 1.000 | 12.43 | 1.012 | 1.459 | 12.75 | 3.481 | 12.81 | 12.91 | – | – |
| expsum | 1.000 | 4.967 | 1.209 | 4.194 | 4.869 | 4.625 | 4.966 | 4.935 | – | – |
| prefix | 1.000 | 1.004 | 1.008 | 1.008 | 1.005 | 1.010 | 1.006 | 1.006 | – | – |
| stencil | 1.000 | 1.256 | 1.127 | 1.223 | 1.120 | 1.182 | 1.134 | 1.127 | 0.890 | 0.967 |
| dgemm | 1.000 | 1.026 | 0.997 | 1.048 | 0.991 | 1.061 | 1.028 | 1.018 | 0.847 | 2.509 |
| spmv | 1.000 | 0.876 | 1.007 | 0.677 | 0.899 | 0.778 | 0.917 | 0.906 | – | – |
| nbody | 1.000 | 0.955 | 0.983 | 0.960 | 0.962 | 0.957 | 0.959 | 0.964 | – | – |
| integrate | 1.000 | 3.285 | 2.198 | 2.201 | 3.370 | 2.213 | 3.235 | 3.181 | – | – |
| transpose | 1.000 | 1.185 | 1.440 | 0.768 | 1.442 | 0.598 | 1.179 | 1.196 | – | – |

## Temps, taille hors cache (ns par unité de travail)

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy (n = 8000000) | 1.879 | 1.924 | 1.930 | 1.944 | 1.900 | 1.935 | 1.910 | 1.917 | – | – |
| dot (n = 8000000) | 1.876 | 1.630 | 1.825 | 1.783 | 1.625 | 1.643 | 1.607 | 1.629 | – | – |
| norm (n = 16000000) | 1.575 | 0.958 | 1.627 | 1.310 | 0.977 | 1.005 | 0.984 | 0.983 | – | – |
| expsum (n = 16000000) | 6.733 | 1.745 | 6.161 | 1.990 | 1.709 | 1.817 | 1.698 | 1.715 | – | – |
| prefix (n = 8000000) | 1.869 | 1.881 | 1.861 | 1.874 | 1.837 | 1.884 | 1.871 | 1.878 | – | – |
| stencil (n = 2000) | 2.107 | 2.104 | 2.093 | 2.173 | 2.086 | 2.111 | 2.143 | 2.085 | 5.429 | 0.929 |
| dgemm (n = 1000) | 0.278 | 0.275 | 0.272 | 0.242 | 0.268 | 0.237 | 0.267 | 0.255 | 0.137 | 0.100 |
| spmv (n = 2000000) | 7.491 | 7.758 | 7.651 | 7.661 | 7.319 | 6.664 | 7.375 | 7.593 | – | – |
| nbody (n = 4096) | 3.402 | 3.539 | 3.430 | 3.503 | 3.492 | 3.547 | 3.515 | 3.540 | – | – |
| integrate (n = 10000000) | 3.049 | 0.891 | 1.360 | 1.366 | 0.898 | 1.371 | 0.902 | 0.919 | – | – |
| transpose (n = 4000) | 18.94 | 18.54 | 19.52 | 17.52 | 18.42 | 17.10 | 17.48 | 18.26 | – | – |

## Accélération par rapport à (1), taille hors cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 0.977 | 0.974 | 0.967 | 0.989 | 0.971 | 0.984 | 0.980 | – | – |
| dot | 1.000 | 1.151 | 1.028 | 1.052 | 1.155 | 1.142 | 1.168 | 1.152 | – | – |
| norm | 1.000 | 1.645 | 0.968 | 1.202 | 1.612 | 1.567 | 1.602 | 1.602 | – | – |
| expsum | 1.000 | 3.858 | 1.093 | 3.383 | 3.940 | 3.705 | 3.966 | 3.926 | – | – |
| prefix | 1.000 | 0.994 | 1.004 | 0.998 | 1.017 | 0.992 | 0.999 | 0.995 | – | – |
| stencil | 1.000 | 1.001 | 1.007 | 0.970 | 1.010 | 0.998 | 0.984 | 1.011 | 0.388 | 2.268 |
| dgemm | 1.000 | 1.012 | 1.022 | 1.149 | 1.036 | 1.171 | 1.040 | 1.091 | 2.026 | 2.781 |
| spmv | 1.000 | 0.966 | 0.979 | 0.978 | 1.024 | 1.124 | 1.016 | 0.986 | – | – |
| nbody | 1.000 | 0.961 | 0.992 | 0.971 | 0.974 | 0.959 | 0.968 | 0.961 | – | – |
| integrate | 1.000 | 3.423 | 2.241 | 2.232 | 3.395 | 2.224 | 3.378 | 3.317 | – | – |
| transpose | 1.000 | 1.022 | 0.970 | 1.081 | 1.029 | 1.108 | 1.084 | 1.037 | – | – |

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

- **A, parité** contre le meilleur de (2), (3f), (3g) : performance de (4) = **98 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : transpose small (0.82), stencil small (0.90), dgemm large (0.90).
- **A, parité** contre le meilleur de (2) et les quatre Fortran, fast-math compris : performance de (4) = **96 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : transpose small (0.82), dgemm large (0.89), stencil small (0.90).
- **B, valeur par défaut** : (4) dépasse (1) d'au moins 30 % sur **4 kernels** en cache (seuil : 3) : norm (×12.81), dot (×11.64), expsum (×4.97), integrate (×3.24).
- **C, plafond** dgemm en cache : (4) / (5h) = **2.44** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** dgemm hors cache : (4) / (5h) = **2.67** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil en cache : (4) / (5h) = **0.85** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil hors cache : (4) / (5h) = **2.31** (au-delà de 2, l'étude MLIR est avancée).
- **D, positionnement** : non mesuré (variantes 6 et 7 absentes).

## Code généré par `sverdc` contre l'IR oracle (plan §9, M4)

Performance de (S) rapportée à celle de (4) : 1 est la parité, moins de 1 est plus lent.

| kernel | en cache | hors cache |
|---|---:|---:|
| daxpy | 1.00 | 1.00 |
| dot | 0.99 | 0.99 |
| norm | 1.01 | 1.00 |
| expsum | 0.99 | 0.99 |
| prefix | 1.00 | 1.00 |
| stencil | 0.99 | 1.03 |
| dgemm | 0.99 | 1.05 |
| spmv | 0.99 | 0.97 |
| nbody | 1.01 | 0.99 |
| integrate | 0.98 | 0.98 |
| transpose | 1.01 | 0.96 |

- **M4, critère 1** : performance de (S) = **100 %** de (4) en moyenne géométrique (cible : 90 %).

## Sverd contre Fortran

Temps du Fortran rapporté à celui de (S) : plus de 1, Sverd est plus rapide. (3f) et (3g) suivent IEEE comme Sverd ; (3f+) et (3g+) sont en fast-math global.

| kernel | 3f | 3g | 3f+ | 3g+ |
|---|---:|---:|---:|---:|
| daxpy, en cache | 1.00 | 1.31 | 1.00 | 1.31 |
| daxpy, hors cache | 1.01 | 1.01 | 0.99 | 1.01 |
| dot, en cache | 11.59 | 8.00 | 0.99 | 3.34 |
| dot, hors cache | 1.12 | 1.09 | 1.00 | 1.01 |
| norm, en cache | 12.76 | 8.85 | 1.01 | 3.71 |
| norm, hors cache | 1.65 | 1.33 | 0.99 | 1.02 |
| expsum, en cache | 4.08 | 1.18 | 1.01 | 1.07 |
| expsum, hors cache | 3.59 | 1.16 | 1.00 | 1.06 |
| prefix, en cache | 1.00 | 1.00 | 1.00 | 1.00 |
| prefix, hors cache | 0.99 | 1.00 | 0.98 | 1.00 |
| stencil, en cache | 1.00 | 0.92 | 1.01 | 0.95 |
| stencil, hors cache | 1.00 | 1.04 | 1.00 | 1.01 |
| dgemm, en cache | 1.02 | 0.97 | 1.03 | 0.96 |
| dgemm, hors cache | 1.07 | 0.95 | 1.05 | 0.93 |
| spmv, en cache | 0.90 | 1.34 | 1.01 | 1.17 |
| spmv, hors cache | 1.01 | 1.01 | 0.96 | 0.88 |
| nbody, en cache | 0.98 | 1.00 | 1.00 | 1.01 |
| nbody, hors cache | 0.97 | 0.99 | 0.99 | 1.00 |
| integrate, en cache | 1.45 | 1.45 | 0.94 | 1.44 |
| integrate, hors cache | 1.48 | 1.49 | 0.98 | 1.49 |
| transpose, en cache | 0.83 | 1.56 | 0.83 | 2.00 |
| transpose, hors cache | 1.07 | 0.96 | 1.01 | 0.94 |
| **moyenne géométrique** | **1.50** | **1.35** | **0.99** | **1.21** |

- Contre le meilleur Fortran de chaque cas (IEEE, (3f) et (3g)) : **1.27** en moyenne géométrique. Cas les moins favorables à Sverd : transpose small (0.83), spmv small (0.90), stencil small (0.92).
- Contre le meilleur Fortran de chaque cas (tous, fast-math compris) : **0.96** en moyenne géométrique. Cas les moins favorables à Sverd : transpose small (0.83), spmv large (0.88), spmv small (0.90).

## Contrôle des résultats

Toutes les variantes rendent la même somme de contrôle (tolérance relative 1e-9).
