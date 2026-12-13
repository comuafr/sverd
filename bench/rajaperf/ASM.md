# Boucles internes des kernels, cible `-march=znver4`

Produit par `bench/rajaperf/asm.py` ; rien n'est exécuté. Pour chaque variante, ses boucles internes, de la plus large à la plus étroite : registres (`zmm` 512 bits, `ymm` 256, `xmm` 128, `scalaire`, `entier`) et nombre d'instructions du corps. Une boucle vectorielle vient souvent avec sa boucle de reste, plus étroite.

## Vue d'ensemble : la boucle la plus large de chaque variante

| Kernel | Base_Seq | RAJA_Seq | Sverd | flang | gfortran |
|---|---|---|---|---|---|
| apps/DEL_DOT_VEC_2D | xmm | xmm | zmm | zmm | xmm |
| apps/ENERGY | zmm | zmm | zmm | zmm | zmm |
| apps/FIR | scalaire | scalaire | zmm | scalaire | zmm |
| apps/LTIMES | scalaire | scalaire | scalaire | scalaire | scalaire |
| apps/LTIMES_NOVIEW | scalaire | scalaire | scalaire | scalaire | scalaire |
| apps/MATVEC_3D_STENCIL | scalaire | scalaire | zmm | zmm | scalaire |
| apps/NODAL_ACCUMULATION_3D | xmm | xmm | xmm | xmm | xmm |
| apps/PRESSURE | zmm | zmm | zmm | zmm | zmm |
| apps/VOL3D | zmm | zmm | zmm | zmm | zmm |
| apps/ZONAL_ACCUMULATION_3D | scalaire | scalaire | zmm | zmm | scalaire |
| basic/COPY8 | zmm | zmm | – | – | – |
| basic/DAXPY | zmm | zmm | zmm | zmm | zmm |
| basic/IF_QUAD | xmm | xmm | zmm | zmm | zmm |
| basic/INIT3 | zmm | zmm | zmm | zmm | zmm |
| basic/INIT_VIEW1D | zmm | zmm | zmm | zmm | zmm |
| basic/INIT_VIEW1D_OFFSET | zmm | zmm | zmm | zmm | zmm |
| basic/MULADDSUB | zmm | zmm | zmm | zmm | zmm |
| basic/NESTED_INIT | zmm | zmm | zmm | zmm | zmm |
| basic/PI_REDUCE | xmm | scalaire | zmm | scalaire | zmm |
| basic/REDUCE3_INT | zmm | zmm | zmm | zmm | zmm |
| basic/REDUCE_STRUCT | xmm | xmm | xmm | scalaire | zmm |
| basic/TRAP_INT | scalaire | scalaire | zmm | scalaire | zmm |
| lcals/DIFF_PREDICT | zmm | zmm | zmm | zmm | scalaire |
| lcals/EOS | zmm | zmm | zmm | zmm | zmm |
| lcals/FIRST_DIFF | zmm | zmm | zmm | zmm | zmm |
| lcals/FIRST_MIN | scalaire | scalaire | scalaire | scalaire | scalaire |
| lcals/FIRST_SUM | zmm | zmm | zmm | zmm | zmm |
| lcals/GEN_LIN_RECUR | zmm | zmm | zmm | zmm | zmm |
| lcals/HYDRO_1D | zmm | zmm | zmm | zmm | zmm |
| lcals/HYDRO_2D | zmm | zmm | zmm | zmm | zmm |
| lcals/INT_PREDICT | zmm | zmm | zmm | zmm | zmm |
| lcals/PLANCKIAN | scalaire | scalaire | zmm | zmm | zmm |
| lcals/TRIDIAG_ELIM | zmm | zmm | zmm | zmm | zmm |
| polybench/POLYBENCH_2MM | zmm | zmm | zmm | zmm | xmm |
| polybench/POLYBENCH_3MM | scalaire | scalaire | zmm | scalaire | scalaire |
| polybench/POLYBENCH_ADI | xmm | xmm | xmm | xmm | xmm |
| polybench/POLYBENCH_ATAX | scalaire | scalaire | zmm | scalaire | zmm |
| polybench/POLYBENCH_FDTD_2D | zmm | zmm | zmm | zmm | zmm |
| polybench/POLYBENCH_FLOYD_WARSHALL | zmm | zmm | zmm | zmm | zmm |
| polybench/POLYBENCH_GEMM | scalaire | scalaire | zmm | scalaire | xmm |
| polybench/POLYBENCH_GEMVER | zmm | zmm | zmm | zmm | zmm |
| polybench/POLYBENCH_GESUMMV | scalaire | scalaire | zmm | scalaire | zmm |
| polybench/POLYBENCH_HEAT_3D | zmm | zmm | zmm | zmm | zmm |
| polybench/POLYBENCH_JACOBI_1D | zmm | zmm | zmm | zmm | zmm |
| polybench/POLYBENCH_JACOBI_2D | zmm | zmm | zmm | zmm | zmm |
| polybench/POLYBENCH_MVT | scalaire | scalaire | zmm | scalaire | zmm |
| stream/ADD | zmm | zmm | zmm | zmm | zmm |
| stream/COPY | zmm | zmm | – | zmm | – |
| stream/DOT | xmm | scalaire | zmm | scalaire | zmm |
| stream/MUL | zmm | zmm | zmm | zmm | zmm |
| stream/TRIAD | zmm | zmm | zmm | zmm | zmm |

## Détail

### apps/DEL_DOT_VEC_2D

- **Base_Seq** : xmm 74 (4 mélanges)
- **RAJA_Seq** : xmm 73 (4 mélanges)
- **Sverd** : zmm 103 (17 gather/scatter) · xmm 73 (3 mélanges)
- **flang** : zmm 103 (17 gather/scatter) · xmm 73 (3 mélanges)
- **gfortran** : xmm 97 · scalaire 81

### apps/ENERGY

- **Base_Seq** : zmm 27 · zmm 169 (appel sqrt) · zmm 21 · zmm 31 · zmm 111 (appel sqrt, somme dans l'ordre, 10 additions scalaires) · zmm 162 (appel sqrt, somme dans l'ordre, 10 additions scalaires) · ymm 9 · ymm 12 · ymm 10 · xmm 8 · xmm 10 · xmm 59 · scalaire 9 · scalaire 51 · scalaire 12 · scalaire 39 · scalaire 7
- **RAJA_Seq** : zmm 27 · zmm 21 · zmm 31 · ymm 9 · ymm 12 · ymm 10 · xmm 78 (appel sqrt) · xmm 10 · xmm 60 · xmm 92 (appel sqrt) · xmm 121 (appel sqrt) · xmm 9 · xmm 40 (appel sqrt) · scalaire 9 · scalaire 51 · scalaire 8 · scalaire 12 · scalaire 39
- **Sverd** : zmm 27 · zmm 22 · zmm 39 · zmm 31 · zmm 36 · zmm 24 · ymm 9 · ymm 12 · ymm 10 · xmm 8 · xmm 10 · xmm 63 · xmm 23 · xmm 27 · scalaire 9 · scalaire 32 · scalaire 12 · scalaire 5
- **flang** : zmm 27 · zmm 9 · zmm 22 · zmm 39 · zmm 12 · zmm 31 · zmm 10 · zmm 41 · zmm 24 · xmm 13 · xmm 10 · xmm 88 · xmm 25 · xmm 63 · xmm 75 · scalaire 9 · scalaire 38 · scalaire 12
- **gfortran** : zmm 10 · zmm 30 · zmm 13 · zmm 11 · zmm 44 · zmm 36 · xmm 49 · xmm 66 (2 mélanges) · xmm 76 (1 mélanges) · scalaire 5 · scalaire 32 · scalaire 13

### apps/FIR

- **Base_Seq** : scalaire 19 · scalaire 5
- **RAJA_Seq** : scalaire 19 · scalaire 5
- **Sverd** : zmm 11 · ymm 5 · scalaire 5
- **flang** : scalaire 19 · scalaire 5
- **gfortran** : zmm 21 (somme dans l'ordre, 8 additions scalaires, 5 mélanges) · ymm 51 (somme dans l'ordre, 4 additions scalaires, 2 mélanges)

### apps/LTIMES

- **Base_Seq** : scalaire 34 · scalaire 7 · scalaire 34 · scalaire 7
- **RAJA_Seq** : scalaire 34 · scalaire 7 · scalaire 34 · scalaire 7
- **Sverd** : scalaire 19 · scalaire 26 · scalaire 6
- **flang** : scalaire 23 · scalaire 20 · scalaire 6
- **gfortran** : scalaire 7

### apps/LTIMES_NOVIEW

- **Base_Seq** : scalaire 34 · scalaire 7 · scalaire 34 · scalaire 7
- **RAJA_Seq** : scalaire 34 · scalaire 7 · scalaire 34 · scalaire 7
- **Sverd** : scalaire 19 · scalaire 26 · scalaire 6
- **flang** : scalaire 23 · scalaire 20 · scalaire 6
- **gfortran** : scalaire 7

### apps/MATVEC_3D_STENCIL

- **Base_Seq** : scalaire 86
- **RAJA_Seq** : scalaire 97
- **Sverd** : zmm 222 (55 gather/scatter) · scalaire 100
- **flang** : zmm 222 (55 gather/scatter) · scalaire 100
- **gfortran** : scalaire 121

### apps/NODAL_ACCUMULATION_3D

- **Base_Seq** : xmm 14
- **RAJA_Seq** : xmm 47 · xmm 14
- **Sverd** : xmm 55 · xmm 16
- **flang** : xmm 55 · xmm 16
- **gfortran** : xmm 17

### apps/PRESSURE

- **Base_Seq** : zmm 15 · zmm 27 · ymm 6 · ymm 15 · xmm 18 · xmm 18 · xmm 76 · xmm 76 · scalaire 6 · scalaire 27
- **RAJA_Seq** : zmm 15 · zmm 27 · ymm 6 · ymm 15 · xmm 20 · xmm 20 · xmm 74 · xmm 74 · scalaire 6 · scalaire 27
- **Sverd** : zmm 15 · zmm 27 · ymm 6 · ymm 15 · xmm 11 · xmm 16 · xmm 16 · scalaire 6
- **flang** : zmm 15 · zmm 6 · zmm 27 · ymm 15 · xmm 19 · xmm 16 · xmm 16 · scalaire 6
- **gfortran** : zmm 7 · zmm 14 · ymm 71 (2 mélanges) · xmm 58 (2 mélanges)

### apps/VOL3D

- **Base_Seq** : zmm 76 · scalaire 76
- **RAJA_Seq** : zmm 76 · scalaire 76
- **Sverd** : zmm 76 · scalaire 76
- **flang** : zmm 76 · scalaire 75
- **gfortran** : zmm 90 · ymm 298 (somme dans l'ordre, 9 additions scalaires) · xmm 204

### apps/ZONAL_ACCUMULATION_3D

- **Base_Seq** : scalaire 14
- **RAJA_Seq** : scalaire 47 · scalaire 14
- **Sverd** : zmm 44 (9 gather/scatter) · scalaire 16
- **flang** : zmm 44 (9 gather/scatter) · scalaire 16
- **gfortran** : scalaire 20

### basic/COPY8

- **Base_Seq** : zmm 22 · scalaire 24 · scalaire 90
- **RAJA_Seq** : zmm 22 · scalaire 23
- **Sverd** : aucune boucle
- **flang** : aucune boucle
- **gfortran** : aucune boucle

### basic/DAXPY

- **Base_Seq** : zmm 15 · ymm 6 · scalaire 6 · scalaire 27
- **RAJA_Seq** : zmm 15 · ymm 6 · scalaire 6 · scalaire 27
- **Sverd** : zmm 15 · ymm 6 · scalaire 6
- **flang** : zmm 15 · zmm 6 · scalaire 6
- **gfortran** : zmm 7 · ymm 36 · xmm 25

### basic/IF_QUAD

- **Base_Seq** : xmm 14
- **RAJA_Seq** : xmm 49 (appel sqrt) · xmm 66 (appel sqrt)
- **Sverd** : zmm 20 · xmm 12 · xmm 13
- **flang** : zmm 20 · xmm 20 · xmm 13
- **gfortran** : zmm 19 · xmm 15

### basic/INIT3

- **Base_Seq** : zmm 13 · ymm 8 · xmm 9 · xmm 51
- **RAJA_Seq** : zmm 13 · ymm 8 · xmm 9 · xmm 51
- **Sverd** : zmm 13 · ymm 8 · xmm 9
- **flang** : zmm 13 · ymm 8 · xmm 9
- **gfortran** : zmm 9 · ymm 44 · xmm 31

### basic/INIT_VIEW1D

- **Base_Seq** : zmm 20 · ymm 8 · scalaire 7
- **RAJA_Seq** : zmm 20 · ymm 8 · scalaire 7
- **Sverd** : zmm 20 · ymm 8 · scalaire 7
- **flang** : zmm 19 · zmm 7 · scalaire 6
- **gfortran** : zmm 9 · ymm 41

### basic/INIT_VIEW1D_OFFSET

- **Base_Seq** : zmm 19 · zmm 7 · scalaire 6
- **RAJA_Seq** : zmm 20 · ymm 8 · scalaire 7
- **Sverd** : zmm 20 · ymm 8 · scalaire 7
- **flang** : zmm 19 · zmm 7 · scalaire 6
- **gfortran** : zmm 9 · ymm 41

### basic/MULADDSUB

- **Base_Seq** : zmm 12 · scalaire 12 · scalaire 39
- **RAJA_Seq** : zmm 12 · scalaire 12 · scalaire 39
- **Sverd** : zmm 19 · ymm 11 · scalaire 11
- **flang** : zmm 19 · ymm 11 · scalaire 11
- **gfortran** : zmm 12 · ymm 50 · xmm 35

### basic/NESTED_INIT

- **Base_Seq** : zmm 27 · ymm 9 · scalaire 8
- **RAJA_Seq** : zmm 18 · zmm 27 · ymm 9 · scalaire 8
- **Sverd** : zmm 17 · zmm 27 · ymm 9 · scalaire 8
- **flang** : zmm 17 · zmm 27 · ymm 9 · scalaire 8
- **gfortran** : zmm 11

### basic/PI_REDUCE

- **Base_Seq** : xmm 13 · scalaire 9 · scalaire 5 · scalaire 5 · scalaire 14 · scalaire 5
- **RAJA_Seq** : scalaire 58 · scalaire 9 · scalaire 58 · scalaire 9
- **Sverd** : zmm 30 · ymm 9 · scalaire 9
- **flang** : scalaire 58 · scalaire 9
- **gfortran** : zmm 24 (somme dans l'ordre, 8 additions scalaires, 5 mélanges) · ymm 65 (somme dans l'ordre, 8 additions scalaires, 3 mélanges) · xmm 44 (1 mélanges)

### basic/REDUCE3_INT

- **Base_Seq** : zmm 19 · zmm 19 · ymm 7 · ymm 7
- **RAJA_Seq** : zmm 19 · zmm 19 · ymm 7 · ymm 7
- **Sverd** : zmm 19 · ymm 7
- **flang** : zmm 19 · ymm 7
- **gfortran** : zmm 9 · ymm 96 (3 mélanges) · ymm 66 · ymm 22

### basic/REDUCE_STRUCT

- **Base_Seq** : xmm 11 (1 mélanges) · xmm 15 (1 mélanges) · scalaire 5 · scalaire 5 · scalaire 5 · scalaire 5
- **RAJA_Seq** : xmm 67 (8 mélanges) · xmm 11 (1 mélanges) · scalaire 59 · scalaire 17
- **Sverd** : xmm 23 · scalaire 67
- **flang** : scalaire 36 · scalaire 11
- **gfortran** : zmm 40 (somme dans l'ordre, 16 additions scalaires, 10 mélanges) · ymm 91 (somme dans l'ordre, 14 additions scalaires, 12 mélanges)

### basic/TRAP_INT

- **Base_Seq** : scalaire 66 · scalaire 10 · scalaire 6 · scalaire 66 · scalaire 10 · scalaire 6
- **RAJA_Seq** : scalaire 66 · scalaire 10 · scalaire 66 · scalaire 10
- **Sverd** : zmm 34 · ymm 10 · scalaire 10
- **flang** : scalaire 66 · scalaire 10
- **gfortran** : zmm 25 (somme dans l'ordre, 8 additions scalaires, 5 mélanges) · ymm 78 (somme dans l'ordre, 7 additions scalaires, 3 mélanges) · xmm 52 (1 mélanges)

### lcals/DIFF_PREDICT

- **Base_Seq** : zmm 32 · scalaire 54
- **RAJA_Seq** : zmm 32 · scalaire 52
- **Sverd** : zmm 32 · scalaire 32
- **flang** : zmm 32 · scalaire 52
- **gfortran** : scalaire 23

### lcals/EOS

- **Base_Seq** : zmm 15 · scalaire 15 · scalaire 51
- **RAJA_Seq** : zmm 15 · scalaire 15 · scalaire 51
- **Sverd** : zmm 15 · scalaire 15
- **flang** : zmm 18 · scalaire 16
- **gfortran** : zmm 17 · ymm 68 · xmm 46

### lcals/FIRST_DIFF

- **Base_Seq** : zmm 15 · ymm 6 · scalaire 6 · scalaire 27
- **RAJA_Seq** : zmm 15 · ymm 6 · scalaire 6 · scalaire 27
- **Sverd** : zmm 15 · ymm 6 · scalaire 6
- **flang** : zmm 19 · xmm 7
- **gfortran** : zmm 7 · ymm 35 · xmm 25

### lcals/FIRST_MIN

- **Base_Seq** : scalaire 7 · scalaire 7
- **RAJA_Seq** : scalaire 42 · scalaire 7 · scalaire 42 · scalaire 7
- **Sverd** : scalaire 42 · scalaire 7
- **flang** : scalaire 42 · scalaire 7
- **gfortran** : scalaire 7

### lcals/FIRST_SUM

- **Base_Seq** : zmm 15 · zmm 6 · scalaire 6 · scalaire 27
- **RAJA_Seq** : zmm 15 · ymm 6 · scalaire 6 · scalaire 27
- **Sverd** : zmm 15 · ymm 6 · scalaire 6
- **flang** : zmm 15 · zmm 6 · scalaire 6
- **gfortran** : zmm 7 · ymm 35 · xmm 25

### lcals/GEN_LIN_RECUR

- **Base_Seq** : zmm 15 · zmm 9 · ymm 9 · scalaire 9 · scalaire 51 · scalaire 9 · scalaire 51
- **RAJA_Seq** : zmm 15 · zmm 9 · ymm 9 · scalaire 9 · scalaire 51 · scalaire 9 · scalaire 51
- **Sverd** : zmm 15 · zmm 15 · ymm 9 · ymm 9 · scalaire 9 · scalaire 9
- **flang** : zmm 15 · zmm 15 · ymm 9 · ymm 9 · scalaire 9 · scalaire 9
- **gfortran** : zmm 10 · zmm 13 (5 mélanges) · ymm 70 (5 mélanges) · xmm 57

### lcals/HYDRO_1D

- **Base_Seq** : zmm 19 · ymm 7 · scalaire 7 · scalaire 35
- **RAJA_Seq** : zmm 11 · ymm 7 · scalaire 7 · scalaire 35
- **Sverd** : zmm 19 · ymm 7 · scalaire 7
- **flang** : zmm 27 · xmm 9
- **gfortran** : zmm 8 · ymm 44 · xmm 30

### lcals/HYDRO_2D

- **Base_Seq** : zmm 25 · zmm 25 · zmm 9 · scalaire 47 · scalaire 47 · scalaire 9 · scalaire 51
- **RAJA_Seq** : zmm 25 · zmm 25 · zmm 15 · ymm 9 · scalaire 47 · scalaire 47 · scalaire 9 · scalaire 51
- **Sverd** : zmm 24 · zmm 29 · zmm 15 · ymm 9 · xmm 20 · scalaire 29 · scalaire 9
- **flang** : zmm 24 · zmm 29 · zmm 15 · ymm 9 · xmm 20 · scalaire 29 · scalaire 9
- **gfortran** : zmm 28 · zmm 35 · zmm 10 · ymm 119 · xmm 99

### lcals/INT_PREDICT

- **Base_Seq** : zmm 15 · scalaire 15 · scalaire 51
- **RAJA_Seq** : zmm 15 · scalaire 15 · scalaire 51
- **Sverd** : zmm 15 · scalaire 15
- **flang** : zmm 15 · scalaire 27
- **gfortran** : zmm 16 · scalaire 15

### lcals/PLANCKIAN

- **Base_Seq** : scalaire 17 (appel exp)
- **RAJA_Seq** : scalaire 15 (appel exp)
- **Sverd** : zmm 57 (appel exp, 14 mélanges) · scalaire 14 (appel exp)
- **flang** : zmm 60 (appel exp, 14 mélanges) · scalaire 15 (appel exp)
- **gfortran** : zmm 17 (appel _ZGVeN8v_exp)

### lcals/TRIDIAG_ELIM

- **Base_Seq** : zmm 19 · zmm 7 · scalaire 7 · scalaire 35
- **RAJA_Seq** : zmm 19 · ymm 7 · scalaire 7 · scalaire 35
- **Sverd** : zmm 19 · ymm 7 · scalaire 7
- **flang** : zmm 19 · zmm 7 · scalaire 7
- **gfortran** : zmm 8 · ymm 52 · xmm 41

### polybench/POLYBENCH_2MM

- **Base_Seq** : zmm 7 · zmm 7 · zmm 7 · ymm 4 · ymm 4 · ymm 4 · xmm 5 · scalaire 21 · scalaire 26 · scalaire 6 · scalaire 20 · scalaire 26 · scalaire 6 · scalaire 4 · scalaire 4
- **RAJA_Seq** : zmm 7 · ymm 4 · xmm 6 · scalaire 23 · scalaire 26 · scalaire 6 · scalaire 31 · scalaire 26 · scalaire 6
- **Sverd** : zmm 11 · zmm 11 · zmm 7 · zmm 7 · zmm 7 · ymm 5 · ymm 5 · ymm 4 · ymm 4 · ymm 4 · scalaire 24 · scalaire 6 · scalaire 26 · scalaire 23 · scalaire 6 · scalaire 26 · scalaire 4 · scalaire 4 · scalaire 4
- **flang** : zmm 7 · zmm 7 · zmm 7 · ymm 4 · ymm 4 · ymm 4 · scalaire 24 · scalaire 20 · scalaire 6 · scalaire 25 · scalaire 20 · scalaire 6 · scalaire 4 · scalaire 4 · scalaire 4
- **gfortran** : xmm 13 (1 mélanges) · scalaire 7 · scalaire 8

### polybench/POLYBENCH_3MM

- **Base_Seq** : scalaire 22 · scalaire 26 · scalaire 6 · scalaire 21 · scalaire 26 · scalaire 6 · scalaire 20 · scalaire 26 · scalaire 6
- **RAJA_Seq** : scalaire 23 · scalaire 26 · scalaire 6 · scalaire 21 · scalaire 26 · scalaire 6 · scalaire 21 · scalaire 26 · scalaire 6
- **Sverd** : zmm 11 · zmm 11 · zmm 11 · ymm 5 · ymm 5 · ymm 5 · scalaire 24 · scalaire 6 · scalaire 26 · scalaire 23 · scalaire 6 · scalaire 26 · scalaire 23 · scalaire 6 · scalaire 26
- **flang** : scalaire 24 · scalaire 20 · scalaire 6 · scalaire 24 · scalaire 20 · scalaire 6 · scalaire 23 · scalaire 20 · scalaire 6
- **gfortran** : scalaire 7 · scalaire 7 · scalaire 7

### polybench/POLYBENCH_ADI

- **Base_Seq** : xmm 14 · xmm 13 · scalaire 46 · scalaire 14 · scalaire 42 · scalaire 8 · scalaire 36 · scalaire 43 · scalaire 13 · scalaire 39 · scalaire 6 · scalaire 27
- **RAJA_Seq** : xmm 13 · scalaire 46 · scalaire 14 · scalaire 36 · scalaire 9 · scalaire 39 · scalaire 43 · scalaire 13 · scalaire 27 · scalaire 7
- **Sverd** : xmm 50 (8 mélanges) · xmm 15 (2 mélanges) · xmm 50 (8 mélanges) · xmm 47 (8 mélanges) · xmm 14 (2 mélanges) · xmm 47 (8 mélanges) · scalaire 36 · scalaire 9 · scalaire 27 · scalaire 7
- **flang** : xmm 14 · xmm 13 · scalaire 40 · scalaire 8 · scalaire 29 · scalaire 39 · scalaire 6 · scalaire 27
- **gfortran** : xmm 26 · xmm 24 · scalaire 7 · scalaire 5

### polybench/POLYBENCH_ATAX

- **Base_Seq** : scalaire 19 · scalaire 5 · scalaire 26 · scalaire 6
- **RAJA_Seq** : scalaire 19 · scalaire 5 · scalaire 26 · scalaire 6
- **Sverd** : zmm 11 · zmm 27 (4 gather/scatter) · zmm 9 (1 gather/scatter) · ymm 5 · scalaire 5 · scalaire 6
- **flang** : scalaire 19 · scalaire 5 · scalaire 20 · scalaire 6
- **gfortran** : zmm 21 (somme dans l'ordre, 8 additions scalaires, 5 mélanges) · scalaire 7

### polybench/POLYBENCH_FDTD_2D

- **Base_Seq** : zmm 7 · zmm 12 · zmm 11 · zmm 15 · ymm 4 · ymm 7 · ymm 7 · ymm 9 · scalaire 4 · scalaire 7 · scalaire 35 · scalaire 7 · scalaire 35 · scalaire 9 · scalaire 51
- **RAJA_Seq** : zmm 7 · zmm 12 · zmm 11 · zmm 15 · ymm 4 · ymm 7 · ymm 7 · ymm 9 · scalaire 4 · scalaire 7 · scalaire 35 · scalaire 7 · scalaire 35 · scalaire 9 · scalaire 51
- **Sverd** : zmm 7 · zmm 12 · zmm 19 · zmm 15 · ymm 4 · ymm 7 · ymm 7 · ymm 9 · scalaire 4 · scalaire 7 · scalaire 7 · scalaire 9
- **flang** : zmm 7 · zmm 19 · zmm 7 · zmm 15 · zmm 20 · ymm 4 · ymm 9 · ymm 7 · scalaire 7 · scalaire 9 · scalaire 4 · scalaire 7
- **gfortran** : zmm 6 · zmm 8 · zmm 8 · zmm 10 · scalaire 11

### polybench/POLYBENCH_FLOYD_WARSHALL

- **Base_Seq** : zmm 11 · ymm 7 · scalaire 8 · scalaire 43
- **RAJA_Seq** : zmm 11 · ymm 7 · scalaire 8 · scalaire 43
- **Sverd** : zmm 11 · ymm 7 · scalaire 7
- **flang** : zmm 19 · ymm 7 · scalaire 7
- **gfortran** : zmm 8

### polybench/POLYBENCH_GEMM

- **Base_Seq** : scalaire 26 · scalaire 6
- **RAJA_Seq** : scalaire 19 · scalaire 26 · scalaire 6
- **Sverd** : zmm 11 · ymm 5 · scalaire 23 · scalaire 6 · scalaire 26
- **flang** : scalaire 24 · scalaire 20 · scalaire 6
- **gfortran** : xmm 13 (1 mélanges) · scalaire 22

### polybench/POLYBENCH_GEMVER

- **Base_Seq** : zmm 19 · zmm 15 · ymm 7 · ymm 6 · scalaire 9 · scalaire 51 · scalaire 26 · scalaire 6 · scalaire 6 · scalaire 27 · scalaire 19 · scalaire 5
- **RAJA_Seq** : zmm 19 · zmm 15 · ymm 7 · ymm 6 · scalaire 9 · scalaire 51 · scalaire 26 · scalaire 6 · scalaire 6 · scalaire 27 · scalaire 19 · scalaire 5
- **Sverd** : zmm 19 · zmm 31 (4 gather/scatter) · zmm 10 (1 gather/scatter) · zmm 15 · zmm 11 · ymm 7 · ymm 6 · ymm 5 · scalaire 7 · scalaire 6 · scalaire 5 · scalaire 7
- **flang** : zmm 19 · zmm 15 · ymm 7 · ymm 6 · scalaire 7 · scalaire 20 · scalaire 6 · scalaire 6 · scalaire 19 · scalaire 5
- **gfortran** : zmm 8 · zmm 7 · zmm 21 (somme dans l'ordre, 8 additions scalaires, 5 mélanges) · xmm 13 (1 mélanges) · scalaire 31

### polybench/POLYBENCH_GESUMMV

- **Base_Seq** : scalaire 27 · scalaire 6
- **RAJA_Seq** : scalaire 27 · scalaire 6
- **Sverd** : zmm 15 · ymm 6 · scalaire 6
- **flang** : scalaire 27 · scalaire 6
- **gfortran** : zmm 37 (somme dans l'ordre, 16 additions scalaires, 10 mélanges) · ymm 71 (somme dans l'ordre, 8 additions scalaires, 4 mélanges)

### polybench/POLYBENCH_HEAT_3D

- **Base_Seq** : zmm 18 · zmm 18 · scalaire 18 · scalaire 63 · scalaire 18 · scalaire 63
- **RAJA_Seq** : zmm 18 · zmm 18 · scalaire 20 · scalaire 63 · scalaire 20 · scalaire 63
- **Sverd** : zmm 19 · zmm 19 · scalaire 19 · scalaire 19
- **flang** : zmm 19 · zmm 19 · scalaire 19 · scalaire 19
- **gfortran** : zmm 19 · zmm 19 · scalaire 26

### polybench/POLYBENCH_JACOBI_1D

- **Base_Seq** : zmm 23 · zmm 8 · zmm 23 · zmm 8 · scalaire 8 · scalaire 43 · scalaire 8 · scalaire 43
- **RAJA_Seq** : zmm 23 · zmm 23 · ymm 8 · ymm 8 · scalaire 8 · scalaire 43 · scalaire 8 · scalaire 43
- **Sverd** : zmm 23 · zmm 23 · ymm 8 · ymm 8 · scalaire 8 · scalaire 8
- **flang** : zmm 27 · zmm 27 · scalaire 8 · scalaire 8
- **gfortran** : zmm 11 · zmm 11 · ymm 45 · xmm 43

### polybench/POLYBENCH_JACOBI_2D

- **Base_Seq** : zmm 17 · zmm 17 · ymm 10 · ymm 10 · scalaire 10 · scalaire 31 · scalaire 10 · scalaire 31
- **RAJA_Seq** : zmm 17 · zmm 17 · ymm 10 · ymm 10 · scalaire 10 · scalaire 59 · scalaire 10 · scalaire 59
- **Sverd** : zmm 17 · zmm 17 · ymm 10 · ymm 10 · scalaire 10 · scalaire 10
- **flang** : zmm 17 · zmm 17 · ymm 10 · ymm 10 · scalaire 10 · scalaire 10
- **gfortran** : zmm 11 · zmm 11

### polybench/POLYBENCH_MVT

- **Base_Seq** : scalaire 19 · scalaire 5 · scalaire 18 · scalaire 4
- **RAJA_Seq** : scalaire 19 · scalaire 5 · scalaire 18 · scalaire 4
- **Sverd** : zmm 11 · zmm 26 (4 gather/scatter) · zmm 8 (1 gather/scatter) · ymm 5 · scalaire 5 · scalaire 4
- **flang** : scalaire 19 · scalaire 5 · scalaire 12 · scalaire 4
- **gfortran** : zmm 21 (somme dans l'ordre, 8 additions scalaires, 5 mélanges) · scalaire 6

### stream/ADD

- **Base_Seq** : zmm 15 · ymm 6 · scalaire 6 · scalaire 27
- **RAJA_Seq** : zmm 15 · ymm 6 · scalaire 6 · scalaire 27
- **Sverd** : zmm 15 · ymm 6 · scalaire 6
- **flang** : zmm 15 · zmm 6 · scalaire 6
- **gfortran** : zmm 7 · ymm 35 · xmm 25

### stream/COPY

- **Base_Seq** : zmm 11 · ymm 5 · scalaire 5 · scalaire 19
- **RAJA_Seq** : zmm 11 · ymm 5 · scalaire 5 · scalaire 19
- **Sverd** : aucune boucle
- **flang** : zmm 11 · zmm 5 · scalaire 5
- **gfortran** : aucune boucle

### stream/DOT

- **Base_Seq** : xmm 10 · scalaire 19 · scalaire 5 · scalaire 6 · scalaire 51 · scalaire 6 · scalaire 5 · scalaire 5 · scalaire 11 · scalaire 5
- **RAJA_Seq** : scalaire 27 · scalaire 6 · scalaire 27 · scalaire 6
- **Sverd** : zmm 11 · ymm 5 · scalaire 5
- **flang** : scalaire 19 · scalaire 5
- **gfortran** : zmm 21 (somme dans l'ordre, 8 additions scalaires, 5 mélanges) · ymm 47 (somme dans l'ordre, 7 additions scalaires, 2 mélanges)

### stream/MUL

- **Base_Seq** : zmm 11 · ymm 5 · scalaire 5 · scalaire 19
- **RAJA_Seq** : zmm 11 · ymm 5 · scalaire 5 · scalaire 19
- **Sverd** : zmm 11 · ymm 5 · scalaire 5
- **flang** : zmm 11 · zmm 5 · scalaire 5
- **gfortran** : zmm 6 · ymm 34

### stream/TRIAD

- **Base_Seq** : zmm 15 · ymm 6 · scalaire 6 · scalaire 27
- **RAJA_Seq** : zmm 15 · ymm 6 · scalaire 6 · scalaire 27
- **Sverd** : zmm 15 · ymm 6 · scalaire 6
- **flang** : zmm 15 · zmm 6 · scalaire 6
- **gfortran** : zmm 7 · ymm 36 · xmm 25
