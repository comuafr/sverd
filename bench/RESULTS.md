# M-1 : résultats de l'expérience oracle

Produit par `bench/run.py` le 2026-12-08. Ne pas modifier à la main.

- Machine : Intel Core Processor (Haswell, no TSX), x86_64, cœur 2, meilleur temps sur 3 passes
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
- **5p** : plafond : source de (2) avec Polly
- **5h** : plafond : tuilage à la main

Les variantes 6 (Mojo) et 7 (Chapel) ne sont pas encore mesurées.

## Temps, taille en cache (ns par unité de travail)

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy (n = 1000) | 0.126 | 0.127 | 0.126 | 0.167 | 0.126 | 0.166 | 0.127 | – | – |
| dot (n = 1000) | 1.349 | 0.119 | 1.357 | 0.932 | 0.116 | 0.394 | 0.116 | – | – |
| norm (n = 2000) | 1.359 | 0.109 | 1.362 | 0.939 | 0.108 | 0.397 | 0.107 | – | – |
| expsum (n = 2000) | 6.332 | 1.483 | 6.038 | 1.749 | 1.471 | 1.585 | 1.472 | – | – |
| prefix (n = 1000) | 0.812 | 0.809 | 0.811 | 0.808 | 0.813 | 0.809 | 0.811 | – | – |
| stencil (n = 40) | 0.505 | 0.412 | 0.460 | 0.428 | 0.463 | 0.435 | 0.459 | 0.571 | 0.533 |
| dgemm (n = 32) | 0.148 | 0.146 | 0.149 | 0.143 | 0.151 | 0.143 | 0.146 | 0.174 | 0.060 |
| spmv (n = 200) | 0.646 | 0.730 | 0.659 | 0.961 | 0.730 | 0.844 | 0.706 | – | – |
| nbody (n = 256) | 3.427 | 3.509 | 3.353 | 3.504 | 3.493 | 3.525 | 3.495 | – | – |
| integrate (n = 1000) | 3.001 | 0.913 | 1.358 | 1.358 | 0.909 | 1.349 | 0.921 | – | – |
| transpose (n = 40) | 0.343 | 0.287 | 0.240 | 0.458 | 0.239 | 0.566 | 0.290 | – | – |

## Accélération par rapport à (1), taille en cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 0.992 | 0.994 | 0.753 | 0.999 | 0.755 | 0.992 | – | – |
| dot | 1.000 | 11.34 | 0.994 | 1.448 | 11.59 | 3.423 | 11.59 | – | – |
| norm | 1.000 | 12.49 | 0.998 | 1.447 | 12.63 | 3.421 | 12.64 | – | – |
| expsum | 1.000 | 4.270 | 1.049 | 3.621 | 4.304 | 3.996 | 4.302 | – | – |
| prefix | 1.000 | 1.004 | 1.002 | 1.006 | 0.999 | 1.004 | 1.002 | – | – |
| stencil | 1.000 | 1.227 | 1.099 | 1.182 | 1.091 | 1.161 | 1.101 | 0.885 | 0.948 |
| dgemm | 1.000 | 1.020 | 0.999 | 1.034 | 0.983 | 1.041 | 1.014 | 0.852 | 2.483 |
| spmv | 1.000 | 0.885 | 0.980 | 0.672 | 0.885 | 0.765 | 0.914 | – | – |
| nbody | 1.000 | 0.977 | 1.022 | 0.978 | 0.981 | 0.972 | 0.981 | – | – |
| integrate | 1.000 | 3.286 | 2.210 | 2.210 | 3.303 | 2.224 | 3.258 | – | – |
| transpose | 1.000 | 1.196 | 1.427 | 0.749 | 1.437 | 0.606 | 1.182 | – | – |

## Temps, taille hors cache (ns par unité de travail)

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy (n = 8000000) | 1.838 | 1.862 | 1.849 | 1.897 | 1.867 | 1.864 | 1.837 | – | – |
| dot (n = 8000000) | 1.919 | 1.652 | 1.888 | 1.742 | 1.670 | 1.703 | 1.672 | – | – |
| norm (n = 16000000) | 1.617 | 1.012 | 1.612 | 1.303 | 1.008 | 1.037 | 1.010 | – | – |
| expsum (n = 16000000) | 6.437 | 1.734 | 6.094 | 1.946 | 1.702 | 1.849 | 1.728 | – | – |
| prefix (n = 8000000) | 1.858 | 1.847 | 1.862 | 1.841 | 1.843 | 1.872 | 1.853 | – | – |
| stencil (n = 2000) | 2.105 | 2.104 | 2.104 | 2.161 | 2.128 | 2.111 | 2.072 | 5.328 | 0.971 |
| dgemm (n = 1000) | 0.268 | 0.273 | 0.270 | 0.233 | 0.264 | 0.241 | 0.273 | 0.137 | 0.102 |
| spmv (n = 2000000) | 7.514 | 7.768 | 7.797 | 7.947 | 7.799 | 6.989 | 7.438 | – | – |
| nbody (n = 4096) | 3.385 | 3.513 | 3.361 | 3.516 | 3.505 | 3.531 | 3.510 | – | – |
| integrate (n = 10000000) | 2.994 | 0.896 | 1.362 | 1.369 | 0.884 | 1.362 | 0.892 | – | – |
| transpose (n = 4000) | 18.70 | 19.24 | 19.48 | 17.67 | 19.28 | 18.13 | 19.02 | – | – |

## Accélération par rapport à (1), taille hors cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 0.987 | 0.994 | 0.969 | 0.984 | 0.986 | 1.000 | – | – |
| dot | 1.000 | 1.162 | 1.016 | 1.101 | 1.149 | 1.127 | 1.147 | – | – |
| norm | 1.000 | 1.598 | 1.003 | 1.241 | 1.604 | 1.559 | 1.602 | – | – |
| expsum | 1.000 | 3.713 | 1.056 | 3.308 | 3.783 | 3.481 | 3.724 | – | – |
| prefix | 1.000 | 1.006 | 0.998 | 1.009 | 1.008 | 0.993 | 1.003 | – | – |
| stencil | 1.000 | 1.001 | 1.001 | 0.974 | 0.989 | 0.997 | 1.016 | 0.395 | 2.169 |
| dgemm | 1.000 | 0.984 | 0.992 | 1.153 | 1.016 | 1.111 | 0.983 | 1.963 | 2.630 |
| spmv | 1.000 | 0.967 | 0.964 | 0.945 | 0.963 | 1.075 | 1.010 | – | – |
| nbody | 1.000 | 0.964 | 1.007 | 0.963 | 0.966 | 0.959 | 0.964 | – | – |
| integrate | 1.000 | 3.342 | 2.198 | 2.188 | 3.387 | 2.198 | 3.355 | – | – |
| transpose | 1.000 | 0.972 | 0.960 | 1.058 | 0.970 | 1.031 | 0.983 | – | – |

## Vectorisation et taille de code

Largeur du plus grand registre vectoriel utilisé (bits, 0 = scalaire) et taille de la section `.text` de l'objet (octets).

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 256 / 489 | 256 / 249 | 256 / 300 | 256 / 189 | 256 / 300 | 256 / 189 | 256 / 249 | – | – |
| dot | 0 / 212 | 256 / 322 | 0 / 180 | 256 / 226 | 256 / 311 | 256 / 214 | 256 / 273 | – | – |
| norm | 0 / 193 | 256 / 307 | 0 / 215 | 256 / 224 | 256 / 314 | 256 / 230 | 256 / 258 | – | – |
| expsum | 0 / 94 | 256 / 546 | 0 / 379 | 256 / 305 | 256 / 563 | 256 / 306 | 256 / 505 | – | – |
| prefix | 0 / 211 | 0 / 211 | 0 / 227 | 0 / 53 | 0 / 227 | 0 / 53 | 0 / 211 | – | – |
| stencil | 256 / 1874 | 256 / 1330 | 256 / 824 | 256 / 641 | 256 / 824 | 256 / 657 | 256 / 995 | 256 / 1967 | 256 / 931 |
| dgemm | 256 / 725 | 256 / 412 | 256 / 478 | 256 / 1031 | 256 / 478 | 256 / 1031 | 256 / 412 | 256 / 5909 | 256 / 2493 |
| spmv | 0 / 310 | 256 / 747 | 0 / 237 | 256 / 460 | 256 / 736 | 256 / 424 | 256 / 714 | – | – |
| nbody | 0 / 413 | 256 / 536 | 0 / 457 | 256 / 483 | 256 / 513 | 256 / 494 | 256 / 473 | – | – |
| integrate | 0 / 369 | 256 / 968 | 0 / 488 | 0 / 377 | 256 / 1151 | 0 / 369 | 256 / 948 | – | – |
| transpose | 0 / 971 | 0 / 582 | 0 / 262 | 0 / 100 | 0 / 262 | 0 / 100 | 0 / 582 | – | – |

## Critères de décision (plan §9, M-1)

- **A, parité** contre le meilleur de (2), (3f), (3g) : performance de (4) = **97 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : transpose small (0.83), dgemm large (0.85), stencil small (0.90).
- **A, parité** contre le meilleur de (2) et les quatre Fortran, fast-math compris : performance de (4) = **96 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : transpose small (0.82), dgemm large (0.85), stencil small (0.90).
- **B, valeur par défaut** : (4) dépasse (1) d'au moins 30 % sur **4 kernels** en cache (seuil : 3) : norm (×12.64), dot (×11.59), expsum (×4.30), integrate (×3.26).
- **C, plafond** dgemm en cache : (4) / (5h) = **2.45** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** dgemm hors cache : (4) / (5h) = **2.68** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil en cache : (4) / (5h) = **0.86** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil hors cache : (4) / (5h) = **2.13** (au-delà de 2, l'étude MLIR est avancée).
- **D, positionnement** : non mesuré (variantes 6 et 7 absentes).

## Contrôle des résultats

Toutes les variantes rendent la même somme de contrôle (tolérance relative 1e-9).
