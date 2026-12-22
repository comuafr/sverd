# bench : expérience oracle (M-1)

Cette suite chiffre le gain que Sverd peut espérer avant d'écrire le compilateur (plan §9, M-1). Elle deviendra la suite de non-régression des performances (M4).

Les résultats sont dans [RESULTS.md](RESULTS.md), produit par `run.py`. Leur lecture est dans [ANALYSE.md](ANALYSE.md).

## Lancer

```bash
./run.py                    # compile tout, mesure, écrit RESULTS.md et results/results.csv
./run.py --build-only
./run.py --kernels dot,dgemm --variants 1,4 --rounds 1
```

Il faut `build/sverdc` (ou `SVERDC=<chemin>`), LLVM 23 (`clang++-23`, `flang-23`, `opt-23`, `llc-23`, Polly), gfortran et `taskset`. `LLVM_SUFFIX` change le suffixe des outils, `BENCH_CPU` le cœur utilisé. Une exécution complète prend environ 3 minutes par passe.

## Les passes de `sverdc`, avec et sans elles

`passes.py` (chantier A5 du cadrage) mesure chaque passe d'optimisation de `sverdc` avec et sans elle : unroll-and-jam (D54), échange (D106), fusion (D109) et tuilage (D92). Il prend les noyaux d'ici, les exemples et les noyaux Sverd de `rajaperf/` (qu'il faut avoir construits). Pour chaque passe, il compare d'abord l'assembleur de chaque programme avec et sans elle, et ne chronomètre que là où elle change le code. Les deux versions passent à tour de rôle, et chaque cellule reçoit un verdict (gain, perte, égalité) selon [PROTOCOLE.md](PROTOCOLE.md). Résultats dans `results/<date>-<machine>-passes.csv` et [PASSES.md](PASSES.md).

```bash
./passes.py --build-only                          # hors mode mesure : compile, compare l'assembleur (6 min)
BENCH_CPU=3 ./passes.py --measure-only --machine zen3   # en mode mesure (environ 25 min)
```

## Kernels

| Kernel | Ce qu'il mesure | Taille en cache | Taille hors cache |
|--------|-----------------|-----------------|-------------------|
| `daxpy` | écriture avec alias possible | 1 000 | 8 000 000 |
| `dot` | réduction flottante | 1 000 | 8 000 000 |
| `norm` | réduction flottante | 2 000 | 16 000 000 |
| `expsum` | réduction et maths vectorielles | 2 000 | 16 000 000 |
| `prefix` | récurrence (non vectorisable) | 1 000 | 8 000 000 |
| `stencil` | nid 2D, 16 balayages de Jacobi 5 points | 40 × 40 | 2 000 × 2 000 |
| `dgemm` | nid 3D naïf, ordre j, k, i | 32 | 1 000 |
| `spmv` | CSR, accès indirect, indices `i32` | 200 lignes | 2 000 000 lignes |
| `nbody` | réductions multiples, `sqrt` et division | 256 | 4 096 |
| `integrate` | callback et réduction | 1 000 | 10 000 000 |
| `transpose` | nid 2D à pas non unitaire | 40 | 4 000 |

« En cache » tient dans un L1 de 32 Kio ; « hors cache » dépasse un L3 de 16 Mio. `nbody` et `integrate` sont bornés par le calcul : leur seconde taille ne sort pas du cache.

Le stencil enchaîne plusieurs balayages (a vers b, puis b vers a) pour que le tuilage temporel de la variante 5 ait un sens.

## Variantes

Chaque kernel est dans `kernels/<nom>/`, avec la même interface C (`harness/kernels.h`).

| Variante | Fichier | Compilation |
|----------|---------|-------------|
| 1, C++ idiomatique | `idiomatic.cpp` | `clang++ -O3 -march=native` |
| 2, C++ expert | `expert.cpp` | idem, plus `-fopenmp-simd -fno-math-errno -fveclib=libmvec` |
| 3f, 3g, Fortran | `fortran.f90` | flang et gfortran, `-O3 -march=native` |
| 3f+, 3g+, Fortran fast-math | `fortran.f90` | flang `-O3 -ffast-math`, gfortran `-Ofast` |
| 4, IR annoté à la main | `sverd.ll` | `opt -O3 -mcpu=native -vector-library=LIBMVEC`, puis `llc -O3` |
| S, Sverd par `sverdc` | `<nom>.sverd` | `sverdc -O3 -march=native -fveclib=libmvec -c`, sans substitution (`SVERD_GAPS` de `run.py` est vide) |
| 5p, plafond par Polly | `expert.cpp` | variante 2, plus `-mllvm -polly` |
| 5h, plafond à la main | `tiled.cpp` | comme la variante 2 (`dgemm` et `stencil` seulement) |

Les variantes 6 (Mojo) et 7 (Chapel) ne sont pas encore écrites.

### Variante 4

`sverd.ll` est l'IR que `sverdc` devrait émettre pour le fichier `.sverd` voisin, écrit à la main en suivant la table de lowering du plan (§7) :

- vues scalarisées en `(ptr noalias, extents, lda)`, `readonly` pour les vues en lecture ;
- boucles `for` avec nombre d'itérations calculé à l'entrée, compteur `icmp ult` et `add nuw nsw`, `llvm.loop.mustprogress` ;
- `parallel for` : `llvm.access.group` et `llvm.loop.parallel_accesses` ;
- `reduce` : `reassoc nsz` sur la seule opération de réduction ; `contract` partout ;
- fonctions internes, `nounwind`, attributs d'effets sur les fonctions `[[pure]]` ;
- closure à type unique : environnement éclaté, appel direct.

L'IR est écrit sous forme SSA (après `mem2reg`), sans optimisation faite à la main : le calcul des indices reste dans la boucle interne, `b[k, j]` n'est pas sorti de la boucle dans `dgemm`.

Les fichiers `.sverd` supposent un constructeur `View::from_raw(ptr, extents...)` utilisable dans `unsafe`, que le plan ne spécifie pas encore.

### Fortran

Les variantes 3f+ et 3g+ ne font pas partie du plan. Elles sont là parce que flang et gfortran, en `-O3` seul, ne réassocient pas les réductions flottantes : sans elles, Fortran paraîtrait plus lent qu'il ne l'est chez ses utilisateurs, qui compilent le plus souvent en fast-math. Le critère A est calculé avec et sans elles.

## Mesure

`harness/driver.cpp` alloue les données (alignées sur 64 octets), appelle le kernel une fois pour la somme de contrôle, puis le chronomètre : le nombre de répétitions est calibré pour qu'un échantillon dure au moins 30 ms, et le meilleur de 10 échantillons est retenu (4 quand un appel dépasse 0,5 s). `run.py` lance chaque case en cinq passes au moins (un processus chacune) et garde leur médiane, avec la dispersion des passes ; les conditions de la machine (fréquence, boost, SMT, virtualisation) sont relevées. Les règles sont dans [PROTOCOLE.md](PROTOCOLE.md). Le temps est rapporté en nanosecondes par unité de travail.

Pour chaque objet, `run.py` relève aussi la taille de `.text` et la largeur du plus grand registre vectoriel utilisé, et garde les remarques du vectoriseur dans `build/v*/<kernel>.remarks`.

Les sommes de contrôle de toutes les variantes sont comparées (tolérance relative 1e-9) ; un écart fait échouer `run.py`.

## Autres expériences

- [experiments/minmax](experiments/minmax/README.md) : lowering des réductions `min` / `max` flottantes (journal du plan, point 7).

### Variante S

Le fichier `.sverd` de chaque kernel est compilé par `sverdc` tel qu'il est. Ce qu'il ne saurait pas compiler serait remplacé avant, par la table `SVERD_GAPS` de `run.py` : elle est vide depuis que `Numeric` est dans le prélude et que les pointeurs ont `offset` (D57, D58). La source adaptée, l'IR optimisé et la liste des substitutions faites sont dans `build/vS/` (`.sverd`, `.opt.ll`, `.remarks`).
