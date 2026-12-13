# bench/rajaperf : Sverd dans la RAJA Performance Suite

La [RAJA Performance Suite](https://github.com/LLNL/RAJAPerf) du LLNL mesure une centaine de kernels de calcul scientifique, chacun en C++ direct (`Base_Seq`), en C++ avec lambdas (`Lambda_Seq`) et avec RAJA (`RAJA_Seq`), avec une somme de contrôle par variante. Le fork `comuafr/RAJAPerf` y ajoute, sur sa branche `sverd`, une variante `Sverd_Seq` : le kernel écrit en Sverd (`KERNEL.sverd` à côté des sources C++), compilé par `sverdc` et appelé depuis le fichier de la variante séquentielle.

## Pourquoi pas un sous-module

Ce dépôt nomme ses objets en SHA-256, le fork en SHA-1 : git refuse (« cannot add a submodule of a different hash algorithm »). `PIN` tient l'URL et le commit du fork, `fetch.sh` le clone à ce commit dans `src/` (ignoré par git), avec ses propres sous-modules (RAJA, BLT).

## Lancer

En plus de ce qu'il faut pour `sverdc` (`README.md` à la racine) : `flang-23` pour la variante `Fortran_Seq`, et pour `asm.py` `lld-23` et `gfortran`.

```bash
bench/rajaperf/fetch.sh
cmake -S bench/rajaperf/src -B bench/rajaperf/build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++-23 -DCMAKE_C_COMPILER=clang-23 \
  -DCMAKE_CXX_FLAGS_RELEASE="-O3 -march=native -DNDEBUG" \
  -DENABLE_OPENMP=Off -DENABLE_TESTS=Off -DENABLE_EXAMPLES=Off \
  -DENABLE_SVERD=On -DSVERDC=$PWD/build/sverdc \
  -DENABLE_FORTRAN_KERNELS=On -DFORTRAN_KERNEL_COMPILER=flang-23
ninja -C bench/rajaperf/build          # une demi-heure de CPU la première fois
taskset -c 2 bench/rajaperf/build/bin/raja-perf.exe \
  -k Stream Basic_DAXPY -v Base_Seq RAJA_Seq Sverd_Seq Fortran_Seq --npasses 5 -od out
```

Les temps sont dans `out/RAJAPerf-timing-Average.csv`, les sommes de contrôle dans `out/RAJAPerf-checksum.txt`. `SVERD_FLAGS` (défaut `-O3;-march=native`) donne les options de `sverdc`.

## Ajouter un kernel

1. `src/<groupe>/KERNEL.sverd` : le kernel sur des vues, et une fonction `pub extern "C" fn sverd_<groupe>_<kernel>(...)` qui fait les vues avec `View::from_raw`.
2. `KERNEL-Seq.cpp` : la déclaration `extern "C"`, un `case Sverd_Seq` sous `#if defined(RUN_SVERD)`, et `Sverd_Seq` dans la liste des variantes.
3. `CMakeLists.txt` du groupe : le nom dans `sverd_kernel_objects(...)`.

## Premiers résultats

Six kernels, 1 000 000 d'éléments, un cœur, clang++-23 `-O3 -march=native` contre `sverdc -O3 -march=native`. Temps moyen en secondes, plus bas est mieux : 5 passes pour `DAXPY` et `DOT`, 3 pour les autres. Toutes les sommes de contrôle passent.

| Kernel | Base_Seq | RAJA_Seq | Sverd_Seq |
|--------|---------:|---------:|----------:|
| Basic_DAXPY | 0,619 | 0,560 | 0,579 |
| Stream_ADD | 2,814 | 2,877 | 2,872 |
| Stream_COPY | 2,292 | 2,385 | 2,264 |
| Stream_DOT | 3,750 | 2,948 | 1,938 |
| Stream_MUL | 2,395 | 2,433 | 2,416 |
| Stream_TRIAD | 2,530 | 2,595 | 2,592 |

Cinq de ces kernels sont bornés par la bande passante mémoire : les trois variantes y sont à égalité, aux écarts de mesure près (`DAXPY` a varié de plus de 10 % d'une exécution à l'autre). Sur `DOT`, `reduce(+: s)` autorise la réassociation, donc une réduction vectorisée sur plusieurs accumulateurs, que le C++ sans `-ffast-math` n'a pas ; la somme de Sverd est d'ailleurs celle des variantes compensées (`kahan`, `cascade`) de la suite.

## Comparer l'assembleur plutôt que les temps

La machine de développement est un petit VPS : d'une exécution à l'autre un même kernel varie de 10 à 20 %, et les temps ci-dessus ne valent que comme ordre de grandeur. La comparaison se fait donc sur le code généré, les objets étant dans `build/src/<groupe>/` (`KERNEL.sverd.o` et `CMakeFiles/<groupe>.dir/KERNEL-Seq.cpp.o`) :

```bash
llvm-objdump-23 -d --no-show-raw-insn bench/rajaperf/build/src/lcals/FIRST_DIFF.sverd.o
```

Dix kernels `Lcals` sont portés (`DIFF_PREDICT`, `EOS`, `FIRST_DIFF`, `FIRST_MIN`, `FIRST_SUM`, `GEN_LIN_RECUR`, `HYDRO_1D`, `INT_PREDICT`, `PLANCKIAN`, `TRIDIAG_ELIM`), sommes de contrôle identiques. Ce que la lecture de leur assembleur a donné :

- `FIRST_DIFF`, `FIRST_SUM`, `HYDRO_1D`, `EOS` : `sverdc` gardait `y[i + 1]` d'une itération pour la suivante au lieu de relire `y[i]`, ce qui coûtait deux mélanges (`vperm2f128`, `vshufpd`) par vecteur, absents du C++. Corrigé dans `sverdc` (load PRE coupé dans les boucles, `test/codegen/stencil-no-recurrence.sverd`) : la boucle est maintenant celle du C++, instruction pour instruction.
- `PLANCKIAN` : `sverdc` vectorise la division mais appelle `exp` quatre fois par vecteur, le C++ reste scalaire. Avec `-fveclib=libmvec` dans `SVERD_FLAGS`, `exp` serait vectorisé ; le C++ aurait alors droit à la même option.
- `TRIDIAG_ELIM`, `INT_PREDICT`, `DIFF_PREDICT` : la boucle vectorielle est celle du C++, instruction pour instruction.
- `GEN_LIN_RECUR` : première boucle identique ; la seconde, qui parcourt les indices à rebours, est vectorisée par `sverdc` et reste scalaire en C++.
- `FIRST_MIN` n'est vectorisé ni en Sverd ni en C++.

Dix kernels `Basic` de plus sont portés (`COPY8`, `IF_QUAD`, `INIT3`, `INIT_VIEW1D`, `INIT_VIEW1D_OFFSET`, `MULADDSUB`, `NESTED_INIT`, `PI_REDUCE`, `REDUCE3_INT`, `TRAP_INT`). Leurs sommes de contrôle passent (une exécution de vérification : `--checkrun 1 --size 100000`). Leur assembleur :

- `INIT3`, `INIT_VIEW1D`, `INIT_VIEW1D_OFFSET`, `NESTED_INIT` : mêmes boucles vectorielles que le C++ (dans les deux, la conversion d'un indice de 64 bits en `f64` passe par des scalaires, faute d'instruction AVX2).
- `MULADDSUB`, `REDUCE3_INT` : mêmes opérations, déroulées deux et quatre fois côté Sverd.
- `IF_QUAD` : vectorisé par `sverdc` (`vsqrtpd`, masques), scalaire en C++, où `sqrt` peut écrire `errno`.
- `PI_REDUCE`, `TRAP_INT` : vectorisés par `sverdc` grâce à `reduce`, scalaires en C++ (pas de réassociation sans `-ffast-math`).
- `COPY8` : huit appels à `memcpy` côté Sverd, une boucle vectorielle côté C++.

Ce que le portage a appris sur le langage : un pointeur brut ne s'indexe pas (un tableau de pointeurs venu de C se lit par `View::<*f64, 1>::from_raw`) ; `reduce` ne prend qu'un opérateur par boucle (somme et minimum de flottants dans la même boucle ne s'écrivent pas) ; une vue de rang 3 a son premier indice le plus rapide en mémoire, comme en Fortran.

## Cinquante et un kernels, contre le C++, RAJA et Fortran, en AVX-512

Vingt-cinq kernels de plus sont portés : les treize `Polybench`, dix `Apps` (`DEL_DOT_VEC_2D`, `ENERGY`, `FIR`, `LTIMES`, `LTIMES_NOVIEW`, `MATVEC_3D_STENCIL`, `NODAL_ACCUMULATION_3D`, `PRESSURE`, `VOL3D`, `ZONAL_ACCUMULATION_3D`), `Lcals_HYDRO_2D` et `Basic_REDUCE_STRUCT`. Le fork a aussi une variante `Fortran_Seq` : chacun des 51 kernels est écrit une seconde fois en Fortran (`KERNEL.f90`, `bind(C)`, même interface C que le kernel Sverd, `src/common/ForeignKernel.hpp`), compilé par le compilateur donné à `-DENABLE_FORTRAN_KERNELS=On -DFORTRAN_KERNEL_COMPILER=flang-23`.

**Les sommes de contrôle de ces vingt-cinq kernels et de toutes les variantes Fortran n'ont pas été exécutées** : seules celles des vingt-six premiers kernels Sverd l'avaient été. Tout compile et se lie ; la vérification est une exécution de la suite à taille réduite (`--checkrun 1 --size 20000 -v Base_Seq Sverd_Seq Fortran_Seq`), à faire avant de se fier aux portages.

`asm.py` fait la comparaison sans rien exécuter : pour chaque kernel il compile pour `-march=znver4` le C++ de la suite (clang++-23 `-O3`), le Sverd (`sverdc -O3`) et le Fortran (flang-23 et gfortran, `-O3`), trouve les boucles internes de chaque objet et attribue celles du C++ à `Base_Seq` ou `RAJA_Seq` par les informations de debug. Le résultat est dans [`ASM.md`](ASM.md) ; `asm.py groupe/KERNEL -v` montre le désassemblage. `znver4` est la cible AVX-512 choisie parce que c'est celle où les quatre compilateurs prennent des vecteurs de 512 bits : pour `x86-64-v4` et les cibles Intel (`skylake-avx512`, `sapphirerapids`), LLVM reste à 256 bits par réglage.

Ce que la lecture a donné, sur la boucle la plus large de chaque variante :

- **Sverd n'est nulle part plus étroit que le C++ de la suite ni que flang.** Sur 51 kernels, 43 ont leur boucle en 512 bits côté Sverd, 31 côté `Base_Seq` et `RAJA_Seq`, 35 côté flang, 37 côté gfortran (dont dix où la somme reste additionnée dans l'ordre).
- **Réductions** (`Stream_DOT`, `PI_REDUCE`, `TRAP_INT`, `FIR`, `2MM`, `3MM`, `GEMM`, `ATAX`, `MVT`, `GESUMMV`, `GEMVER`) : `reduce(+: s)` donne une somme vectorisée sur plusieurs accumulateurs (`vfmadd231pd` sur quatre registres `zmm`). Le C++ et flang, sans `-ffast-math`, restent scalaires. gfortran vectorise les produits mais additionne les huit voies une par une (`ASM.md` le signale : « somme dans l'ordre ») : la chaîne d'additions est celle du code scalaire.
- **Boucles à travers une liste d'indices** (`DEL_DOT_VEC_2D`, `MATVEC_3D_STENCIL`, `ZONAL_ACCUMULATION_3D`) : `parallel for` dit que les zones sont distinctes, la boucle est vectorisée avec des `gather` ; flang y arrive aussi (les tableaux muets de Fortran ne se recouvrent pas), le C++ et gfortran non. Réserve pour `MATVEC_3D_STENCIL` : les portages reçoivent les 14 tableaux alloués et les indexent avec un décalage, là où le C++ reçoit 27 pointeurs dont 13 sont ces tableaux décalés.
- **`IF_QUAD`, `PLANCKIAN`** : vectorisés par Sverd, flang et gfortran, scalaires en C++ (`sqrt` et `exp` peuvent écrire `errno`).
- **`NODAL_ACCUMULATION_3D` a montré un manque de `sverdc`** : le C++ et flang regroupaient deux à deux les huit mises à jour voisines (`vaddpd` sur 128 bits), Sverd non. Le vectoriseur SLP de LLVM, éteint par défaut dans le pipeline, n'était jamais lancé par `sverdc` ; Clang et Flang l'allument à partir de `-O2`. Corrigé (`test/codegen/slp.sverd`) : la boucle est maintenant celle de flang, instruction pour instruction.
- **`REDUCE_STRUCT` est le seul kernel où Sverd est derrière un autre compilateur** : somme, minimum et maximum de flottants dans la même boucle. gfortran fait les minimums et maximums en une instruction par vecteur (`vminpd`), parce que `MIN` de Fortran n'y dit rien d'un NaN ; `sverdc` reste scalaire, comme flang et le C++ (plan §13, point 36 : `llvm.minnum` à côté d'une autre réduction).
- **`COPY`, `COPY8`** : Sverd et gfortran appellent `memcpy`, le C++ et flang gardent une boucle vectorielle.
- **Égalité** sur les stencils et les boucles simples (`Stream`, `DAXPY`, `EOS`, `HYDRO_1D`, `HYDRO_2D`, `HEAT_3D`, `JACOBI_1D`, `JACOBI_2D`, `FDTD_2D`, `VOL3D`, `PRESSURE`, `ENERGY`...) : mêmes boucles en 512 bits, aux facteurs de déroulage près. `ADI`, `LTIMES` et `FIRST_MIN` (récurrences, recherche du premier minimum) ne sont vectorisés par personne.

Ces constats portent sur la forme du code, pas sur des temps : une boucle plus large n'est pas toujours plus rapide (les `gather`, la fréquence en 512 bits), et les kernels bornés par la mémoire ne distinguent pas les variantes. Restent non portés : les éléments finis d'`Apps` (`*3DPA`, `EDGE3D`, `FEMSWEEP`, `INTSC_*`), `Algorithm`, `Comm`, et les kernels à atomiques.
