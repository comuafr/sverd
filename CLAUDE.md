# Sverd

## Gel du cadrage (issue #17)

Le projet est en cadrage : six semaines pour décider s'il continue, se réoriente ou se met en veille. Jusqu'à la décision :

- Chaque changement se rattache à une des 14 lignes des chantiers de l'issue #17 (A1 à A6, B1 à B3, C1 à C4, D1), que la pull request nomme. Ce qui ne s'y rattache pas attend la décision.
- Gelés, corrections de bugs seulement : la syntaxe et la sémantique du langage, la bibliothèque hors numérique (io, collections, net, db, postgres, sqlite, process), les outils d'édition (M9), les passes d'optimisation (aucune nouvelle ; `-ftile` reste expérimental).
- Aucune décision après D111 sans l'accord écrit de l'auteur avant le code : la proposition est écrite, l'auteur l'approuve, puis le code suit.
- Un « is not supported yet » ne se lève que si le portage de la mini-application le demande ; chaque levée est consignée.
- Une optimisation activée par défaut a un temps mesuré dans `bench/results`, selon `bench/PROTOCOLE.md` ; sans mesure, elle reste derrière une option.
- Chaque pull request dit ce qu'un humain a relu.
- Hors cadrage jusqu'à la décision : GPU (M8), MLIR, gestionnaire de paquets, runtime Windows.

Langage HPC sur LLVM. `docs/PLAN.md` (v0.4) est la source de vérité pour la spécification et la roadmap : le lire avant toute implémentation. `docs/ARCHITECTURE.md` dit comment le compilateur la met en œuvre. État des jalons dans `README.md`.

## Commandes

```bash
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang++-23   # une fois
cmake --build build                                            # compilateur : build/sverdc
cmake --build build --target check-sverd                       # tous les tests
lit-23 -v test/sema/types.sverd                                # un seul test
lit-23 -q test/torture                                         # la suite de torture seule
clang-format-23 -i <fichiers>                                  # avant de committer du C++
bench/run.py                                                   # suite de performance M-1, et le code de sverdc (variante S)
test/sanitize.py                                               # les programmes de torture/execute, runtime sous ASan et UBSan
test/guide.py                                                  # les programmes du guide (docs/guide), comparés à ses pages
lit-23 -v examples                                             # les exemples, chacun contre ses références C, C++ et Fortran
```

L'intégration continue (`.github/workflows/ci.yml`) fait la même chose à chaque push sur `main` : compilation, `clang-format --dry-run`, toute la suite, puis `test/report.py` publie le rapport sur la branche `ci-report`, que le `README.md` affiche. `include/sverd/Lex/Token.h` est exclu du contrôle de format.

Les outils LLVM portent le suffixe `-23` sur cette machine. L'API de LLVM 23 diffère par endroits des versions plus anciennes (`BasicBlock::hasTerminator`, `Triple` au lieu de chaînes, `BranchInst` déprécié) : vérifier dans `/usr/lib/llvm-23/include` plutôt que de mémoire.

## Architecture

Pipeline : `Lex` → `Parse` (AST) → `Sema` (annote l'AST : types, déclarations résolues) → `Lower` (AST vers HIR, puis monomorphisation) → `HIR` (élaboration : moves et `drop` ; puis vérificateur) → `CodeGen` (HIR vers LLVM IR) → `Driver`. En-têtes dans `include/sverd/<Lib>/`, sources dans `lib/<Lib>/`.

Le détail est dans `docs/ARCHITECTURE.md`, une partie par phase ou sujet (analyse sémantique, constructions du langage, HIR et ses passes, CodeGen et LLVM, modules, bibliothèque, outils, tests) : lire la partie concernée avant de modifier le code, et la tenir à jour dans le même commit que le code.

## Ce qui change ensemble

- Une construction du plan pas encore implémentée est refusée avec « is not supported yet », jamais acceptée en silence.
- Toute fonctionnalité arrive avec ses tests. Un test `--emit-llvm -O0` qui ne porte pas sur les contrôles debug passe `-fno-checks`.
- Un changement du langage, de la bibliothèque, d'une option ou du texte d'une erreur que le guide montre se reporte dans `docs/guide` (`test/guide.py --update`, relu avant le commit).
- Une fonction locale de `Sema` qui sert à plusieurs fichiers va dans `lib/Sema/SemaInternal.h`, en `inline`.
- Une règle qui change ce qu'un autre module peut appeler se reporte dans `markExported`.
- Une phase d'analyse ajoutée à `compile` s'ajoute à `checkFile`. Pour le serveur de langage : une nouvelle recherche de nom dans `Sema` a son appel dans `lib/Sema/Complete.cpp` et sa situation dans `test/lsp/Inputs/complete.txt` ; un nouveau nœud qui nomme quelque chose a sa ligne dans `noteUse` et sa situation dans `test/lsp/Inputs/navigate.txt` ; un nouveau niveau d'expression passe par `Parser::spanned` ; une nouvelle sorte de déclaration s'ajoute à `tools/sverd-lsp/Symbols.cpp`.
- Un nouveau mot-clé va dans `editors/tree-sitter-sverd/grammar.js` (puis `tree-sitter generate --abi 14`), `editors/vim/syntax/sverd.vim`, `editors/vscode/syntaxes/sverd.tmLanguage.json`, `editors/tree-sitter-sverd/queries/highlights.scm` et `editors/emacs/sverd-ts-mode.el` (`editors/check.py` contrôle leur accord).
- Une nouvelle fonction de la bibliothèque a son commentaire `///`, avec une ligne ``- `nom`: ...`` par argument. Un nouveau module de la bibliothèque s'ajoute à `test/lsp/arguments.sverd` et à `test/modules/library-together.sverd`, a ses épreuves `test/torture/execute/lib-*.sverd`, n'exporte aucun nom de type d'un autre module ; aucun test ne porte le nom d'un module de la bibliothèque, aucune fonction du prélude ne s'appelle `count`.
- `std/linalg.sverd` est écrit par `tools/gen_linalg.py` : on change le générateur. Une fonction mathématique est une ligne de `lib/Driver/Math.inc`, et un cas d'`evalMath` si elle est `const`.
- Un fichier lu à l'exécution a sa règle `install` dans `CMakeLists.txt`, sa recherche et son épreuve dans `test/install.sh`.
- Se changent ensemble : `IoErrorKind` et `sverd_io_error_kind` ; les attributs LLVM des déclarations du runtime et son code ; `JamScan` et `da-disable-delinearization-checks`.
- Un temps qui sert une conclusion suit `bench/PROTOCOLE.md` ; sinon, les performances se comparent en lisant l'assembleur (`bench/rajaperf/README.md`).

## Conventions

- Spécification et documentation en français ; identifiants, messages d'erreur et code en anglais.
- Compilateur en C++ style LLVM (CMake, `clang-format` style LLVM), arborescence cible en §6.1 du plan.
- Noms : extension `.sverd`, compilateur `sverdc`, préfixe de symboles `sverd_`, préfixe de mangling `_Sv`.
- Tests : `lit` + `FileCheck` (§10 du plan).

## Statuts des décisions

Dans le plan, DÉCIDÉ et DÉCIDÉ (Fortran) sont tranchés : ne pas les rediscuter. PROPOSITION est modifiable avec l'auteur. OUVERT (§13) est à faire trancher par l'auteur, pas à décider seul. Dans le doute entre deux sémantiques, celle de Fortran l'emporte (§1.1).

Ce qui peut être en bibliothèque y est, le reste dans le langage (D98) : avant une construction nouvelle, montrer qu'une bibliothèque ne suffit pas.

Une décision prise en cours de route se reporte dans `docs/PLAN.md` : sa ligne dans la table §2, et son point dans le §13 tant que l'auteur ne l'a pas tranchée ; tranché, le point passe dans `docs/JOURNAL.md` sous le même numéro.

## Ordre de travail

M-1 (expérience oracle, dépôt `bench/`) précède M0. Chaque jalon a des critères d'acceptation vérifiables en §9 : un jalon n'est terminé que lorsqu'ils passent.

## Règles de l'auteur

- Commits et pull requests : ne jamais ajouter de ligne `Co-Authored-By` ni aucune autre mention d'attribution à Claude.
- `CHANGELOG.md` : à chaque tour, ajouter une entrée « Demandé / Fait / Écarts » qui confronte ce que l'auteur a demandé à ce qui a été réellement fait. L'entrée fait partie du même commit que le travail du tour.
