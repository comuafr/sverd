# Sverd

[![CI](https://github.com/comuafr/sverd/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/comuafr/sverd/actions/workflows/ci.yml)

Sverd est un langage compilé (AOT), fortement typé, à syntaxe de la famille C, pour le calcul haute performance sur LLVM. Il reprend la sémantique de Fortran (pas d'alias par défaut, tableaux N-dim en colonnes, boucles concurrentes) dans un langage doté de génériques vérifiés à la définition, de RAII et sans GC.

- Extension des sources : `.sverd`
- Compilateur : `sverdc` (C++, style LLVM, CMake)

## État

Le document de référence est [docs/PLAN.md](docs/PLAN.md) (v0.4) : spécification, grammaire, architecture du compilateur et roadmap. Le code du compilateur est décrit dans [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), l'histoire du plan et des questions tranchées dans [docs/JOURNAL.md](docs/JOURNAL.md).

| Jalon | État |
|-------|------|
| M-1, expérience oracle | Mesurée pour les variantes 1 à 5 : voir [bench/ANALYSE.md](bench/ANALYSE.md). Mojo et Chapel restent à faire |
| M0, noyau du compilateur | En place : lexer, parser, sémantique, HIR, génération LLVM, pilote, tests |
| M1, mémoire, RAII, vues | Critères d'acceptation atteints : `unsafe` et pointeurs bruts, `panic`, `assert`, contrôles debug, enums simples, `impl`, UFCS, opérateurs, types move-only et `drop`, `Array` et `View`, sous-vues, `-fcheck-alias`, garde-fous statiques d'aliasing (§3.4), `split_at`, `math`, `-g`. `clone` est arrivé avec les concepts (M3), `View::<T, R>::from_raw` (vue sur un pointeur brut, pour les noyaux appelés depuis C) ensuite |
| M2, types fonction et closures | Fait : `fn(A, B) -> C`, fonctions comme valeurs, appel indirect, lambdas à capture explicite, closures appelées directement, lambda sans capture convertie en `fn`, closure passée à une fonction générique par `where F: fn(...)` (critère d'acceptation atteint avec capture : `test/codegen/generics.sverd`) |
| M3, génériques, concepts, const-eval | Fait : les six critères d'acceptation passent, et la liste « pas encore là » du §3.9 est faite. En place : `const X: T = expr;`, `const fn`, interpréteur sur HIR, tailles de tableau et rangs calculés à la compilation ; paramètres de type et de valeur (`N: isize`) sur les fonctions, les structs et les `impl`, tailles de tableau calculées sur les paramètres (`[M * N]T`), déduction, `f::<T, 3>(x)`, `where F: fn(...)`, `where T: Copy`, conditions sur les valeurs (`where N > 0`, `where is_pow2(N)`), concepts déclarés (`concept Numeric<T> requires Copy<T> { ... }`, `where T: Numeric`) à conformité structurelle, `impl Concept<X> for X` comme adaptateur, un seul par couple, `clone` et le concept prédéfini `Clone`, types associés (`type Real: Copy, Numeric;`, `T::Real`), surcharge par contraintes (le candidat le plus contraint gagne, choix figé à la définition), vérification à la définition, monomorphisation sur le HIR ; `Matrix<T, M, N>` et `dot<T>` fonctionnent. Les six critères d'acceptation sont atteints (la règle de l'orphelin depuis les modules : `test/modules/coherence.sverd`). `where` sur un struct (`struct Vec<T, N: isize> where T: Numeric, N > 0`), vérifié à chaque instance nommée ; `impl` générique d'un concept (`impl<T> Zero<Pair<T>> for Pair<T> where T: Zero`) et `where` sur un `impl` ; `Pair<U>` satisfait un concept dans un générique par cet `impl` ; de même pour un enum générique, `Option<T>` et `Result<T, E>` compris. formes partielles (`impl<T> C<Result<T, f64>> for Result<T, f64>`), sans recouvrement entre deux `impl`. `sizeof(T)` et `is_copy<T>`, dans les `where` et comme constantes. `where` sur un enum, `impl<T> E<T>`, type associé dans un champ (`r: T::Real`), nom qualifié d'un type générique (`geom::Pair<i32>`), `impl<T> C<T> for T`, exigence générique d'un concept (`fn fold<A>(...)`), satisfaction structurelle par une fonction générique (`Pair<U>`, `[2]U`). `Zero` et `Numeric` dans le prélude, `p.offset(n)` sur un pointeur : les noyaux de `bench/kernels` compilent tels quels. Receveur emprunté par `x.f()` (D62), destructeur d'un struct générique (D63), opérateur générique (D64), fonction générique comme valeur (`id::<i32>`), lambda dans un générique, `T::Real::zero()`, type associé d'un type concret (`f64::Real`), clause `where` sur une exigence générique, `const fn` générique et exigences `const fn` d'un concept (D65), `ConstZero` et `ConstNumeric` dans le prélude, appel d'une exigence sur un type connu (`total(&v)`, `f64::zero()`, D66), type associé d'un type associé (`T::Real::Real`), concepts à plusieurs paramètres (`where M: Mul<V>`, D67), vues et tableaux génériques sur le rang (`View<T, R>`, D68) boucle sur les éléments (`for x in v`, D69) `Array::<T, R>::like(v)` (D70) expressions de tableaux comme valeur (`let r = a + 2.0 * b`, D71), masques et `any` / `all` / `count` (`x = y > 0.0 ? sqrt(y) : x`, D72), `sum` / `product` / `minval` / `maxval` (D73), fonctions `[[elemental]]` (D74), instruction `where` à masque nommé (D75), `One` et `Ordered` pour `product` / `minval` / `maxval` sur tout type (D77), tailles dans un tableau (`new(extents(v))`, D101), paramètre `[[fused]]` (D100), `match` sur un paramètre de valeur (`match R { 2 => ... }`, D79), conditions sur des valeurs dans le `where` d'un opérateur générique, d'un destructeur générique et d'un `impl`, `impl` générique d'un concept pour les tableaux, les pointeurs, les types de fonction et une taille calculée (`impl<T, N: isize> C<[N]T> for [N]T`, `fn(A) -> B`, `[N + 1]T`), contrainte `fn(...)` sur un struct ou un enum, `sizeof` d'un struct dans le type d'un champ, paramètres de valeur de tout type entier ou `bool`, opérateur générique à contrainte `fn(...)` ou exigence d'un concept, concept à plusieurs paramètres requis par un concept, demandé d'un type associé, à `impl` générique sur ses arguments (`impl<V> Mul<Mat, V> for Mat`) et appelé sur des types connus, exigence `[[elemental]]`. Restent refusés (« not supported yet ») : `sizeof(T)` d'un paramètre dans le type d'un champ, un motif d'`impl` à taille de deux paramètres (`[N + M]T`) ; l'indexation par un tableau d'indices est écartée ([journal du plan](docs/JOURNAL.md), point 53) |
| M3b, types somme | Fait, sauf la migration de `core` (qui n'existe pas encore). Enums à charge utile, génériques ou non ; `match` (motifs plats, liaison par valeur ou par référence, exhaustivité vérifiée) ; prélude `Option<T>` et `Result<T, E>` ; `Option<&T>` en un pointeur ; `try`. Les trois critères d'acceptation passent (`test/exec/try.sverd`, `test/sema/match.sverd`) |
| M4, optimisation et sémantique HPC | Terminé. `reduce(op: v) for ...`, `parallel for` (règle de localité vérifiée, métadonnées pour le vectoriseur), `-fveclib`, affectation de tableaux à la Fortran (`x[1..n] = x[0..n-1]`, `c = a + 2.0 * b` en une boucle, `-Wtemporary`), `[[pure]]` vérifié, avec des attributs LLVM calculés sur le code réellement généré. Les quatre critères sont atteints : le code de `sverdc` fait 100 % de l'IR oracle sur `bench/` ([bench/ANALYSE.md](bench/ANALYSE.md)). Les threads de `parallel for` sont pour M7 |
| M5, modules et import C | Fait (2026-12-15) : modules à plusieurs fichiers (`import geom;`, `-I`, visibilité `pub`, noms qualifiés `geom::norm2`) ; compilation séparée avec `--build-dir` (un objet et une interface `.sverdi` par module, recompilation incrémentale) ; un type satisfait un concept de la même façon dans tout le programme ; champs privés au module, `pub` sur un champ ; `import c "header.h";` par les bibliothèques Clang (fonctions, structs, enums, constantes des macros, pointeurs de fonctions). structs C par valeur par des thunks que Clang compile. Le critère `cblas_ddot` passe (`test/exec/import-c-cblas.sverd`, avec OpenBLAS). Le job `aarch64` de l'intégration continue passe les tests d'`import c` sur une machine ARM. |
| M5b, bibliothèque IO | Fait (2026-12-15). Prélude : `str` et `String` en UTF-8 garanti, `List<T>`, chaînes interpolées `$"x = {x,8:F3}"` et concept `Format`, `print` et `println`, `for x in it` sur un itérateur, `Parse` (`f64::parse(s)`). Modules écrits en Sverd, à côté de `sverdc` : `io::raw` (descripteur fermé une seule fois, tampons en vues, erreurs en `Result<T, IoError>`) et `io` (`Reader`, `Writer`, `File::read_all_text`, `File::read_lines`, `Path`, `Directory`, `args`, tableaux bruts, `.npy` échangés avec NumPy, matrices en texte). Aucun `unsafe` dans un programme qui s'en sert ; le runtime et la bibliothèque tournent sous ASan et UBSan dans la CI. Reste ouvert : emprunter un temporaire ([journal du plan](docs/JOURNAL.md), point 64), branche Windows du runtime jamais compilée. |
| M6, Fortran | Terminé. `extern "fortran"` (symbole, arguments par référence, longueurs cachées des chaînes), bibliothèques et objets à lier ; `as_ptr`, `as_mut_ptr`, `stride` : `dgemm` et `dgemv` appelés avec des vues et des sous-blocs (critère du jalon) ; `complex<f32>` et `complex<f64>`, passés à C et à Fortran par valeur ou en résultat (thunk compilé par Clang), `_Complex` importé des headers ; `View::from_raw_strides` (une vue avec son `lda`) ; module `linalg` : BLAS et LAPACK derrière des vues, pour les quatre types d'élément (`gemm`, `solve`, `cholesky`, `lstsq`, `eigh`, `svd`...) |
| M7, parallélisme | Commencé : `-fthreads` partage un `parallel for` entre les threads du runtime OpenMP, réductions comprises, celles par un opérateur du programme aussi, au-dessus d'un seuil d'itérations qui suit le coût du corps, calculé à l'exécution quand une boucle interne a une longueur qui n'est connue que là ; `-ftile` (expérimental) coupe en tuiles le nid d'un produit de matrices ; *unroll-and-jam*, échange des boucles d'un `parallel for` et fusion de nids consécutifs à `-O3` ; une première boucle trop courte pour les threads partage ses itérations avec les suivantes du nid. Reste : MLIR |
| M8 | À faire |
| M9, outils d'édition | En cours : coloration syntaxique et indentation pour Vim, Neovim, Emacs et VS Code faites ([`editors/`](editors/README.md)) ; le serveur de langage `sverd-lsp` donne les erreurs, l'autocomplétion, l'aide sur les arguments, la navigation (survol, définition, usages, plan du fichier), le renommage et l'extraction de fonction, branché dans Vim (par vim-lsp) et VS Code ; reste à essayer Neovim et Emacs ([#3](https://github.com/comuafr/sverd/issues/3)) |
| Bibliothèque numérique | Fait (2026-12-16), quatre modules en Sverd : `random` (xoshiro256\*\*, lois, un flux par itération), `sort` (tri, indices, recherche), `fft` (toutes longueurs, complexes, réels, matrices, plans), `stats` (moyenne, variance, quantiles, histogramme, corrélation) ; vérifiés contre NumPy (`docs/PLAN.md`, §11) |

## Apprendre

Le [guide](docs/guide/README.md) apprend le langage en onze courts chapitres, des tableaux à `parallel for`, la bibliothèque et l'appel de C, de Fortran et depuis Python, avec une page pour [venir de Fortran](docs/guide/venir-de-fortran.md) et une pour [venir de C++](docs/guide/venir-de-cpp.md). Ses programmes sont compilés et exécutés par les tests.

## Exemples

`examples/` contient six programmes complets, chacun vérifié contre la même chose écrite en C, en C++ et en Fortran (`lit-23 -v examples`, voir `examples/README.md`) : un Monte-Carlo (option asiatique), un stencil générique sur le type et le rayon, l'équation de Schrödinger 2D sur des complexes, l'onde acoustique 3D à 25 points, la transformée de Radon du scanner avec rétroprojection filtrée, et la transformée de Radon linéaire de la sismique avec son adjointe.

Ce que `sverdc` compile aujourd'hui : le langage du plan jusqu'à M6, avec les ajouts de M7 et M9 du tableau ci-dessus : fonctions et surcharge, structs, enums à charge utile, `match` et `try`, tableaux `[N]T`, `Array<T, R>` et `View<T, R>` (sous-vues, `split_at`, rang générique), affectation et expressions de tableaux à la Fortran, `where`, `reduce`, `parallel for` (threads avec `-fthreads`), génériques vérifiés à la définition, concepts et `const fn`, lambdas et types fonction, références, pointeurs bruts et `unsafe`, `drop` et types move-only, modules et compilation séparée, `import c`, `extern "C"` et `extern "fortran"`, chaînes interpolées, et la bibliothèque du prélude et de `std/`. Ce qui n'est pas encore fait est refusé avec « is not supported yet » ; les limites connues sont dans le tableau et au §13 du [plan](docs/PLAN.md).

## Installer

Pour Linux, x86-64 ou ARM (`aarch64`), avec une glibc 2.35 ou plus récente (Ubuntu 22.04, Debian 12, Fedora 36). Il faut un compilateur C (`gcc` ou `clang`), qui fait l'édition de liens ; LLVM n'est pas nécessaire.

Les archives sont dans les [versions publiées](https://github.com/comuafr/sverd/releases). Dans le répertoire du téléchargement :

```bash
mkdir -p ~/.local && tar -xf sverd-*-linux-$(uname -m).tar.xz -C ~/.local --strip-components=1
sverdc --version            # ~/.local/bin doit être dans le PATH
```

L'archive peut aller dans n'importe quel répertoire, et y être déplacée. Elle contient `sverdc`, sa bibliothèque, le serveur de langage `sverd-lsp`, les fichiers des éditeurs (`share/sverd/editors`, voir [`editors/README.md`](editors/README.md)), le guide et les exemples (`share/doc/sverd`). Pour VS Code :

```bash
code --force --install-extension ~/.local/share/sverd/editors/sverd.vsix
```

Depuis les sources, sur une machine qui a LLVM 23 (section suivante), `cmake --install build --prefix ~/.local` donne la même chose, mais les programmes ont alors besoin de ce LLVM. `tools/package.sh` fait l'archive, dans un conteneur Ubuntu 22.04.

## Construire et tester

Il faut LLVM 23 et les bibliothèques Clang de la même version, CMake et Ninja. Sur Debian ou Ubuntu, avec le dépôt [apt.llvm.org](https://apt.llvm.org) :

```bash
sudo apt-get install clang-23 llvm-23-dev llvm-23-tools clang-format-23 \
  libclang-23-dev libclang-cpp23-dev libclang-common-23-dev libomp-23-dev \
  ninja-build cmake gfortran
```

Les trois paquets `libclang-*` servent à `import c` ; `libomp-23-dev` à `-fthreads` (sans lui `sverdc` se compile, mais un programme à threads ne se lie pas) ; `llvm-23-tools` donne `lit` et `FileCheck` pour les tests.

```bash
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang++-23
cmake --build build
cmake --build build --target check-sverd     # lit + FileCheck
```

[![Rapport de tests](https://raw.githubusercontent.com/comuafr/sverd/ci-report/tests.svg)](https://github.com/comuafr/sverd/tree/ci-report#readme)

Ce tableau est celui du dernier commit de `main` : l'intégration continue (`.github/workflows/ci.yml`) compile `sverdc`, lance toute la suite et publie le rapport (`test/report.py`) sur la branche `ci-report`, avec la sortie de chaque test en échec.

Les tests sont dans `test/` : un dossier par étage du compilateur, et `test/torture/`, une suite à la manière de `gcc.c-torture` (petits programmes qui se vérifient eux-mêmes, compilés avec sept jeux d'options, et programmes invalides qui doivent être refusés proprement).

## Utiliser

```bash
sverdc hello.sverd -o hello                  # compile et lie (-O2 par défaut)
sverdc -O0 hello.sverd -o hello              # avec les contrôles debug (bornes, overflow)
sverdc --emit-hir hello.sverd                # HIR
sverdc --emit-llvm -O0 hello.sverd           # LLVM IR tel qu'émis
sverdc --help
```

```
extern "C" { fn printf(fmt: *u8, ...) -> i32; }

fn axpy(a: f64, x: &[1024]f64, y: &mut [1024]f64) {
    for i in 0..1024 {
        y[i] += a * x[i];
    }
}

fn main() -> i32 {
    let x: [1024]f64 = [1.0; 1024];
    let mut y: [1024]f64 = [2.0; 1024];
    axpy(0.5, &x, &mut y);
    unsafe { printf("%g\n", y[0]); }
    return 0;
}
```

## Licence

[Apache-2.0 avec exception LLVM](LICENSE) (`Apache-2.0 WITH LLVM-exception`), la licence du projet LLVM. Copyright 2026 Portalez Régis.
