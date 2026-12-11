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
| daxpy (n = 1000) | 0.127 | 0.131 | 0.127 | 0.168 | 0.125 | 0.175 | 0.131 | 0.128 | – | – |
| dot (n = 1000) | 1.350 | 0.118 | 1.364 | 0.935 | 0.118 | 0.395 | 0.116 | 0.116 | – | – |
| norm (n = 2000) | 1.364 | 0.109 | 1.363 | 0.941 | 0.108 | 0.398 | 0.108 | 0.108 | – | – |
| expsum (n = 2000) | 6.409 | 1.509 | 6.209 | 1.744 | 1.501 | 1.593 | 1.479 | 1.510 | – | – |
| prefix (n = 1000) | 0.816 | 0.813 | 0.812 | 0.809 | 0.816 | 0.808 | 0.811 | 0.813 | – | – |
| stencil (n = 40) | 0.508 | 0.419 | 0.463 | 0.419 | 0.461 | 0.433 | 0.458 | 0.462 | 0.577 | 0.549 |
| dgemm (n = 32) | 0.152 | 0.147 | 0.151 | 0.143 | 0.152 | 0.141 | 0.146 | 0.146 | 0.174 | 0.060 |
| spmv (n = 200) | 0.655 | 0.726 | 0.649 | 0.958 | 0.754 | 0.852 | 0.705 | 0.710 | – | – |
| nbody (n = 256) | 3.384 | 3.527 | 3.380 | 3.515 | 3.501 | 3.502 | 3.503 | 3.519 | – | – |
| integrate (n = 1000) | 3.021 | 0.914 | 1.361 | 1.378 | 0.914 | 1.355 | 0.965 | 0.919 | – | – |
| transpose (n = 40) | 0.352 | 0.286 | 0.238 | 0.448 | 0.242 | 0.569 | 0.289 | 0.298 | – | – |

## Accélération par rapport à (1), taille en cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 0.968 | 0.999 | 0.758 | 1.018 | 0.727 | 0.968 | 0.996 | – | – |
| dot | 1.000 | 11.42 | 0.990 | 1.444 | 11.43 | 3.419 | 11.66 | 11.60 | – | – |
| norm | 1.000 | 12.55 | 1.001 | 1.450 | 12.68 | 3.427 | 12.67 | 12.68 | – | – |
| expsum | 1.000 | 4.248 | 1.032 | 3.675 | 4.269 | 4.024 | 4.333 | 4.244 | – | – |
| prefix | 1.000 | 1.005 | 1.005 | 1.009 | 1.001 | 1.011 | 1.007 | 1.004 | – | – |
| stencil | 1.000 | 1.212 | 1.097 | 1.212 | 1.101 | 1.172 | 1.109 | 1.099 | 0.880 | 0.925 |
| dgemm | 1.000 | 1.033 | 1.006 | 1.064 | 1.003 | 1.078 | 1.044 | 1.041 | 0.875 | 2.513 |
| spmv | 1.000 | 0.902 | 1.009 | 0.684 | 0.869 | 0.769 | 0.929 | 0.923 | – | – |
| nbody | 1.000 | 0.959 | 1.001 | 0.963 | 0.966 | 0.966 | 0.966 | 0.962 | – | – |
| integrate | 1.000 | 3.305 | 2.219 | 2.192 | 3.305 | 2.230 | 3.131 | 3.286 | – | – |
| transpose | 1.000 | 1.229 | 1.476 | 0.785 | 1.455 | 0.618 | 1.218 | 1.180 | – | – |

## Temps, taille hors cache (ns par unité de travail)

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy (n = 8000000) | 1.788 | 1.872 | 1.805 | 1.863 | 1.852 | 1.844 | 1.817 | 1.858 | – | – |
| dot (n = 8000000) | 1.835 | 1.608 | 1.824 | 1.662 | 1.588 | 1.610 | 1.594 | 1.603 | – | – |
| norm (n = 16000000) | 1.563 | 0.930 | 1.553 | 1.228 | 0.939 | 0.962 | 0.946 | 0.952 | – | – |
| expsum (n = 16000000) | 6.475 | 1.708 | 6.187 | 1.920 | 1.640 | 1.767 | 1.643 | 1.642 | – | – |
| prefix (n = 8000000) | 1.896 | 1.797 | 1.804 | 1.851 | 1.896 | 1.898 | 1.786 | 1.806 | – | – |
| stencil (n = 2000) | 2.054 | 2.036 | 2.029 | 2.091 | 2.037 | 2.058 | 2.038 | 2.059 | 5.243 | 0.990 |
| dgemm (n = 1000) | 0.262 | 0.254 | 0.271 | 0.228 | 0.259 | 0.234 | 0.262 | 0.257 | 0.139 | 0.104 |
| spmv (n = 2000000) | 6.998 | 7.458 | 7.277 | 8.537 | 7.860 | 6.898 | 7.382 | 7.411 | – | – |
| nbody (n = 4096) | 3.371 | 3.527 | 3.360 | 3.507 | 3.517 | 3.544 | 3.530 | 3.520 | – | – |
| integrate (n = 10000000) | 2.994 | 0.890 | 1.362 | 1.365 | 0.890 | 1.361 | 0.892 | 0.895 | – | – |
| transpose (n = 4000) | 17.75 | 16.65 | 17.34 | 17.07 | 18.69 | 16.85 | 17.23 | 17.04 | – | – |

## Accélération par rapport à (1), taille hors cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 0.955 | 0.990 | 0.960 | 0.965 | 0.970 | 0.984 | 0.962 | – | – |
| dot | 1.000 | 1.141 | 1.006 | 1.104 | 1.155 | 1.140 | 1.151 | 1.144 | – | – |
| norm | 1.000 | 1.681 | 1.007 | 1.273 | 1.665 | 1.624 | 1.653 | 1.642 | – | – |
| expsum | 1.000 | 3.790 | 1.046 | 3.372 | 3.949 | 3.664 | 3.941 | 3.943 | – | – |
| prefix | 1.000 | 1.055 | 1.051 | 1.024 | 1.000 | 0.999 | 1.062 | 1.050 | – | – |
| stencil | 1.000 | 1.009 | 1.013 | 0.982 | 1.009 | 0.998 | 1.008 | 0.998 | 0.392 | 2.075 |
| dgemm | 1.000 | 1.033 | 0.965 | 1.148 | 1.010 | 1.117 | 1.000 | 1.019 | 1.890 | 2.519 |
| spmv | 1.000 | 0.938 | 0.962 | 0.820 | 0.890 | 1.014 | 0.948 | 0.944 | – | – |
| nbody | 1.000 | 0.956 | 1.003 | 0.961 | 0.959 | 0.951 | 0.955 | 0.958 | – | – |
| integrate | 1.000 | 3.366 | 2.198 | 2.194 | 3.363 | 2.199 | 3.358 | 3.343 | – | – |
| transpose | 1.000 | 1.066 | 1.024 | 1.040 | 0.950 | 1.054 | 1.030 | 1.042 | – | – |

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

- **A, parité** contre le meilleur de (2), (3f), (3g) : performance de (4) = **97 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : transpose small (0.83), dgemm large (0.87), stencil small (0.91).
- **A, parité** contre le meilleur de (2) et les quatre Fortran, fast-math compris : performance de (4) = **96 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : transpose small (0.83), dgemm large (0.87), stencil small (0.91).
- **B, valeur par défaut** : (4) dépasse (1) d'au moins 30 % sur **4 kernels** en cache (seuil : 3) : norm (×12.67), dot (×11.66), expsum (×4.33), integrate (×3.13).
- **C, plafond** dgemm en cache : (4) / (5h) = **2.41** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** dgemm hors cache : (4) / (5h) = **2.52** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil en cache : (4) / (5h) = **0.83** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil hors cache : (4) / (5h) = **2.06** (au-delà de 2, l'étude MLIR est avancée).
- **D, positionnement** : non mesuré (variantes 6 et 7 absentes).

## Code généré par `sverdc` contre l'IR oracle (plan §9, M4)

Performance de (S) rapportée à celle de (4) : 1 est la parité, moins de 1 est plus lent.

| kernel | en cache | hors cache |
|---|---:|---:|
| daxpy | 1.03 | 0.98 |
| dot | 0.99 | 0.99 |
| norm | 1.00 | 0.99 |
| expsum | 0.98 | 1.00 |
| prefix | 1.00 | 0.99 |
| stencil | 0.99 | 0.99 |
| dgemm | 1.00 | 1.02 |
| spmv | 0.99 | 1.00 |
| nbody | 1.00 | 1.00 |
| integrate | 1.05 | 1.00 |
| transpose | 0.97 | 1.01 |

- **M4, critère 1** : performance de (S) = **100 %** de (4) en moyenne géométrique (cible : 90 %).

## Sverd contre Fortran

Temps du Fortran rapporté à celui de (S) : plus de 1, Sverd est plus rapide. (3f) et (3g) suivent IEEE comme Sverd ; (3f+) et (3g+) sont en fast-math global.

| kernel | 3f | 3g | 3f+ | 3g+ |
|---|---:|---:|---:|---:|
| daxpy, en cache | 1.00 | 1.31 | 0.98 | 1.37 |
| daxpy, hors cache | 0.97 | 1.00 | 1.00 | 0.99 |
| dot, en cache | 11.71 | 8.03 | 1.01 | 3.39 |
| dot, hors cache | 1.14 | 1.04 | 0.99 | 1.00 |
| norm, en cache | 12.67 | 8.75 | 1.00 | 3.70 |
| norm, hors cache | 1.63 | 1.29 | 0.99 | 1.01 |
| expsum, en cache | 4.11 | 1.15 | 0.99 | 1.05 |
| expsum, hors cache | 3.77 | 1.17 | 1.00 | 1.08 |
| prefix, en cache | 1.00 | 1.00 | 1.00 | 0.99 |
| prefix, hors cache | 1.00 | 1.03 | 1.05 | 1.05 |
| stencil, en cache | 1.00 | 0.91 | 1.00 | 0.94 |
| stencil, hors cache | 0.99 | 1.02 | 0.99 | 1.00 |
| dgemm, en cache | 1.03 | 0.98 | 1.04 | 0.97 |
| dgemm, hors cache | 1.06 | 0.89 | 1.01 | 0.91 |
| spmv, en cache | 0.91 | 1.35 | 1.06 | 1.20 |
| spmv, hors cache | 0.98 | 1.15 | 1.06 | 0.93 |
| nbody, en cache | 0.96 | 1.00 | 1.00 | 1.00 |
| nbody, hors cache | 0.95 | 1.00 | 1.00 | 1.01 |
| integrate, en cache | 1.48 | 1.50 | 0.99 | 1.47 |
| integrate, hors cache | 1.52 | 1.52 | 0.99 | 1.52 |
| transpose, en cache | 0.80 | 1.50 | 0.81 | 1.91 |
| transpose, hors cache | 1.02 | 1.00 | 1.10 | 0.99 |
| **moyenne géométrique** | **1.49** | **1.35** | **1.00** | **1.22** |

- Contre le meilleur Fortran de chaque cas (IEEE, (3f) et (3g)) : **1.25** en moyenne géométrique. Cas les moins favorables à Sverd : transpose small (0.80), dgemm large (0.89), stencil small (0.91).
- Contre le meilleur Fortran de chaque cas (tous, fast-math compris) : **0.96** en moyenne géométrique. Cas les moins favorables à Sverd : transpose small (0.80), dgemm large (0.89), stencil small (0.91).

## Contrôle des résultats

Toutes les variantes rendent la même somme de contrôle (tolérance relative 1e-9).
