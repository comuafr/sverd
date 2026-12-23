# Les passes d'optimisation, avec et sans elles (cadrage A5)

Produit par `bench/passes.py` le 2026-12-23, `sverdc` du commit `555a55b`, sur AMD Ryzen 5 PRO 5675U with Radeon Graphics, cœur 3. Résultats : `results/2026-12-23-zen3-passes.csv`. 5 passes par cellule, alternées entre les deux versions.

Une passe n'est chronométrée que là où elle change l'assembleur. « gain » : toutes les passes avec elle battent toutes celles sans elle ; « perte » : l'inverse ; sinon « égalité ». Le rapport est celui des médianes, sans sur avec : au-dessus de 1, la passe fait gagner.

## unroll-and-jam (D54, active à `-O3`, `-funroll-and-jam` / `-fno-unroll-and-jam`)

Code changé dans 7 programmes sur 68.

| Programme | Taille | Avec | Sans | Sans / avec | Dispersion max | Verdict |
|---|---|---:|---:|---:|---:|---|
| example `montecarlo` | - | 544.1 ms | 543.5 ms | 0.999 | 1.2% | égalité |
| example `radon-ct` | - | 9.136 ms | 9.204 ms | 1.007 | 4.4% ⚠ | égalité |
| example `radon-seismic` | - | 8.561 ms | 8.496 ms | 0.992 | 3.5% ⚠ | égalité |
| example `schrodinger2d` | - | 6.574 ms | 6.617 ms | 1.007 | 8.2% ⚠ | égalité |
| example `stencil-generic` | - | 3.513 ms | 3.56 ms | 1.014 | 3.8% ⚠ | égalité |
| example `wave3d` | - | 26.12 ms | 26.29 ms | 1.007 | 6.2% ⚠ | égalité |
| kernel `dgemm` | large | 0.177 ns | 0.212 ns | 1.198 | 9.1% ⚠ | gain |
| kernel `dgemm` | small | 0.1239 ns | 0.1956 ns | 1.578 | 5.5% ⚠ | gain |

## interchange (D106, active à `-O3`, `-finterchange` / `-fno-interchange`)

Code changé dans 0 programmes sur 68.

Rien à chronométrer.

## fuse (D109, active à `-O3`, `-ffuse` / `-fno-fuse`)

Code changé dans 5 programmes sur 68.

| Programme | Taille | Avec | Sans | Sans / avec | Dispersion max | Verdict |
|---|---|---:|---:|---:|---:|---|
| example `radon-ct` | - | 9.188 ms | 9.172 ms | 0.998 | 2.8% | égalité |
| example `stencil-generic` | - | 3.52 ms | 3.567 ms | 1.013 | 5.2% ⚠ | égalité |
| rajaperf `Apps_ENERGY` | - | 3292 ms | 3477 ms | 1.056 | 12.7% ⚠ | égalité |
| rajaperf `Apps_PRESSURE` | - | 1898 ms | 2019 ms | 1.064 | 11.2% ⚠ | égalité |
| rajaperf `Lcals_HYDRO_2D` | - | 1049 ms | 1105 ms | 1.053 | 9.1% ⚠ | égalité |

## tile (D92, éteinte par défaut, `-ftile` / `-fno-tile`)

Code changé dans 4 programmes sur 68.

| Programme | Taille | Avec | Sans | Sans / avec | Dispersion max | Verdict |
|---|---|---:|---:|---:|---:|---|
| kernel `dgemm` | large | 0.1889 ns | 0.1766 ns | 0.935 | 10.0% ⚠ | perte |
| kernel `dgemm` | small | 0.1253 ns | 0.124 ns | 0.989 | 3.8% ⚠ | perte |
| rajaperf `Apps_LTIMES` | - | 1049 ms | 1378 ms | 1.313 | 0.2% | gain |
| rajaperf `Apps_LTIMES_NOVIEW` | - | 1049 ms | 1379 ms | 1.314 | 0.3% | gain |
| rajaperf `Polybench_FLOYD_WARSHALL` | - | 2138 ms | 4996 ms | 2.337 | 11.0% ⚠ | gain |


## Mesures reprises

Les cellules dont la dispersion dépassait 3 %, mesurées à nouveau avec 9 passes. Résultats : `results/2026-12-23-zen3-passes-again.csv`.

| Passe | Programme | Avec | Sans | Sans / avec | Dispersion max | Verdict |
|---|---|---:|---:|---:|---:|---|
| fuse | example `stencil-generic`  | 3.563 ms | 3.566 ms | 1.001 | 10.1% | égalité |
| fuse | rajaperf `Apps_ENERGY`  | 3327 ms | 3400 ms | 1.022 | 19.4% | égalité |
| fuse | rajaperf `Apps_PRESSURE`  | 1893 ms | 1998 ms | 1.055 | 26.6% | égalité |
| fuse | rajaperf `Lcals_HYDRO_2D`  | 1030 ms | 1092 ms | 1.061 | 19.4% | égalité |
| unroll-and-jam | example `stencil-generic`  | 3.579 ms | 3.569 ms | 0.997 | 18.0% | égalité |
