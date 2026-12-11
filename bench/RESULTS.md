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
- **S** : Sverd compilé par `sverdc -O3 -march=native`, sans ce qu'il ne sait pas encore faire (`parallel for`, `reduce`, `[[pure]]`, `-fveclib`)
- **5p** : plafond : source de (2) avec Polly
- **5h** : plafond : tuilage à la main

Les variantes 6 (Mojo) et 7 (Chapel) ne sont pas encore mesurées.

## Temps, taille en cache (ns par unité de travail)

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy (n = 1000) | 0.127 | 0.126 | 0.127 | 0.166 | 0.125 | 0.166 | 0.126 | 0.126 | – | – |
| dot (n = 1000) | 1.358 | 0.118 | 1.365 | 0.931 | 0.119 | 0.394 | 0.117 | 0.117 | – | – |
| norm (n = 2000) | 1.362 | 0.109 | 1.363 | 0.941 | 0.107 | 0.397 | 0.108 | 0.108 | – | – |
| expsum (n = 2000) | 6.394 | 1.515 | 5.989 | 1.744 | 1.505 | 1.641 | 1.477 | 7.009 | – | – |
| prefix (n = 1000) | 0.813 | 0.812 | 0.812 | 0.811 | 0.814 | 0.810 | 0.812 | 0.818 | – | – |
| stencil (n = 40) | 0.506 | 0.417 | 0.471 | 0.427 | 0.471 | 0.437 | 0.463 | 0.466 | 0.574 | 0.542 |
| dgemm (n = 32) | 0.149 | 0.149 | 0.152 | 0.142 | 0.151 | 0.146 | 0.147 | 0.147 | 0.175 | 0.060 |
| spmv (n = 200) | 0.651 | 0.730 | 0.646 | 0.954 | 0.743 | 0.839 | 0.724 | 0.709 | – | – |
| nbody (n = 256) | 3.398 | 3.517 | 3.467 | 3.502 | 3.498 | 3.529 | 3.501 | 3.499 | – | – |
| integrate (n = 1000) | 3.021 | 0.928 | 1.357 | 1.359 | 0.886 | 1.356 | 0.920 | 0.919 | – | – |
| transpose (n = 40) | 0.347 | 0.286 | 0.237 | 0.448 | 0.248 | 0.581 | 0.289 | 0.292 | – | – |

## Accélération par rapport à (1), taille en cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 1.003 | 1.002 | 0.763 | 1.018 | 0.766 | 1.009 | 1.010 | – | – |
| dot | 1.000 | 11.46 | 0.995 | 1.458 | 11.38 | 3.450 | 11.59 | 11.58 | – | – |
| norm | 1.000 | 12.50 | 0.999 | 1.447 | 12.70 | 3.436 | 12.65 | 12.64 | – | – |
| expsum | 1.000 | 4.222 | 1.068 | 3.666 | 4.248 | 3.897 | 4.329 | 0.912 | – | – |
| prefix | 1.000 | 1.001 | 1.001 | 1.002 | 0.999 | 1.003 | 1.001 | 0.994 | – | – |
| stencil | 1.000 | 1.213 | 1.073 | 1.185 | 1.075 | 1.157 | 1.092 | 1.085 | 0.881 | 0.934 |
| dgemm | 1.000 | 1.001 | 0.981 | 1.045 | 0.985 | 1.018 | 1.014 | 1.009 | 0.850 | 2.480 |
| spmv | 1.000 | 0.892 | 1.008 | 0.683 | 0.877 | 0.776 | 0.900 | 0.918 | – | – |
| nbody | 1.000 | 0.966 | 0.980 | 0.970 | 0.972 | 0.963 | 0.971 | 0.971 | – | – |
| integrate | 1.000 | 3.257 | 2.225 | 2.223 | 3.409 | 2.228 | 3.283 | 3.288 | – | – |
| transpose | 1.000 | 1.212 | 1.463 | 0.774 | 1.401 | 0.598 | 1.202 | 1.188 | – | – |

## Temps, taille hors cache (ns par unité de travail)

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy (n = 8000000) | 1.843 | 1.838 | 1.848 | 1.884 | 1.855 | 1.845 | 1.858 | 1.862 | – | – |
| dot (n = 8000000) | 1.885 | 1.603 | 1.807 | 1.692 | 1.562 | 1.622 | 1.582 | 1.578 | – | – |
| norm (n = 16000000) | 1.553 | 0.955 | 1.538 | 1.217 | 0.924 | 0.959 | 0.936 | 0.939 | – | – |
| expsum (n = 16000000) | 6.473 | 1.659 | 6.091 | 1.922 | 1.650 | 1.789 | 1.659 | 7.647 | – | – |
| prefix (n = 8000000) | 1.790 | 1.812 | 1.829 | 1.858 | 1.829 | 1.826 | 1.815 | 1.790 | – | – |
| stencil (n = 2000) | 2.091 | 2.062 | 2.044 | 2.095 | 2.046 | 2.108 | 2.106 | 2.059 | 5.165 | 0.956 |
| dgemm (n = 1000) | 0.281 | 0.278 | 0.286 | 0.246 | 0.278 | 0.254 | 0.281 | 0.269 | 0.138 | 0.112 |
| spmv (n = 2000000) | 6.647 | 6.917 | 6.849 | 6.704 | 6.612 | 6.114 | 6.691 | 6.441 | – | – |
| nbody (n = 4096) | 3.337 | 3.515 | 3.359 | 3.510 | 3.503 | 3.519 | 3.495 | 3.498 | – | – |
| integrate (n = 10000000) | 3.021 | 0.908 | 1.367 | 1.371 | 0.887 | 1.361 | 0.893 | 0.892 | – | – |
| transpose (n = 4000) | 18.42 | 17.62 | 18.84 | 17.98 | 19.38 | 17.74 | 18.39 | 18.32 | – | – |

## Accélération par rapport à (1), taille hors cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 1.003 | 0.997 | 0.979 | 0.994 | 0.999 | 0.992 | 0.990 | – | – |
| dot | 1.000 | 1.176 | 1.043 | 1.114 | 1.207 | 1.162 | 1.191 | 1.194 | – | – |
| norm | 1.000 | 1.626 | 1.010 | 1.276 | 1.681 | 1.620 | 1.659 | 1.654 | – | – |
| expsum | 1.000 | 3.901 | 1.063 | 3.369 | 3.922 | 3.619 | 3.901 | 0.846 | – | – |
| prefix | 1.000 | 0.988 | 0.979 | 0.963 | 0.979 | 0.980 | 0.986 | 1.000 | – | – |
| stencil | 1.000 | 1.014 | 1.023 | 0.998 | 1.022 | 0.992 | 0.993 | 1.016 | 0.405 | 2.188 |
| dgemm | 1.000 | 1.013 | 0.984 | 1.142 | 1.012 | 1.109 | 1.003 | 1.046 | 2.040 | 2.510 |
| spmv | 1.000 | 0.961 | 0.970 | 0.992 | 1.005 | 1.087 | 0.993 | 1.032 | – | – |
| nbody | 1.000 | 0.949 | 0.993 | 0.951 | 0.953 | 0.948 | 0.955 | 0.954 | – | – |
| integrate | 1.000 | 3.327 | 2.211 | 2.204 | 3.407 | 2.220 | 3.382 | 3.389 | – | – |
| transpose | 1.000 | 1.045 | 0.978 | 1.024 | 0.951 | 1.038 | 1.001 | 1.005 | – | – |

## Vectorisation et taille de code

Largeur du plus grand registre vectoriel utilisé (bits, 0 = scalaire) et taille de la section `.text` de l'objet (octets).

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 256 / 489 | 256 / 249 | 256 / 300 | 256 / 189 | 256 / 300 | 256 / 189 | 256 / 249 | 256 / 249 | – | – |
| dot | 0 / 212 | 256 / 322 | 0 / 180 | 256 / 226 | 256 / 311 | 256 / 214 | 256 / 273 | 256 / 273 | – | – |
| norm | 0 / 193 | 256 / 307 | 0 / 215 | 256 / 224 | 256 / 314 | 256 / 230 | 256 / 258 | 256 / 258 | – | – |
| expsum | 0 / 94 | 256 / 546 | 0 / 379 | 256 / 305 | 256 / 563 | 256 / 306 | 256 / 505 | 256 / 882 | – | – |
| prefix | 0 / 211 | 0 / 211 | 0 / 227 | 0 / 53 | 0 / 227 | 0 / 53 | 0 / 211 | 0 / 211 | – | – |
| stencil | 256 / 1874 | 256 / 1330 | 256 / 824 | 256 / 641 | 256 / 824 | 256 / 657 | 256 / 995 | 256 / 979 | 256 / 1967 | 256 / 931 |
| dgemm | 256 / 725 | 256 / 412 | 256 / 478 | 256 / 1031 | 256 / 478 | 256 / 1031 | 256 / 412 | 256 / 412 | 256 / 5909 | 256 / 2493 |
| spmv | 0 / 310 | 256 / 747 | 0 / 237 | 256 / 460 | 256 / 736 | 256 / 424 | 256 / 714 | 256 / 714 | – | – |
| nbody | 0 / 413 | 256 / 536 | 0 / 457 | 256 / 483 | 256 / 513 | 256 / 494 | 256 / 473 | 256 / 473 | – | – |
| integrate | 0 / 369 | 256 / 968 | 0 / 488 | 0 / 377 | 256 / 1151 | 0 / 369 | 256 / 948 | 256 / 948 | – | – |
| transpose | 0 / 971 | 0 / 582 | 0 / 262 | 0 / 100 | 0 / 262 | 0 / 100 | 0 / 582 | 0 / 582 | – | – |

## Critères de décision (plan §9, M-1)

- **A, parité** contre le meilleur de (2), (3f), (3g) : performance de (4) = **97 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : transpose small (0.82), dgemm large (0.88), spmv small (0.89).
- **A, parité** contre le meilleur de (2) et les quatre Fortran, fast-math compris : performance de (4) = **96 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : transpose small (0.82), dgemm large (0.88), spmv small (0.89).
- **B, valeur par défaut** : (4) dépasse (1) d'au moins 30 % sur **4 kernels** en cache (seuil : 3) : norm (×12.65), dot (×11.59), expsum (×4.33), integrate (×3.28).
- **C, plafond** dgemm en cache : (4) / (5h) = **2.45** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** dgemm hors cache : (4) / (5h) = **2.50** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil en cache : (4) / (5h) = **0.86** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil hors cache : (4) / (5h) = **2.20** (au-delà de 2, l'étude MLIR est avancée).
- **D, positionnement** : non mesuré (variantes 6 et 7 absentes).

## Code généré par `sverdc` contre l'IR oracle (plan §9, M4)

Performance de (S) rapportée à celle de (4) : 1 est la parité, moins de 1 est plus lent.

| kernel | en cache | hors cache |
|---|---:|---:|
| daxpy | 1.00 | 1.00 |
| dot | 1.00 | 1.00 |
| norm | 1.00 | 1.00 |
| expsum | 0.21 | 0.22 |
| prefix | 0.99 | 1.01 |
| stencil | 0.99 | 1.02 |
| dgemm | 1.00 | 1.04 |
| spmv | 1.02 | 1.04 |
| nbody | 1.00 | 1.00 |
| integrate | 1.00 | 1.00 |
| transpose | 0.99 | 1.00 |

- **M4, critère 1** : performance de (S) = **87 %** de (4) en moyenne géométrique (cible : 90 %).

## Contrôle des résultats

Toutes les variantes rendent la même somme de contrôle (tolérance relative 1e-9).
