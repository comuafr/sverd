# Sverd

Langage HPC sur LLVM. `docs/PLAN.md` (v0.3) est la source de vérité pour la spécification, l'architecture et la roadmap : le lire avant toute implémentation. État des jalons dans `README.md`.

## Commandes

```bash
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang++-23   # une fois
cmake --build build                                            # compilateur : build/sverdc
cmake --build build --target check-sverd                       # tous les tests
lit-23 -v test/sema/types.sverd                                # un seul test
clang-format-23 -i <fichiers>                                  # avant de committer du C++
bench/run.py                                                   # suite de performance M-1, et le code de sverdc (variante S)
```

Les outils LLVM portent le suffixe `-23` sur cette machine. L'API de LLVM 23 diffère par endroits des versions plus anciennes (`BasicBlock::hasTerminator`, `Triple` au lieu de chaînes, `BranchInst` déprécié) : vérifier dans `/usr/lib/llvm-23/include` plutôt que de mémoire.

## Architecture

Pipeline : `Lex` → `Parse` (AST) → `Sema` (annote l'AST : types, déclarations résolues) → `Lower` (AST vers HIR, puis monomorphisation) → `HIR` (élaboration : moves et `drop` ; puis vérificateur) → `CodeGen` (HIR vers LLVM IR) → `Driver`. En-têtes dans `include/sverd/<Lib>/`, sources dans `lib/<Lib>/`.

- Une construction du plan pas encore implémentée doit être refusée avec « is not supported yet », jamais acceptée en silence.
- Tout nœud (AST, HIR, type) est alloué par `ASTContext::make` ; les types sont uniqués et se comparent par pointeur.
- Les contrôles debug (bornes, overflow, division) sont des nœuds du HIR, actifs à `-O0` ou avec `-fchecks`. Un test `--emit-llvm -O0` qui ne porte pas sur eux passe `-fno-checks`.
- `Array<T, R>` et `View<T, R>` sont des types du compilateur (`DescriptorType` : un pointeur suivi d'`isize`), pas des génériques ; les garde-fous statiques de §3.4 (racines des références et des vues, règles 1 à 3) sont dans l'élaboration du HIR (`lib/HIR/Elaborate.cpp`), avec les moves. `View::<T, R>::from_raw(p, n)` (`ViewFromRawExpr`) fait une vue sans racine, dans `unsafe`, avec un contrôle debug (`Checked`).
- L'évaluation à la compilation (§3.10) est un interpréteur sur HIR (`lib/HIR/ConstEval.cpp`). `Sema` l'appelle pour chaque expression constante (`evalConst`), après avoir abaissé l'expression et, à la demande, les `const fn` qu'elle appelle (`ConstLowering`). Le lowering du module remplace ensuite chaque constante par sa valeur.
- Génériques (§3.9) : `Sema` vérifie le corps d'un générique une fois, avec des `TypeParamType` (un par déclaration) dont les contraintes `fn(...)` sont dans `ConstraintEnv` et la contrainte `Copy` sur le type lui-même (`isCopy`, que lit `Type::isMoveOnly`), et note sur chaque appel les arguments de type. Un concept déclaré est un `ConceptDecl` ; `where T: Numeric` donne à `T` un *slot* par exigence (`Sema::bindConcept` : un `FunctionDecl` sans corps, typé sur `T`, que le corps appelle comme une fonction), et `Sema::satisfies` cherche à l'appel les témoins d'un type, d'abord dans son `impl Concept<X> for X` (`ConceptImplDecl`, dont les fonctions ne sont candidates d'aucun appel), puis structurellement ; `Clone` est un `ConceptDecl` fabriqué par `Sema`, dont le témoin peut être la copie ou `ArrayCloneExpr` (`Witness::K`), gardés dans `ASTContext::Witnesses` ; la monomorphisation remplace l'appel d'un slot par celui du témoin ou par l'opérateur du langage (`Cloner::witnessCall`). Un type associé (`T::Real`) est un `AssocType` (paramètre, concept qui le déclare, rang) ; `ASTContext::substitute` le remplace par le type que l'`impl` a donné (`ASTContext::AssocTypes`, rempli par `Sema::declareConceptImpls`), ou par le même type associé d'un autre paramètre ; les contraintes d'un type associé (`type Real: Numeric;`) lui donnent ses propres slots (`Sema::makeSlots`, `SlotSelf` est alors l'`AssocType`). Entre plusieurs génériques viables, `Sema::resolveCall` prend le plus contraint (`constraintFacts` : ce que les contraintes disent des types liés ; §3.7), et ce choix reste celui de toutes les instances. Une condition de `where` (`N > 0`) est abaissée une fois en fonction HIR (`WherePredicate::CondFn`) et calculée à chaque appel par l'interpréteur, qui reçoit les valeurs des paramètres. Une instance de struct générique est un `StructDecl` à part entière, créé par `ASTContext::getStructInstance`. Un paramètre de valeur (`N: isize`) est un `TypeParamType` marqué `isValueParam` ; les valeurs en position d'argument générique ou de taille de tableau sont des `Type` (`ConstIntType`, `ConstExprType` pour `M * N`, `Type::isValue`), ce qui les fait passer par les mêmes `TypeMap`, `substitute` et `unify` que les types. Dans le HIR générique, `N` est un `ParamValueExpr`, littéral dans chaque instance. Le HIR a deux états : générique à la sortie du lowering, concret après `monomorphize` (`lib/Lower/Monomorphize.cpp`), qui élabore d'abord une copie des génériques pour les erreurs à la définition, puis crée les instances. L'élaboration du module, le vérificateur, l'interpréteur et CodeGen ne voient que le concret.
- Enums (§3.12) : un seul `EnumType`. Sans charge, c'est un scalaire (`Type::isEnum`, `i32`, `EnumLitExpr`) ; dès qu'une variante porte des valeurs, c'est un agrégat (`Type::isSum`, `{ i8, [K x iN] }`, `EnumMakeExpr`), toujours en mémoire. `Shape::Circle(x)` est un `CallExpr` que `Sema::checkVariant` marque (`VariantOf`). La destruction lit l'étiquette (`emitDrop`). `match` (`MatchStmt`, `Sema::checkMatch` : motifs, exhaustivité, mode de liaison) n'existe pas dans le HIR : `lowerMatch` en fait une chaîne de `if` sur `EnumTagExpr`, avec les charges lues par `EnumPayloadExpr` (une place, comme un champ) ; quand un nom prend une valeur move-only, le sujet est déplacé dans un temporaire que `EnumUnpackStmt` démonte.
- Un enum générique s'instancie comme un struct (`ASTContext::getEnumInstance`, `EnumDecl::GenericOf`) ; `Sema::variantEnum` trouve l'instance d'une variante (chemin écrit, type attendu, puis déduction). Le prélude (`PreludeSource` dans `lib/Driver/Driver.cpp` : `Option`, `Result`, leurs fonctions) est un second tampon du `SourceManager`, dont les `SourceLoc` commencent à `PreludeBase` (`SourceLoc::isPrelude`) ; ses déclarations sont analysées avant celles du fichier, et `--emit-ast` les omet. `Option<&T>` (`Type::isOptionRef`) est un scalaire : un pointeur, nul pour `None`.
- `try e` (`TryExpr`, `Sema::checkTry`) n'existe pas dans le HIR : `lowerTry` met avant l'instruction courante (`Lowering::Ahead`, vidé par `lowerInto`) un temporaire, le test de son étiquette et un `return` ordinaire, auquel l'élaboration ajoute les destructions. `Sema::tryOrder` refuse un `try` qu'une expression à effet précède dans son instruction (`TryScope`).
- `reduce(op: v) for ...` (§3.13) : `ForStmt::Reductions`. `Sema` tient les variables des boucles en cours (`ReduceVars`), n'accepte leur nom que dans leur mise à jour (`checkReduceUpdate`, `ReduceUses`) et marque celle-ci (`AssignExpr::Reduce`, puis `hir::AssignStmt::Reduce`) ; CodeGen donne `reassoc nsz` à cette seule opération (`emitAssign`), `nsz` à son `minnum` ou `maxnum`. La boucle du HIR ne porte rien. `bench/run.py` mesure le code de `sverdc` (variante S) ; sa table `SVERD_GAPS` liste ce qui manque encore.
- Affectation de tableaux (§3.6, D19) : `Sema::checkArrayAssign` vérifie le membre droit avec `Sema::Elementwise` actif, où un tableau du bon rang compte pour un de ses éléments (`Expr::Elementwise`, son `Ty` reste celui du tableau), (toute affectation dont le membre gauche est un `DescriptorType` y passe, `c = b` compris, sauf un `Array` qui reçoit le résultat d'un appel, D33, et sauf `v => w`, `AssignExpr::Rebind`, qui réaffecte la vue elle-même, D36), puis `planArrayAssign` choisit le parcours (`AssignExpr::Array` : dans l'ordre, à rebours le long de `ArrayDim`, ou temporaire) en comparant les sections à la syntaxe. Rien dans le HIR : `lowerArrayAssign` écrit le nid de `for`, les opérandes dans des temporaires avant lui.
- `parallel for` (§3.13) : `ForStmt::IsParallel`, puis `hir::ForStmt::Parallel` sur chaque boucle du nid. `Sema` tient une pile `ParallelFrames` (variables déclarées dans le corps, variables du `reduce`, profondeur de boucle) : `checkParallelWrite` refuse d'écrire ou d'emprunter en `&mut` une variable de dehors, et `break`, `return`, `try` y sont refusés. CodeGen (`emitFor`) marque après coup les `load`, `store` et appels du corps d'un `llvm.access.group`, que la boucle cite dans `llvm.loop.parallel_accesses`. Pas de threads avant M7.
- `[[pure]]` (§3.16, §7) : `hir::analyzeEffects` (`lib/HIR/Effects.cpp`) tourne après l'élaboration, sur le HIR concret. Elle refuse ce qu'une fonction pure ne peut pas faire (`Function::IsPure`, qu'une lambda hérite de sa fonction dans `Sema`), et calcule pour chaque fonction ses `Effects` (`Function::Fx` : panic, écriture, lecture, retour), contrôles debug et appelés compris. CodeGen n'émet `memory(...)`, `nosync nofree` et `willreturn` que d'après `Fx`, et pour les seules fonctions pures. Ses erreurs sont de la famille de l'élaboration.
- Le runtime (`runtime/sverd_rt.c`, `libsverd_rt.a` à côté de `sverdc`) est lié à chaque exécutable. Les attributs LLVM de ses déclarations (`readonly captures(none)` sur les extents) sont une promesse sur son code : les deux se changent ensemble.
- Les erreurs de move et de garde-fous (§3.4) viennent de l'élaboration, qui ne tourne que si `Sema` n'a rien signalé : un test `--verify` ne mélange pas les deux familles d'erreurs.
- Tests : `test/parse` (`--emit-ast`), `test/sema` (`--verify` avec commentaires `// expected-error {{...}}`), `test/hir` (`--emit-hir`), `test/codegen` (`--emit-llvm`), `test/exec` (compile et exécute). Toute fonctionnalité arrive avec ses tests.

## Conventions

- Spécification et documentation en français ; identifiants, messages d'erreur et code en anglais.
- Compilateur en C++ style LLVM (CMake, `clang-format` style LLVM), arborescence cible en §6.1 du plan.
- Noms : extension `.sverd`, compilateur `sverdc`, préfixe de symboles `sverd_`, préfixe de mangling `_Sv`.
- Tests : `lit` + `FileCheck` (§10 du plan).

## Statuts des décisions

Dans le plan, DÉCIDÉ et DÉCIDÉ (Fortran) sont tranchés : ne pas les rediscuter. PROPOSITION est modifiable avec l'auteur. OUVERT (§13) est à faire trancher par l'auteur, pas à décider seul. Dans le doute entre deux sémantiques, celle de Fortran l'emporte (§1.1).

Une décision prise en cours de route se reporte dans `docs/PLAN.md` (table §2 et §13).

## Ordre de travail

M-1 (expérience oracle, dépôt `bench/`) précède M0. Chaque jalon a des critères d'acceptation vérifiables en §9 : un jalon n'est terminé que lorsqu'ils passent.

## Règles de l'auteur

- Commits et pull requests : ne jamais ajouter de ligne `Co-Authored-By` ni aucune autre mention d'attribution à Claude.
- `CHANGELOG.md` : à chaque tour, ajouter une entrée « Demandé / Fait / Écarts » qui confronte ce que l'auteur a demandé à ce qui a été réellement fait. L'entrée fait partie du même commit que le travail du tour.
