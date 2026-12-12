# bench/rajaperf : Sverd dans la RAJA Performance Suite

La [RAJA Performance Suite](https://github.com/LLNL/RAJAPerf) du LLNL mesure une centaine de kernels de calcul scientifique, chacun en C++ direct (`Base_Seq`), en C++ avec lambdas (`Lambda_Seq`) et avec RAJA (`RAJA_Seq`), avec une somme de contrôle par variante. Le fork `comuafr/RAJAPerf` y ajoute, sur sa branche `sverd`, une variante `Sverd_Seq` : le kernel écrit en Sverd (`KERNEL.sverd` à côté des sources C++), compilé par `sverdc` et appelé depuis le fichier de la variante séquentielle.

## Pourquoi pas un sous-module

Ce dépôt nomme ses objets en SHA-256, le fork en SHA-1 : git refuse (« cannot add a submodule of a different hash algorithm »). `PIN` tient l'URL et le commit du fork, `fetch.sh` le clone à ce commit dans `src/` (ignoré par git), avec ses propres sous-modules (RAJA, BLT).

## Lancer

```bash
bench/rajaperf/fetch.sh
cmake -S bench/rajaperf/src -B bench/rajaperf/build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++-23 -DCMAKE_C_COMPILER=clang-23 \
  -DCMAKE_CXX_FLAGS_RELEASE="-O3 -march=native -DNDEBUG" \
  -DENABLE_OPENMP=Off -DENABLE_TESTS=Off -DENABLE_EXAMPLES=Off \
  -DENABLE_SVERD=On -DSVERDC=$PWD/build/sverdc
ninja -C bench/rajaperf/build          # une demi-heure de CPU la première fois
taskset -c 2 bench/rajaperf/build/bin/raja-perf.exe \
  -k Stream Basic_DAXPY -v Base_Seq RAJA_Seq Sverd_Seq --npasses 5 -od out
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

Dix kernels `Basic` de plus sont portés (`COPY8`, `IF_QUAD`, `INIT3`, `INIT_VIEW1D`, `INIT_VIEW1D_OFFSET`, `MULADDSUB`, `NESTED_INIT`, `PI_REDUCE`, `REDUCE3_INT`, `TRAP_INT`). Ils compilent et se lient à la suite, mais **leurs sommes de contrôle n'ont pas été vérifiées** : la suite n'a pas été relancée. Leur assembleur :

- `INIT3`, `INIT_VIEW1D`, `INIT_VIEW1D_OFFSET`, `NESTED_INIT` : mêmes boucles vectorielles que le C++ (dans les deux, la conversion d'un indice de 64 bits en `f64` passe par des scalaires, faute d'instruction AVX2).
- `MULADDSUB`, `REDUCE3_INT` : mêmes opérations, déroulées deux et quatre fois côté Sverd.
- `IF_QUAD` : vectorisé par `sverdc` (`vsqrtpd`, masques), scalaire en C++, où `sqrt` peut écrire `errno`.
- `PI_REDUCE`, `TRAP_INT` : vectorisés par `sverdc` grâce à `reduce`, scalaires en C++ (pas de réassociation sans `-ffast-math`).
- `COPY8` : huit appels à `memcpy` côté Sverd, une boucle vectorielle côté C++.

Ce que le portage a appris sur le langage : un pointeur brut ne s'indexe pas (un tableau de pointeurs venu de C se lit par `View::<*f64, 1>::from_raw`) ; `reduce` ne prend qu'un opérateur par boucle (somme et minimum de flottants dans la même boucle ne s'écrivent pas) ; une vue de rang 3 a son premier indice le plus rapide en mémoire, comme en Fortran.

Ce n'est qu'un point de départ : vingt-six kernels sur une centaine, les plus simples, une seule machine, ni Fortran ni variantes parallèles.
