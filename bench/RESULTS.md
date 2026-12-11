# M-1 : résultats de l'expérience oracle

Produit par `bench/run.py` le 2026-12-11. Ne pas modifier à la main.

- Machine : AMD Ryzen 5 PRO 5675U with Radeon Graphics, x86_64, cœur 2, meilleur temps sur 2 passes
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
| daxpy (n = 1000) | 0.087 | 0.087 | 0.087 | 0.066 | 0.088 | 0.065 | 0.087 | 0.086 | – | – |
| dot (n = 1000) | 0.870 | 0.063 | 0.869 | 0.661 | 0.059 | 0.157 | 0.063 | 0.063 | – | – |
| norm (n = 2000) | 0.897 | 0.057 | 0.897 | 0.677 | 0.057 | 0.168 | 0.057 | 0.057 | – | – |
| expsum (n = 2000) | 4.957 | 0.910 | 4.310 | 1.216 | 0.926 | 0.891 | 0.929 | 0.919 | – | – |
| prefix (n = 1000) | 0.673 | 0.673 | 0.673 | 0.673 | 0.673 | 0.673 | 0.673 | 0.673 | – | – |
| stencil (n = 40) | 0.229 | 0.196 | 0.201 | 0.181 | 0.202 | 0.192 | 0.217 | 0.216 | 0.259 | 0.242 |
| dgemm (n = 32) | 0.103 | 0.102 | 0.102 | 0.078 | 0.102 | 0.078 | 0.102 | 0.102 | 0.121 | 0.038 |
| spmv (n = 200) | 0.334 | 0.380 | 0.332 | 0.414 | 0.380 | 0.385 | 0.353 | 0.353 | – | – |
| nbody (n = 256) | 3.244 | 0.822 | 3.237 | 0.815 | 0.810 | 0.811 | 0.819 | 0.818 | – | – |
| integrate (n = 1000) | 2.994 | 0.511 | 0.921 | 0.922 | 0.487 | 0.918 | 0.511 | 0.511 | – | – |
| transpose (n = 40) | 0.196 | 0.160 | 0.156 | 0.171 | 0.155 | 0.171 | 0.172 | 0.172 | – | – |

## Accélération par rapport à (1), taille en cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 1.002 | 0.999 | 1.329 | 0.993 | 1.332 | 1.001 | 1.011 | – | – |
| dot | 1.000 | 13.78 | 1.000 | 1.316 | 14.71 | 5.531 | 13.84 | 13.90 | – | – |
| norm | 1.000 | 15.63 | 1.000 | 1.326 | 15.69 | 5.340 | 15.63 | 15.70 | – | – |
| expsum | 1.000 | 5.449 | 1.150 | 4.075 | 5.356 | 5.564 | 5.334 | 5.394 | – | – |
| prefix | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 | – | – |
| stencil | 1.000 | 1.166 | 1.135 | 1.265 | 1.134 | 1.192 | 1.053 | 1.058 | 0.882 | 0.946 |
| dgemm | 1.000 | 1.005 | 1.002 | 1.314 | 1.002 | 1.320 | 1.005 | 1.005 | 0.844 | 2.679 |
| spmv | 1.000 | 0.880 | 1.008 | 0.807 | 0.879 | 0.868 | 0.948 | 0.948 | – | – |
| nbody | 1.000 | 3.947 | 1.002 | 3.982 | 4.006 | 4.002 | 3.963 | 3.963 | – | – |
| integrate | 1.000 | 5.859 | 3.252 | 3.248 | 6.143 | 3.263 | 5.860 | 5.859 | – | – |
| transpose | 1.000 | 1.227 | 1.255 | 1.148 | 1.266 | 1.148 | 1.143 | 1.139 | – | – |

## Temps, taille hors cache (ns par unité de travail)

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy (n = 8000000) | 1.159 | 1.178 | 1.166 | 1.182 | 1.176 | 1.170 | 1.164 | 1.169 | – | – |
| dot (n = 8000000) | 0.978 | 0.661 | 0.978 | 0.768 | 0.663 | 0.673 | 0.661 | 0.664 | – | – |
| norm (n = 16000000) | 0.942 | 0.353 | 0.943 | 0.731 | 0.354 | 0.388 | 0.353 | 0.353 | – | – |
| expsum (n = 16000000) | 4.969 | 0.954 | 4.318 | 1.235 | 0.953 | 0.936 | 0.962 | 0.961 | – | – |
| prefix (n = 8000000) | 1.229 | 1.230 | 1.230 | 1.247 | 1.233 | 1.243 | 1.228 | 1.233 | – | – |
| stencil (n = 2000) | 1.111 | 1.112 | 1.104 | 1.102 | 1.104 | 1.105 | 1.105 | 1.108 | 2.040 | 0.356 |
| dgemm (n = 1000) | 0.100 | 0.100 | 0.100 | 0.083 | 0.100 | 0.083 | 0.100 | 0.100 | 0.105 | 0.042 |
| spmv (n = 2000000) | 3.010 | 3.173 | 3.031 | 3.207 | 3.163 | 3.125 | 3.107 | 3.134 | – | – |
| nbody (n = 4096) | 3.244 | 0.815 | 3.237 | 0.815 | 0.807 | 0.810 | 0.814 | 0.814 | – | – |
| integrate (n = 10000000) | 3.005 | 0.506 | 0.925 | 0.925 | 0.482 | 0.925 | 0.506 | 0.507 | – | – |
| transpose (n = 4000) | 3.188 | 3.215 | 3.071 | 3.166 | 3.074 | 3.168 | 3.212 | 3.195 | – | – |

## Accélération par rapport à (1), taille hors cache

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 1.000 | 0.984 | 0.994 | 0.981 | 0.986 | 0.991 | 0.996 | 0.992 | – | – |
| dot | 1.000 | 1.478 | 1.000 | 1.273 | 1.475 | 1.454 | 1.479 | 1.473 | – | – |
| norm | 1.000 | 2.669 | 0.999 | 1.289 | 2.665 | 2.427 | 2.671 | 2.666 | – | – |
| expsum | 1.000 | 5.209 | 1.151 | 4.024 | 5.215 | 5.310 | 5.166 | 5.170 | – | – |
| prefix | 1.000 | 1.000 | 1.000 | 0.986 | 0.997 | 0.989 | 1.001 | 0.997 | – | – |
| stencil | 1.000 | 0.999 | 1.006 | 1.008 | 1.007 | 1.006 | 1.005 | 1.003 | 0.545 | 3.117 |
| dgemm | 1.000 | 1.002 | 1.001 | 1.204 | 1.003 | 1.208 | 1.002 | 1.004 | 0.951 | 2.377 |
| spmv | 1.000 | 0.949 | 0.993 | 0.939 | 0.952 | 0.963 | 0.969 | 0.960 | – | – |
| nbody | 1.000 | 3.981 | 1.002 | 3.983 | 4.020 | 4.003 | 3.985 | 3.985 | – | – |
| integrate | 1.000 | 5.936 | 3.249 | 3.249 | 6.229 | 3.250 | 5.934 | 5.929 | – | – |
| transpose | 1.000 | 0.992 | 1.038 | 1.007 | 1.037 | 1.006 | 0.993 | 0.998 | – | – |

## Vectorisation et taille de code

Largeur du plus grand registre vectoriel utilisé (bits, 0 = scalaire) et taille de la section `.text` de l'objet (octets).

| kernel | 1 | 2 | 3f | 3g | 3f+ | 3g+ | 4 | S | 5p | 5h |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| daxpy | 256 / 489 | 256 / 249 | 256 / 284 | 256 / 189 | 256 / 284 | 256 / 189 | 256 / 249 | 256 / 249 | – | – |
| dot | 0 / 212 | 256 / 322 | 0 / 228 | 256 / 240 | 256 / 311 | 256 / 230 | 256 / 273 | 256 / 273 | – | – |
| norm | 0 / 193 | 256 / 307 | 0 / 199 | 256 / 224 | 256 / 314 | 256 / 224 | 256 / 258 | 256 / 258 | – | – |
| expsum | 0 / 94 | 256 / 546 | 0 / 379 | 256 / 328 | 256 / 563 | 256 / 322 | 256 / 505 | 256 / 505 | – | – |
| prefix | 0 / 211 | 0 / 211 | 0 / 211 | 0 / 53 | 0 / 211 | 0 / 53 | 0 / 211 | 0 / 211 | – | – |
| stencil | 256 / 2104 | 256 / 1361 | 256 / 824 | 256 / 657 | 256 / 824 | 256 / 673 | 256 / 947 | 256 / 947 | 256 / 1967 | 256 / 931 |
| dgemm | 256 / 821 | 256 / 412 | 256 / 478 | 256 / 1003 | 256 / 478 | 256 / 1003 | 256 / 412 | 256 / 412 | 256 / 7198 | 256 / 3388 |
| spmv | 0 / 310 | 256 / 747 | 0 / 309 | 0 / 105 | 256 / 736 | 128 / 349 | 256 / 698 | 256 / 698 | – | – |
| nbody | 0 / 654 | 256 / 536 | 0 / 454 | 256 / 497 | 256 / 513 | 256 / 501 | 256 / 473 | 256 / 473 | – | – |
| integrate | 0 / 369 | 256 / 968 | 0 / 600 | 0 / 377 | 256 / 1184 | 0 / 409 | 256 / 948 | 256 / 947 | – | – |
| transpose | 0 / 953 | 0 / 582 | 0 / 767 | 0 / 232 | 0 / 767 | 0 / 232 | 0 / 582 | 0 / 582 | – | – |

## Critères de décision (plan §9, M-1)

- **A, parité** contre le meilleur de (2), (3f), (3g) : performance de (4) = **95 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : daxpy small (0.75), dgemm small (0.76), dgemm large (0.83).
- **A, parité** contre le meilleur de (2) et les quatre Fortran, fast-math compris : performance de (4) = **94 %** en moyenne géométrique (seuil 95 %). Cas les moins favorables : daxpy small (0.75), dgemm small (0.76), dgemm large (0.83).
- **B, valeur par défaut** : (4) dépasse (1) d'au moins 30 % sur **5 kernels** en cache (seuil : 3) : norm (×15.63), dot (×13.84), integrate (×5.86), expsum (×5.33), nbody (×3.96).
- **C, plafond** dgemm en cache : (4) / (5h) = **2.66** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** dgemm hors cache : (4) / (5h) = **2.37** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil en cache : (4) / (5h) = **0.90** (au-delà de 2, l'étude MLIR est avancée).
- **C, plafond** stencil hors cache : (4) / (5h) = **3.10** (au-delà de 2, l'étude MLIR est avancée).
- **D, positionnement** : non mesuré (variantes 6 et 7 absentes).

## Code généré par `sverdc` contre l'IR oracle (plan §9, M4)

Performance de (S) rapportée à celle de (4) : 1 est la parité, moins de 1 est plus lent.

| kernel | en cache | hors cache |
|---|---:|---:|
| daxpy | 1.01 | 1.00 |
| dot | 1.00 | 1.00 |
| norm | 1.00 | 1.00 |
| expsum | 1.01 | 1.00 |
| prefix | 1.00 | 1.00 |
| stencil | 1.00 | 1.00 |
| dgemm | 1.00 | 1.00 |
| spmv | 1.00 | 0.99 |
| nbody | 1.00 | 1.00 |
| integrate | 1.00 | 1.00 |
| transpose | 1.00 | 1.01 |

- **M4, critère 1** : performance de (S) = **100 %** de (4) en moyenne géométrique (cible : 90 %).

## Sverd contre Fortran

Temps du Fortran rapporté à celui de (S) : plus de 1, Sverd est plus rapide. (3f) et (3g) suivent IEEE comme Sverd ; (3f+) et (3g+) sont en fast-math global.

| kernel | 3f | 3g | 3f+ | 3g+ |
|---|---:|---:|---:|---:|
| daxpy, en cache | 1.01 | 0.76 | 1.02 | 0.76 |
| daxpy, hors cache | 1.00 | 1.01 | 1.01 | 1.00 |
| dot, en cache | 13.90 | 10.56 | 0.95 | 2.51 |
| dot, hors cache | 1.47 | 1.16 | 1.00 | 1.01 |
| norm, en cache | 15.69 | 11.84 | 1.00 | 2.94 |
| norm, hors cache | 2.67 | 2.07 | 1.00 | 1.10 |
| expsum, en cache | 4.69 | 1.32 | 1.01 | 0.97 |
| expsum, hors cache | 4.49 | 1.28 | 0.99 | 0.97 |
| prefix, en cache | 1.00 | 1.00 | 1.00 | 1.00 |
| prefix, hors cache | 1.00 | 1.01 | 1.00 | 1.01 |
| stencil, en cache | 0.93 | 0.84 | 0.93 | 0.89 |
| stencil, hors cache | 1.00 | 0.99 | 1.00 | 1.00 |
| dgemm, en cache | 1.00 | 0.77 | 1.00 | 0.76 |
| dgemm, hors cache | 1.00 | 0.83 | 1.00 | 0.83 |
| spmv, en cache | 0.94 | 1.17 | 1.08 | 1.09 |
| spmv, hors cache | 0.97 | 1.02 | 1.01 | 1.00 |
| nbody, en cache | 3.96 | 1.00 | 0.99 | 0.99 |
| nbody, hors cache | 3.98 | 1.00 | 0.99 | 1.00 |
| integrate, en cache | 1.80 | 1.80 | 0.95 | 1.80 |
| integrate, hors cache | 1.82 | 1.82 | 0.95 | 1.82 |
| transpose, en cache | 0.91 | 0.99 | 0.90 | 0.99 |
| transpose, hors cache | 0.96 | 0.99 | 0.96 | 0.99 |
| **moyenne géométrique** | **1.84** | **1.36** | **0.99** | **1.12** |

- Contre le meilleur Fortran de chaque cas (IEEE, (3f) et (3g)) : **1.33** en moyenne géométrique. Cas les moins favorables à Sverd : daxpy small (0.76), dgemm small (0.77), dgemm large (0.83).
- Contre le meilleur Fortran de chaque cas (tous, fast-math compris) : **0.94** en moyenne géométrique. Cas les moins favorables à Sverd : daxpy small (0.76), dgemm small (0.76), dgemm large (0.83).

## Contrôle des résultats

Toutes les variantes rendent la même somme de contrôle (tolérance relative 1e-9).
