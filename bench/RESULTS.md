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
| daxpy (n = 1000) | 0.127 | 0.128 | 0.128 | 0.167 | 0.128 | 0.166 | 0.127 | 0.127 | – | – |
| dot (n = 1000) | 1.350 | 0.118 | 1.365 | 0.935 | 0.117 | 0.396 | 0.118 | 1.374 | – | – |
| norm (n = 2000) | 1.360 | 0.109 | 1.369 | 0.942 | 0.107 | 0.399 | 0.107 | 1.366 | – | – |
| expsum (n = 2000) | 6.309 | 1.475 | 6.120 | 1.754 | 1.472 | 1.598 | 1.528 | 6.032 | – | – |
| prefix (n = 1000) | 0.811 | 0.812 | 0.813 | 0.809 | 0.815 | 0.811 | 0.813 | 0.814 | – | – |
| stencil (n = 40) | 0.516 | 0.421 | 0.467 | 0.439 | 0.468 | 0.444 | 0.463 | 0.468 | 0.571 | 0.539 |
| dgemm (n = 32) | 0.149 | 0.148 | 0.149 | 0.142 | 0.149 | 0.142 | 0.146 | 0.148 | 0.174 | 0.059 |
| spmv (n = 200) | 0.654 | 0.738 | 0.645 | 0.954 | 0.743 | 0.832 | 0.718 | 0.665 | – | – |
| nbody (n = 256) | 3.380 | 3.524 | 3.361 | 3.516 | 3.530 | 3.587 | 3.536 | 3.432 | – | – |
| integrate (n = 1000) | 3.028 | 0.908 | 1.356 | 1.362 | 0.889 | 1.359 | 0.926 | 1.360 | – | – |
| transpose (n = 40) | 0.342 | 0.288 | 0.238 | 0.453 | 0.241 | 0.577 | 0.288 | 0.289 | – | – |

## Accélération par rapport à (1), taille en cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 0.997 | 0.999 | 0.761 | 0.992 | 0.766 | 1.003 | 1.001 | – | – |
| dot | 1.000 | 11.40 | 0.989 | 1.444 | 11.55 | 3.406 | 11.40 | 0.983 | – | – |
| norm | 1.000 | 12.42 | 0.994 | 1.443 | 12.66 | 3.411 | 12.65 | 0.996 | – | – |
| expsum | 1.000 | 4.278 | 1.031 | 3.597 | 4.285 | 3.947 | 4.128 | 1.046 | – | – |
| prefix | 1.000 | 0.999 | 0.998 | 1.002 | 0.995 | 1.000 | 0.997 | 0.996 | – | – |
| stencil | 1.000 | 1.225 | 1.104 | 1.175 | 1.101 | 1.161 | 1.114 | 1.102 | 0.903 | 0.957 |
| dgemm | 1.000 | 1.007 | 0.998 | 1.049 | 0.994 | 1.049 | 1.014 | 1.006 | 0.854 | 2.511 |
| spmv | 1.000 | 0.885 | 1.013 | 0.685 | 0.880 | 0.785 | 0.910 | 0.983 | – | – |
| nbody | 1.000 | 0.959 | 1.006 | 0.961 | 0.958 | 0.943 | 0.956 | 0.985 | – | – |
| integrate | 1.000 | 3.335 | 2.234 | 2.224 | 3.407 | 2.229 | 3.269 | 2.226 | – | – |
| transpose | 1.000 | 1.189 | 1.436 | 0.755 | 1.417 | 0.593 | 1.188 | 1.186 | – | – |

## Temps, taille hors cache (ns par unité de travail)

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy (n = 8000000) | 1.845 | 1.828 | 1.844 | 1.883 | 1.924 | 1.911 | 1.894 | 1.857 | – | – |
| dot (n = 8000000) | 1.863 | 1.636 | 1.874 | 1.719 | 1.612 | 1.633 | 1.611 | 1.899 | – | – |
| norm (n = 16000000) | 1.553 | 0.942 | 1.622 | 1.292 | 0.946 | 0.954 | 0.955 | 1.573 | – | – |
| expsum (n = 16000000) | 6.332 | 1.651 | 6.081 | 1.932 | 1.646 | 1.790 | 1.724 | 6.150 | – | – |
| prefix (n = 8000000) | 1.828 | 1.869 | 1.806 | 1.818 | 1.788 | 1.805 | 1.782 | 1.879 | – | – |
| stencil (n = 2000) | 2.056 | 2.018 | 2.067 | 2.089 | 2.066 | 2.071 | 2.048 | 2.070 | 5.137 | 0.951 |
| dgemm (n = 1000) | 0.260 | 0.261 | 0.255 | 0.233 | 0.258 | 0.233 | 0.261 | 0.257 | 0.136 | 0.108 |
| spmv (n = 2000000) | 7.007 | 7.433 | 6.508 | 7.320 | 7.361 | 6.050 | 6.815 | 6.713 | – | – |
| nbody (n = 4096) | 3.443 | 3.552 | 3.441 | 3.529 | 3.509 | 3.523 | 3.522 | 3.411 | – | – |
| integrate (n = 10000000) | 3.025 | 0.899 | 1.384 | 1.369 | 0.908 | 1.366 | 0.900 | 1.393 | – | – |
| transpose (n = 4000) | 18.54 | 18.12 | 18.55 | 16.60 | 18.77 | 16.56 | 17.21 | 17.30 | – | – |

## Accélération par rapport à (1), taille hors cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 1.009 | 1.000 | 0.980 | 0.959 | 0.965 | 0.974 | 0.994 | – | – |
| dot | 1.000 | 1.139 | 0.994 | 1.084 | 1.155 | 1.141 | 1.156 | 0.981 | – | – |
| norm | 1.000 | 1.648 | 0.958 | 1.202 | 1.641 | 1.627 | 1.627 | 0.987 | – | – |
| expsum | 1.000 | 3.834 | 1.041 | 3.278 | 3.848 | 3.538 | 3.673 | 1.029 | – | – |
| prefix | 1.000 | 0.978 | 1.013 | 1.005 | 1.023 | 1.013 | 1.026 | 0.973 | – | – |
| stencil | 1.000 | 1.019 | 0.995 | 0.984 | 0.995 | 0.993 | 1.004 | 0.993 | 0.400 | 2.162 |
| dgemm | 1.000 | 0.998 | 1.021 | 1.116 | 1.008 | 1.119 | 0.997 | 1.015 | 1.915 | 2.414 |
| spmv | 1.000 | 0.943 | 1.077 | 0.957 | 0.952 | 1.158 | 1.028 | 1.044 | – | – |
| nbody | 1.000 | 0.969 | 1.001 | 0.976 | 0.981 | 0.978 | 0.978 | 1.009 | – | – |
| integrate | 1.000 | 3.365 | 2.186 | 2.210 | 3.330 | 2.215 | 3.360 | 2.171 | – | – |
| transpose | 1.000 | 1.023 | 0.999 | 1.117 | 0.988 | 1.119 | 1.077 | 1.071 | – | – |

## Vectorisation et taille de code

Largeur du plus grand registre vectoriel utilisé (bits, 0 = scalaire) et taille de la section `.text` de l'objet (octets).

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 256 / 489 | 256 / 249 | 256 / 300 | 256 / 189 | 256 / 300 | 256 / 189 | 256 / 249 | 256 / 249 | – | – |
| dot | 0 / 212 | 256 / 322 | 0 / 180 | 256 / 226 | 256 / 311 | 256 / 214 | 256 / 273 | 0 / 212 | – | – |
| norm | 0 / 193 | 256 / 307 | 0 / 215 | 256 / 224 | 256 / 314 | 256 / 230 | 256 / 258 | 0 / 183 | – | – |
| expsum | 0 / 94 | 256 / 546 | 0 / 379 | 256 / 305 | 256 / 563 | 256 / 306 | 256 / 505 | 0 / 379 | – | – |
| prefix | 0 / 211 | 0 / 211 | 0 / 227 | 0 / 53 | 0 / 227 | 0 / 53 | 0 / 211 | 0 / 211 | – | – |
| stencil | 256 / 1874 | 256 / 1330 | 256 / 824 | 256 / 641 | 256 / 824 | 256 / 657 | 256 / 995 | 256 / 979 | 256 / 1967 | 256 / 931 |
| dgemm | 256 / 725 | 256 / 412 | 256 / 478 | 256 / 1031 | 256 / 478 | 256 / 1031 | 256 / 412 | 256 / 412 | 256 / 5909 | 256 / 2493 |
| spmv | 0 / 310 | 256 / 747 | 0 / 237 | 256 / 460 | 256 / 736 | 256 / 424 | 256 / 714 | 0 / 312 | – | – |
| nbody | 0 / 413 | 256 / 536 | 0 / 457 | 256 / 483 | 256 / 513 | 256 / 494 | 256 / 473 | 0 / 413 | – | – |
| integrate | 0 / 369 | 256 / 968 | 0 / 488 | 0 / 377 | 256 / 1151 | 0 / 369 | 256 / 948 | 0 / 280 | – | – |
| transpose | 0 / 971 | 0 / 582 | 0 / 262 | 0 / 100 | 0 / 262 | 0 / 100 | 0 / 582 | 0 / 582 | – | – |

## Critères de décision (plan §9, M-1)

- **A, parité** contre le meilleur de (2), (3f), (3g) : performance de (4) = **96 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : transpose small (0.83), dgemm large (0.89), spmv small (0.90).
- **A, parité** contre le meilleur de (2) et les quatre Fortran, fast-math compris : performance de (4) = **96 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : transpose small (0.83), spmv large (0.89), dgemm large (0.89).
- **B, valeur par défaut** : (4) dépasse (1) d'au moins 30 % sur **4 kernels** en cache (seuil : 3) : norm (×12.65), dot (×11.40), expsum (×4.13), integrate (×3.27).
- **C, plafond** dgemm en cache : (4) / (5h) = **2.48** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** dgemm hors cache : (4) / (5h) = **2.42** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil en cache : (4) / (5h) = **0.86** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil hors cache : (4) / (5h) = **2.15** (au-delà de 2, l'étude MLIR est avancée).
- **D, positionnement** : non mesuré (variantes 6 et 7 absentes).

## Code généré par `sverdc` contre l'IR oracle (plan §9, M4)

Performance de (S) rapportée à celle de (4) : 1 est la parité, moins de 1 est plus lent.

| kernel | en cache | hors cache |
|---|---:|---:|
| daxpy | 1.00 | 1.02 |
| dot | 0.09 | 0.85 |
| norm | 0.08 | 0.61 |
| expsum | 0.25 | 0.28 |
| prefix | 1.00 | 0.95 |
| stencil | 0.99 | 0.99 |
| dgemm | 0.99 | 1.02 |
| spmv | 1.08 | 1.02 |
| nbody | 1.03 | 1.03 |
| integrate | 0.68 | 0.65 |
| transpose | 1.00 | 0.99 |

- **M4, critère 1** : performance de (S) = **66 %** de (4) en moyenne géométrique (cible : 90 %).

## Contrôle des résultats

Toutes les variantes rendent la même somme de contrôle (tolérance relative 1e-9).
