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

Ce n'est qu'un point de départ : six kernels sur une centaine, les plus simples, une seule machine, ni Fortran ni variantes parallèles.
