# Architecture de `sverdc`

Ce document décrit comment le compilateur est construit : où chaque construction du langage est traitée, quelles structures la portent d'une phase à l'autre, et ce qui doit changer ensemble. La spécification est dans [PLAN.md](PLAN.md) ; ce document dit comment elle est mise en œuvre et renvoie à ses sections (§) et à ses décisions (D).

Les noms entre accents graves sont ceux du code : un nom qualifié (`Sema::checkCall`) se cherche tel quel dans `lib/` et `include/`.

## Sommaire

- [Vue d'ensemble](#vue-densemble)
- [Analyse sémantique](#analyse-sémantique)
- [Constructions du langage, de `Sema` au HIR](#constructions-du-langage-de-sema-au-hir)
- [HIR et ses passes](#hir-et-ses-passes)
- [CodeGen, LLVM et runtime](#codegen-llvm-et-runtime)
- [Modules et autres langages](#modules-et-autres-langages)
- [Bibliothèque](#bibliothèque)
- [Outils, guide et installation](#outils-guide-et-installation)
- [Tests](#tests)

## Vue d'ensemble

Pipeline : `Lex` → `Parse` (AST) → `Sema` (annote l'AST : types, déclarations résolues) → `Lower` (AST vers HIR, puis monomorphisation) → `HIR` (élaboration : moves et `drop` ; puis vérificateur) → `CodeGen` (HIR vers LLVM IR) → `Driver`. En-têtes dans `include/sverd/<Lib>/`, sources dans `lib/<Lib>/`.

### Découpage de `Sema`

`Sema` est découpé par thème en fichiers de moins de 1 000 lignes (`lib/Sema/Sema*.cpp`, le bandeau de chacun dit ce qu'il contient) ; une fonction locale qui sert à plusieurs d'entre eux va dans `lib/Sema/SemaInternal.h`, en `inline`.

### Ce qui n'est pas encore implémenté

Une construction du plan pas encore implémentée doit être refusée avec « is not supported yet », jamais acceptée en silence.

### Allocation des nœuds et des types

Tout nœud (AST, HIR, type) est alloué par `ASTContext::make` ; les types sont uniqués et se comparent par pointeur.

## Analyse sémantique

### Génériques et concepts (§3.9)

Génériques (§3.9) : `Sema` vérifie le corps d'un générique une fois, avec des `TypeParamType` (un par déclaration) dont les contraintes `fn(...)` sont dans `ConstraintEnv` et la contrainte `Copy` sur le type lui-même (`isCopy`, que lit `Type::isMoveOnly`), et note sur chaque appel les arguments de type.

Un concept déclaré est un `ConceptDecl` ; `where T: Numeric` donne à `T` un *slot* par exigence (`Sema::bindConcept` : un `FunctionDecl` sans corps, typé sur `T`, que le corps appelle comme une fonction), et `Sema::satisfies` cherche à l'appel les témoins d'un type, d'abord dans son `impl Concept<X> for X` (`ConceptImplDecl`, dont les fonctions ne sont candidates d'aucun appel), puis structurellement ; un concept à plusieurs paramètres (D67, `concept Mul<T, Rhs>`) n'est jamais lié tel quel : `M: Mul<V>` et `impl Mul<Mat, Vec> for Mat` nomment une instance à un paramètre (`ASTContext::getConceptInstance`, `ConceptDecl::GenericOf` et `TypeArgs`, faite par `Sema::conceptNamed`), dont les exigences ont les arguments à la place des autres paramètres et qui sert de clé partout comme un concept ordinaire (témoins, types associés, slots) ; ses arguments peuvent être des paramètres du générique autour, et `ASTContext::substituteConcept` en fait l'instance concrète (dans `substitute` pour un `AssocType`, dans la surcharge de `Sema::satisfies` qui prend une `TypeMap`, dans `Cloner::witnessCall`) ; les `impl` génériques sont rangés sous le concept d'origine (`ASTContext::conceptKey`) et trouvés par le type et les arguments ensemble (`matchImpl`, `implsOverlap`) ; un `impl` générique (`impl<T> C<S<T>> for S<T>`, D52) a ses propres paramètres (`ConceptImplDecl::Generics`, ceux de chaque fonction étant des copies), est rangé par struct ou enum générique, ou sous une clé pour tous les tableaux et une pour tous les pointeurs (`ASTContext::GenericImpls`, clé donnée par `ASTContext::implKey`), une pour tous les types de fonction, ou sous le type lui-même quand ses paramètres ne sont que dans les arguments du concept (`impl<V> Mul<Mat, V> for Mat`), plusieurs par clé quand leurs motifs ne se recouvrent pas (`ASTContext::patternsOverlap` ; une taille calculée `[N + 1]T` est résolue par `ASTContext::matchValue`, qui fabrique le nombre dans `ASTContext::Active`), celui d'un type étant trouvé par `ASTContext::genericImplFor` (`matchPattern`) ; `impl<T> C<T> for T` (D59) est rangé sous la clé nulle, seul `impl` de son concept, et `satisfies` l'applique aussi à un paramètre de type (`Sema::Satisfying` arrête deux tels `impl` qui se demandent l'un l'autre), et `satisfies` l'applique à une instance en vérifiant son `where` sur les arguments, le témoin portant alors les arguments de l'instance à créer (`Witness::TypeArgs`, que `Cloner::witnessCall` résout) ; pour un type qui dépend d'un paramètre (`Pair<U>`), `satisfies` ne vérifie que ce `where` et ne fait pas de témoins : `ASTContext::witnessesOf` les fabrique à la monomorphisation depuis `ASTContext::GenericImpls`, avec les types associés ; le `where` d'un `impl` est recopié par le parseur dans celui de chaque fonction (relu depuis ses jetons pour chacune quand il porte une condition sur une valeur, dont l'expression ne se partage pas), et `satisfies` calcule les conditions d'un `impl` générique de concept pour l'instance (`preparePredicates(ConceptImplDecl *)`), ou les cherche dans la clause autour sans garder l'échec ; une exigence générique (D60) donne au slot ses propres paramètres (`makeSlots`), avec les contraintes de sa clause `where` (liées aux paramètres de l'exigence à la déclaration du concept, recopiées sur ceux du slot ; `Sema::asksNoMore` dit si un témoin n'en demande pas plus), une fonction générique de même forme la satisfait (`Meets` dans `satisfies`, et l'appariement de `declareConceptImpls`), et `witnessCall` ajoute les arguments de l'appel à ceux de l'`impl` ; une exigence s'appelle aussi sur un type qui n'est pas un paramètre (D66) : `Sema::slotFor` fait à la demande un slot dont `SlotSelf` est ce type, concret ou fait de paramètres (`requirementsFor` pour `total(&v)`, qui vérifie d'avance les seuls arguments sans type attendu, et d'un concept à plusieurs paramètres déduit l'instance des arguments ; `receiverRequirements` pour `m.mul(&v)`, `associatedFor` pour `X::zero()`), que `Cloner::witnessCall` résout comme les autres ; `FunctionDecl::TakesSelf` dit si une exigence prend le type du concept (sinon elle s'appelle `T::nom`), et celle d'un type associé `T::Real::nom` (un `PathExpr` dont `QualRepr` est le type associé, `slotsNamed` avec ce type pour `Self`) ; une fonction générique satisfait aussi une exigence (D61 : `satisfies` l'unifie à la signature demandée et vérifie son `where`), y compris pour un type qui dépend d'un paramètre, dont les témoins sont cherchés à la monomorphisation par `ASTContext::FindWitnesses`, que `Sema` installe à la fin de `check` (le pilote garde `Sema` en vie jusque-là) ; `Clone` est un `ConceptDecl` fabriqué par `Sema`, dont le témoin peut être la copie ou `ArrayCloneExpr` (`Witness::K`), gardés dans `ASTContext::Witnesses` ; la monomorphisation remplace l'appel d'un slot par celui du témoin ou par l'opérateur du langage (`Cloner::witnessCall`).

Un type associé (`T::Real`) est un `AssocType` (base, concept qui le déclare, rang), dont la base est un paramètre ou un autre type associé (`T::Real::Real`, `AssocType::getRoot` pour le paramètre ; `TypeRepr::Inner` pour l'écriture), les slots d'un tel type étant faits quand il apparaît (`Sema::ensureAssocSlots`, appelé par `check` et `resolveAssoc`) ; `ASTContext::substitute` le remplace par le type que l'`impl` a donné (`ASTContext::AssocTypes`, rempli par `Sema::declareConceptImpls`), ou par le même type associé d'un autre paramètre ; celui d'un type qui n'est pas un paramètre (`f64::Real`, `Sema::resolveAssocOf`) est résolu sur place, par `ASTContext::AssocTypes` une fois les `impl` déclarés (`Sema::ImplTypesKnown`), avant cela en lisant les `impl` non génériques du programme ; les contraintes d'un type associé (`type Real: Numeric;`) lui donnent ses propres slots (`Sema::makeSlots`, `SlotSelf` est alors l'`AssocType`).

Une lambda dans une fonction générique a pour fermeture un struct générique sur les paramètres de la fonction (`Sema::checkLambda` : `StructDecl::Generics` et `TypeArgs` de la fermeture, `FunctionDecl::Generics` de la lambda), dont `substitute` fait une instance par instance de la fonction (`ClosureOf` recopié par `getStructInstance`) ; le corps est une fonction HIR générique, que `Cloner::callValue` et l'appel direct instancient avec les arguments de la fermeture.

Une fonction générique utilisée comme valeur (`id::<i32>`, ou `id` devant un type de fonction attendu) passe par `Sema::deduce` en mode `AsValue` ; ses arguments sont sur le nœud (`FnTypeArgs`) puis sur `hir::FnAddrExpr::TypeArgs`, et la monomorphisation fait l'instance.

Un opérateur générique (D64) est choisi par `Sema::checkOperator` après les opérateurs non génériques : il unifie les paramètres aux opérandes et note les arguments de type sur le nœud (`OpTypeArgs`, à côté d'`OpTarget`), que le lowering passe à `lowerCallTo`. Ses conditions sur des valeurs sont calculées par `checkPredicates`, comme à un appel.

Entre plusieurs génériques viables, `Sema::resolveCall` prend le plus contraint (`constraintFacts` : ce que les contraintes disent des types liés ; §3.7), et ce choix reste celui de toutes les instances.

`sizeof(T)` et `is_copy<T>` (D53) sont un `TypeQueryExpr` : un littéral dès que le type est connu (au lowering, sinon à la monomorphisation ou dans l'interpréteur, `hir::TypeQueryExpr`), la taille venant d'`ASTContext::layoutOf`, que CodeGen confronte à LLVM pour chaque struct et enum (`checkLayout`) ; une condition de `where` qui en contient est marquée `WherePredicate::OnTypes`.

Une condition de `where` (`N > 0`) est abaissée une fois en fonction HIR (`WherePredicate::CondFn`) et calculée à chaque appel par l'interpréteur, qui reçoit les valeurs des paramètres. Une instance de struct générique est un `StructDecl` à part entière, créé par `ASTContext::getStructInstance`.

Le destructeur d'un struct générique (D63, `fn drop<T>(x: &mut Box<T>)`) est rangé sur le générique (`StructDecl::Drop`, `hir::Module::GenericDestructors`) ; la monomorphisation en fait une instance par instance concrète du struct et la met dans `hir::Module::Destructors`. Une condition de sa clause `where` doit être une de celles du struct (`Sema::checkDestructorWheres`, après les déclarations).

Les fonctions d'un `impl<T> S<T>` ou `impl<T> E<T>` sont rangées par générique (`Sema::GenericImplFunctions`, clé `genericOf`). Struct et enum ont une base commune, `TypeDecl` (paramètres, `where`, `kind()`), et le `where` d'un enum suit celui d'un struct.

Le `where` d'un struct (D51) lie ses concepts à ses paramètres (`Sema::declareStructWheres`) ; `Sema::checkInstanceWhere` le vérifie à chaque instance écrite ou déduite (remis à la fin des déclarations pour celles des signatures et des champs, `PendingInstances`), un champ d'un type associé (`r: T::Real`, `TypeDecl::LateFields`) n'est résolu qu'après ce lien, et les instances d'un tel générique ne reçoivent leurs champs qu'après `declareConceptImpls` (`Sema::completeLateFields`), et les fonctions de l'`impl` du struct en reçoivent les contraintes à leur déclaration (`declareFunctions`) et les conditions par `Sema::predicateStated`.

Le rang d'un `DescriptorType` peut être un paramètre de valeur ou une valeur calculée d'eux (D68, `View<T, R>`, `View<T, (N + 1)>` par `Sema::sizeValue` : `getRankParam`, le rang valant alors 0 ; `split_at` y marque `CallExpr::SplitLast` puis `hir::SplitExpr::LastDim`, que le `Cloner` remplace par la dernière dimension de l'instance ; `ASTContext::getViewOf`, `getHeapArrayOf`, `rankValue`) : `Sema` refuse d'indexer un tel type, et le HIR générique porte le nid de boucles sous forme d'une seule boucle marquée (`hir::ForStmt::NestRank`, avec `ElementExpr::NestIndices`, `ExtentExpr::NestDim` et `BlockStmt::PerDim` pour ce qui se répète par dimension), que le `Cloner` développe en nid quand le rang est connu (`nest`) ; `lowerArrayAssign` et `lowerElementsFor` (`for x in v`, D69, `ForStmt::Iter::Elements`) écrivent cette forme ou le nid directement.

Un `break` d'une telle boucle (`ForStmt::BreaksOut`) met à vrai une variable que chaque boucle autour de la plus interne relit (`Lowering::BreakStops`, et `hir::ForStmt::NestStop` pour que le `Cloner` l'écrive dans le nid d'un rang paramètre).

Les tailles de `Array::new` et de `View::from_raw` sont une valeur par dimension, ou un seul `[R]isize` (D101, `InArray` dans `checkArrayNew` ; `hir::ArrayNewExpr::Extents` et `ViewFromRawExpr::Extents` ont alors un seul élément, que `emitExtents` déballe) ; `extents(v)` et `Array::like` sont dans `Std.inc`, celle-ci dans un `impl<T, R: isize> Array<T, R>` que seul le prélude peut écrire (`Sema::genericOf`, `ofLibraryArray`).

`std::drop` (D102) y est aussi, rangée à part (`Sema::StdOnly`) parce que le nom seul est celui des destructeurs. `std::` (D104) est un module que tout fichier importe (`Sema::StdModule`, que rend `importedModule`) : son jeu de noms est le prélude (`seedStd`, `seedStdFunctions`), et `exportedBy` dit ce qu'un module donne, à utiliser partout où l'on lit les exports d'un module.

`match R { 2 => ... }` sur un paramètre de valeur (D79, `MatchStmt::OnParam`, `Arm::Refines`) : `Sema` vérifie le bras d'un littéral avec `Sema::Refined` (le paramètre remplacé par le nombre dans tout type lu : résultat de `check`, `resolveType`, `sizeValue`, type de retour), le lowering marque le `hir::IfStmt` du bras (`OnParam`, `Value`), dont le HIR générique n'est donc typé qu'une fois le paramètre connu, et le `Cloner` ne recopie que la branche de l'instance.

Un paramètre de valeur (`N: isize`) est un `TypeParamType` marqué `isValueParam` ; les valeurs en position d'argument générique ou de taille de tableau sont des `Type` (`ConstIntType`, `ConstExprType` pour `M * N`, `Type::isValue`), ce qui les fait passer par les mêmes `TypeMap`, `substitute` et `unify` que les types. Dans le HIR générique, `N` est un `ParamValueExpr`, littéral dans chaque instance.

Le HIR a deux états : générique à la sortie du lowering, concret après `monomorphize` (`lib/Lower/Monomorphize.cpp`), qui élabore d'abord une copie des génériques pour les erreurs à la définition, puis crée les instances. L'élaboration du module, le vérificateur, l'interpréteur et CodeGen ne voient que le concret.

## Constructions du langage, de `Sema` au HIR

### Tableaux, vues et garde-fous (§3.4, §3.6)

`Array<T, R>` et `View<T, R>` sont des types du compilateur (`DescriptorType` : un pointeur suivi d'`isize`), pas des génériques ; les garde-fous statiques de §3.4 (racines des références et des vues, règles 1 à 3) sont dans l'élaboration du HIR (`lib/HIR/Elaborate.cpp`), avec les moves. `View::<T, R>::from_raw(p, n)` (`ViewFromRawExpr`) fait une vue sans racine, dans `unsafe`, avec un contrôle debug (`Checked`). Une valeur ne garde pas de vue sur elle-même (`assignRoots`) : ni une variable locale (racine `Storage`), ni ce que désigne un paramètre (racine `Pointee`), ni par un appel qui reçoit le détenteur et ce qu'il désignerait (`selfHolder`, avant que l'appel ne change les racines). Une racine `Pointee` atteinte en lisant une vue rangée dans la mémoire de l'appelant porte `Root::Held` : cette vue ne peut pas désigner ce qui la contient, et seule cette règle les distingue (`ownedRoots`) ; pour les chevauchements, les deux sont la même mémoire.

`from_raw_strides(p, extents..., strides...)` (D90, `BuiltinFn::ViewFromRawStrides`) remplit `hir::ViewFromRawExpr::Strides`, les strides que le layout garde (le `lda` d'une matrice).

`[[replaces]]` (D41) est un attribut de paramètre porté comme `[[may_alias]]` (`VarDecl::Replaces`, `hir::Local::Replaces`, et `hir::Function::ParamReplaces` pour une fonction sans corps) : `assignRoots` refuse sans lui de remplacer une valeur move-only à travers un paramètre, `replaceArgs` tue à l'appel les racines de l'argument.

`swap` du prélude est reconnu par l'élaboration (`isSwap`) : échange des racines, et paire retenue dans `State::Apart` quand les deux vues n'avaient rien en commun ; ce dont chacune était séparée suit ce qu'elle tient (les paires avec les autres variables sont échangées aussi), ce qui garde séparés trois tampons que deux `swap` font tourner.

De même quand une variable reçoit ce qu'une autre tient (`let t = p;`, `p => q;`, `apartFrom` dans `declare` et `assignRoots`) : elle est séparée de ce dont l'autre l'était, ce qui admet la rotation écrite avec `=>` et une quatrième variable.

### Enums et `match` (§3.12)

Enums (§3.12) : un seul `EnumType`. Sans charge, c'est un scalaire (`Type::isEnum`, `i32`, `EnumLitExpr`), dont une variante peut donner la valeur (`Green = 5`, `EnumDecl::Variant::Value`, D47) : le HIR et l'interpréteur gardent le rang de la variante, CodeGen (`EK_EnumLit`) et le cast vers un entier en font la valeur ; dès qu'une variante porte des valeurs, c'est un agrégat (`Type::isSum`, `{ i8, [K x iN] }`, `EnumMakeExpr`), toujours en mémoire.

`Shape::Circle(x)` est un `CallExpr` que `Sema::checkVariant` marque (`VariantOf`). La destruction lit l'étiquette (`emitDrop`).

`match` (`MatchStmt`, `Sema::checkMatch` : motifs, exhaustivité, mode de liaison) n'existe pas dans le HIR : `lowerMatch` en fait une chaîne de `if` sur `EnumTagExpr`, avec les charges lues par `EnumPayloadExpr` (une place, comme un champ) ; quand un nom prend une valeur move-only, le sujet est déplacé dans un temporaire que `EnumUnpackStmt` démonte.

### Enums génériques, prélude, `Option`

Un enum générique s'instancie comme un struct (`ASTContext::getEnumInstance`, `EnumDecl::GenericOf`) ; `Sema::variantEnum` trouve l'instance d'une variante (chemin écrit, type attendu, puis déduction).

Le prélude (`PreludeSource` dans `lib/Driver/Driver.cpp` : `Option`, `Result`, leurs fonctions) est un second tampon du `SourceManager`, dont les `SourceLoc` commencent à `PreludeBase` (`SourceLoc::isPrelude`) ; ses déclarations sont analysées avant celles du fichier, et `--emit-ast` les omet. `Option<&T>` (`Type::isOptionRef`) est un scalaire : un pointeur, nul pour `None`.

Le prélude déclare aussi `Zero` et `Numeric` (D57), et leurs jumeaux aux exigences `const fn`, `ConstZero` et `ConstNumeric` (D65 ; `slotsNamed` ne garde que le slot `const fn` de deux slots jumeaux) : un concept du programme de même nom le masque (`Sema::findConcept`, `PreludeConcepts`), et les fonctions des `impl` du prélude que rien n'appelle comme témoin sont retirées à la monomorphisation (`hir::Function::PreludeWitness`, `Used`).

Une fonction générique du prélude qui panique (`unwrap`, `hir::Function::PanicsAtCaller`) a une instance par appel, dont le panic est situé à l'appel (`Cloner::PanicLoc`, cache `ByCall` de `monomorphize`). `x.f(...)` emprunte son receveur quand il le faut (D62, `Sema::borrowsReceiver` : un `AddrOfExpr` mis devant le premier argument, rien de plus en aval).

`p.offset(n)` (D58, `BuiltinFn::PtrOffset`) est un `hir::BinaryExpr` `Add` de type pointeur, que CodeGen émet en `getelementptr inbounds`.

### Chaînes interpolées (D83)

Chaînes interpolées (D83) : `$"..."` est un seul jeton (`TokenKind::InterpString`, `Lexer::scanInterp` en donne les morceaux et les trous, pour le parseur et pour `markExported`) ; `Parser::parseInterpString` relit chaque trou par un `Lexer` sur son texte et en fait une chaîne d'appels du prélude, sans nœud à lui : `__fmt_lit(acc, "a")`, `__fmt_arg(acc, x, largeur, "F3")` marqué `CallExpr::FmtHole`.

`Sema::checkCall` y vérifie le trou d'abord : le type doit satisfaire `Format` (`Sema::FormatConcept`) ou être `str`, le format d'un type du langage est contrôlé là, et une place passe par référence (`AddrOfExpr`), une autre valeur par `__fmt_val`. `Format`, les `impl` des types du langage, `print` et `println` sont dans `Std.inc` ; les flottants et la sortie passent par le runtime (`sverd_fmt_f64`, `sverd_io_print`).

Une fonction du prélude non générique qui panique a aussi une copie par appel du programme (`Cloner`, `EK_Call`).

### `for` sur un itérateur (D84)

`for x in it` sur un itérateur (D84) : le parseur fait pour tout `for x in e` la forme `{ let mut <iter> = e; while true { match next(&mut <iter>) { Option::Some(x) => corps  Option::None => { break; } } } }` (`ForStmt::AsIterator`, le corps partagé, `IterNext` l'appel) ; `Sema` (cas `SK_For` de `checkStmt`) vérifie `e` une première fois pour son type, et quand ce n'est pas un tableau mais un struct, un enum ou un paramètre de type, essaie `next` sur une variable de ce type (message propre à la boucle), marque `ForStmt::OverIterator` et vérifie cette forme ; le lowering n'abaisse alors qu'elle.

Une `&mut It` est passée telle quelle à `next`. Les itérateurs de la bibliothèque (`ListIter`, `ListIntoIter`, `StrChars`, `StrSplit`, `StrLines`, `StrWords`) tiennent une vue ou un `str`, jamais un pointeur seul : c'est ce qui les enracine dans ce qu'ils parcourent.

### `try` (§3.12)

`try e` (`TryExpr`, `Sema::checkTry`) n'existe pas dans le HIR : `lowerTry` met avant l'instruction courante (`Lowering::Ahead`, vidé par `lowerInto`) un temporaire, le test de son étiquette et un `return` ordinaire, auquel l'élaboration ajoute les destructions.

`Sema::tryOrder` (`TryScope`) marque `Expr::Spill` les opérandes à effet qui précèdent un `try` dans son instruction (arguments d'un appel du programme, champs d'un littéral, gauche d'un opérateur du langage ; `spillBefore`) : `lowerValue` met leur valeur dans une variable devant l'instruction, dans l'ordre, et `lowerTry` s'arrête si l'un d'eux (`TryExpr::Before`) n'y est pas passé ; les arguments d'une fonction `Math` aussi, et la valeur d'une affectation devant un `try` dans un indice de son membre gauche (D39 : la valeur est évaluée avant que le membre gauche soit situé, pour `=` comme pour `op=`, `lowerOperatorAssign` et `lowerArrayAssign` compris).

Un choix dont un opérande pas toujours évalué a un `try` (`?:`, `&&`, `||` : `Expr::LazyTry`) est fait entier devant l'instruction par `lowerLazyTry` : une variable (un `let` sans valeur pour `?:`, que l'élaboration tient pour non initialisée), et un `if` dont chaque branche a ses propres tests.

Le `try` de la condition d'un `while` donne `while true { tests; if !cond { break; } corps }` ; celui des bornes du premier indice d'un `for` va devant la boucle (`TryScope` dans `checkFor`). Le reste (expression de tableaux, indice interne d'un `for`) est refusé.

### Temporaires empruntés (D88)

Temporaire emprunté (D88) : `&make()` et le receveur `make().get()` (`Sema::borrowsReceiver`, en lecture seule) marquent l'`AddrOfExpr` (`Temp`) et le rangent dans `Sema::TempList`, à côté de `TryList` dans `TryScope` ; `hasTry` le compte comme un `try`, donc `tryOrder` garde l'ordre d'évaluation, marque `Spill` la valeur (la racine de `&make().a`) et `Hoisted` l'emprunt, et un emprunt qui n'a pas pu être placé est refusé (« is not supported yet »).

`lowerPlace` fait d'une expression `Spill` une variable devant l'instruction (`Ahead`), qui vit jusqu'à la fin du bloc : l'élaboration n'y voit qu'une variable, d'où les garde-fous sans règle de plus.

Un tableau temporaire utilisé en place (`make().len()`, `make()[1..3]`, `make().view()`, receveur ou base d'un indice) passe par le même chemin sans `AddrOfExpr` : `Sema::temporaryArray` marque la racine `Expr::HeldTemp` et la range dans `Sema::HeldList`, `hasTry` et `tryOrder` la traitent comme un emprunt de temporaire ; ce qui écrirait dedans ou en sortirait un pointeur (`view_mut`, `as_ptr`, `split_at`) reste refusé.

### `reduce` (§3.13)

`reduce(op: v) for ...` (§3.13) : `ForStmt::Reductions`, une entrée par variable avec l'opération de sa clause (plusieurs clauses devant un `for`, D48).

`Sema` tient les variables des boucles en cours (`ReduceVars`), n'accepte leur nom que dans leur mise à jour (`checkReduceUpdate`, `ReduceUses`) et marque celle-ci (`AssignExpr::Reduce`, puis `hir::AssignStmt::Reduce`) ; CodeGen donne `reassoc nsz` à cette seule opération (`emitAssign`), `nsz` à son `minnum` ou `maxnum`.

L'élaboration refuse dans le corps les variables qui se réfèrent à une variable du `reduce` à l'entrée de la boucle (`Reducing`, `checkReduced`, appelé par `use`). La boucle du HIR ne porte rien. `bench/run.py` mesure le code de `sverdc` (variante S) ; sa table `SVERD_GAPS` liste ce qui manque encore.

### Expressions et affectations de tableaux (§3.6, D19)

Affectation de tableaux (§3.6, D19) : `Sema::checkArrayAssign` vérifie le membre droit avec `Sema::Elementwise` actif, où un tableau du bon rang compte pour un de ses éléments (`Expr::Elementwise`, son `Ty` reste celui du tableau), (toute affectation dont le membre gauche est un `DescriptorType` y passe, `c = b` compris, sauf un `Array` qui reçoit le résultat d'un appel, D33, et sauf `v => w`, `AssignExpr::Rebind`, qui réaffecte la vue elle-même, D36), puis `planArrayAssign` choisit le parcours (`AssignExpr::Array` : dans l'ordre, à rebours le long de `ArrayDim`, ou temporaire) en comparant les sections à la syntaxe.

Rien dans le HIR : `lowerArrayAssign` écrit le nid de `for`, les opérandes dans des temporaires avant lui.

Une expression de tableaux valeur d'un `let` ou d'un `return` (D71) passe par le même chemin : `Sema` marque la valeur (`ArrayValueRoot`), `checkArrayValue` la vérifie en mode `Elementwise.Infer` (le premier tableau donne le rang, chacun son type d'élément) et lui attache l'affectation à un tableau neuf (`Expr::MakesArray`) ; `lowerValue` appelle alors `lowerArrayAssign` avec `Made`, qui met devant l'instruction (`Ahead`) la création du tableau aux extents du premier opérande et le nid, la valeur étant ce tableau ; ailleurs, `misplacedArrayExpr` refuse l'expression.

Masques (D72) : tout opérateur unaire ou binaire et `?:` sont élément par élément ; un `?:` ne l'est que si sa condition contient un tableau (`TernaryExpr::PerElement`, décidé dans `Sema::check`, qui vérifie la condition d'avance, `CondDone`), sinon c'est un opérande ; `Elementwise.Free` lève l'exigence du type d'élément sous une comparaison ou une condition.

`[[fused]]` (D100, `VarDecl::Fused`, `FunctionDecl::fuses`) : un paramètre `View<T, R>` qui accepte une expression de tableaux ; `sum`, `product`, `minval`, `maxval`, `any`, `all`, `count` sont des fonctions de `Std.inc` qui en ont un, le compilateur ne connaît plus leurs noms.

`Sema::fusedArgs` vérifie un tel argument en mode `Elementwise` avant la résolution de l'appel, `finishFused` lui attache une affectation (`CallExpr::Fused`), `checkFusedDecl` et `FusedRead` refusent ce que le corps ne peut pas faire du paramètre. Plusieurs formes du prélude pour un même nom : la plus contrainte, sinon la première qui accepte le type (`Forms` dans la résolution), et une fonction du programme de même nom les masque.

`lowerFusedCall` fait un `hir::FusedCallExpr` (préparation, tailles, variables d'indice, valeur d'un élément), qui n'existe que dans le HIR générique : `Cloner::fuse` recopie le corps de la fonction à sa place, dans un `hir::BlockValueExpr` (un bloc d'instructions puis une valeur lue d'une variable du bloc), la seule expression du HIR qui contient des instructions : chaque passe y traite le bloc comme un `BlockStmt`, puis la valeur.

Une fonction à paramètre `[[fused]]` garde son corps dans une interface (`keptInInterface`).

`[[elemental]]` (D74, `FunctionDecl::IsElemental`, qui vaut aussi `IsPure` ; sur une exigence de concept, le slot l'est aussi et son témoin doit l'être, comme pour `const fn`) : `isElementwiseOp` compte pour une opération l'appel d'un nom dont une fonction est élémentaire (aussi `a.f()` et `S::f(a)`, par `Sema::ElementalInImpls`), `Sema::check` marque `CallExpr::PerElement` quand un argument a apporté un tableau (et exige alors une cible élémentaire), et `lowerArrayAssign` fait l'appel dans le nid.

Elle sert aussi aux opérandes pas toujours évalués d'une expression de tableaux (branche d'un `?:` par élément, droite de `&&` ou `||`) quand un opérateur y prend une référence (`Lazy` dans `lowerArrayAssign`) : les variables de la branche ne sont faites que si elle est prise.

`where m { ... } else { ... }` (D75) : `WhereStmt`, que `Sema` vérifie en passant chaque affectation à `checkArrayAssign` avec `WhereAssign` et `WhereMask` (d'où `AssignExpr::Mask` et `MaskNot`, et le contrôle de recouvrement du masque dans `planArrayAssign`) ; rien dans le HIR : `lowerArrayAssign` compte le masque parmi les tableaux lus et met le corps de chaque nid sous un `if`.

Pendant la vérification du membre droit, un opérande tableau a le type d'un élément (`Elementwise.Leaves`, rendu ensuite) : un opérateur du programme ou d'un concept y est choisi comme ailleurs (`OpTarget` sur le nœud, et sur l'`AssignExpr` pour `op=`, `Sema::ElementPlace` faisant du membre gauche une place modifiable), et `lowerArrayAssign` en fait un appel dans le nid ; dès qu'un de ces opérateurs prend une référence, chaque opérande calculé passe par une variable du corps de la boucle (`Held`), dans l'ordre du source.

## HIR et ses passes

### Contrôles debug

Les contrôles debug (bornes, overflow, division) sont des nœuds du HIR, actifs à `-O0` ou avec `-fchecks`. Un test `--emit-llvm -O0` qui ne porte pas sur eux passe `-fno-checks`.

### Évaluation à la compilation (§3.10)

L'évaluation à la compilation (§3.10) est un interpréteur sur HIR (`lib/HIR/ConstEval.cpp`). `Sema` l'appelle pour chaque expression constante (`evalConst`), après avoir abaissé l'expression et, à la demande, les `const fn` qu'elle appelle (`ConstLowering`). Le lowering du module remplace ensuite chaque constante par sa valeur.

Une `const fn` générique (D65) est abaissée en HIR générique comme les autres ; `ConstLowering::instantiate` lie alors les appels à des instances faites pour l'interpréteur (`ConstInstances`, `lib/Lower/Monomorphize.cpp`, avec le même `Cloner` que la monomorphisation), et demande à `Sema` le corps des témoins qu'elles appellent ; une exigence déclarée `const fn` dans le concept (`FunctionDecl::IsConst` de l'exigence et de son slot) est la seule qu'une `const fn` générique appelle (`requireConstCallee`), et son témoin est une `const fn` (contrôlé dans `declareConceptImpls` et `satisfies`).

### Effets et `[[pure]]` (§3.16)

`[[pure]]` (§3.16, §7) : `hir::analyzeEffects` (`lib/HIR/Effects.cpp`) tourne après l'élaboration, sur le HIR concret. Elle refuse ce qu'une fonction pure ne peut pas faire (`Function::IsPure`, qu'une lambda hérite de sa fonction dans `Sema`), et calcule pour chaque fonction ses `Effects` (`Function::Fx` : panic, écriture, lecture, retour), contrôles debug et appelés compris. CodeGen n'émet `memory(...)`, `nosync nofree` et `willreturn` que d'après `Fx`, et pour les seules fonctions pures. Ses erreurs sont de la famille de l'élaboration.

### Tuilage (`-ftile`, D92)

Tuilage (`-ftile`, D92, éteint par défaut, `lib/HIR/Tile.cpp`, `hir::tileLoops`) : après `analyzeEffects`, sur le HIR concret ; un nid parfait qui relit un bloc d'un tableau sous une boucle autour reçoit des boucles sur les tuiles (`tile`, `tile.hi`, `tile.end`) autour de lui ; la boucle la plus interne a des tuiles de longueur fixe et un second nid (nouvelles boucles sur les mêmes variables, même corps partagé) pour le reste, sans quoi LLVM refuse l'*unroll-and-jam* de D54 dans les tuiles.

La légalité est syntaxique (la clé de chaque tableau écrit, `keyOf`), sans analyse de dépendances ; rien n'est tuilé avec les contrôles debug ; avec `-fthreads` la boucle partagée reste la première. `docs/MLIR.md` dit pourquoi cette voie et ce qui manque. `-ftile-size=<itérations>x<octets>` change les tuiles (`hir::TileSizes`), en attendant des tailles par défaut mesurées.

### Échange des boucles (D106)

Échange des boucles (`-finterchange`, D106, à `-O3`, `lib/HIR/Interchange.cpp`, `hir::interchangeLoops`) : après `analyzeEffects` et avant le tuilage, sur le HIR concret ; dans un nid parfait de boucles `Parallel` sans `reduce`, aux bornes qui ne lisent ni variable du nid ni variable du corps, au corps sans appel (les mêmes nœuds que le tuilage, plus les boucles ordinaires), les en-têtes des boucles (`Var`, bornes, pas) sont triés par la dimension que chaque variable indice le plus souvent dans les tableaux en colonnes ; les instructions restent en place. Éteint avec les contrôles debug.

### Inlining dans le HIR (D109)

Inlining dans le HIR (`lib/HIR/Inline.cpp`, `hir::inlineCalls`, avec `-ffuse`, D109) : avant l'échange et la fusion, par tours, les fonctions qui n'en appellent aucune et dont le corps n'a que des nœuds admis par `clonable`, une instruction `f(args);` (un bloc de `let` des paramètres puis le corps) ou un appel dont le corps est `return e;` (les paramètres remplacés par les arguments, `Places` et `Values`) ; recopie par le constructeur de copie de chaque nœud.

Une fonction à vues ou références n'est mise en ligne que si `apart` : chaque tel argument a une origine connue chez l'appelant (paramètre sous D10 ou `Array` fait par lui), et deux d'entre eux dont l'un est écrit diffèrent ; sinon D10 serait perdu. Le tuilage ne touche pas une instruction atteinte deux fois (`Tiler::shared`) : la fusion partage les corps.

### Fusion des nids (D109)

Fusion des nids (`-ffuse`, D109, à `-O3`, `lib/HIR/Fuse.cpp`, `hir::fuseLoops`) : après l'échange et avant le tuilage, sur le HIR concret ; un nid parfait suivi d'un autre de même profondeur et de mêmes pas, avec entre eux seulement des `let` de vues, d'extents et de tableaux neufs (`between`, dans le bloc et ceux qui suivent, `Path`), au corps sans appel ; tout élément écrit par l'un et touché par l'autre a la même origine (`originOf` : un paramètre, ou un `Array` fait dans la fonction, par des vues entières ou des sections à bornes basses constantes, `Shift`) et les mêmes indices (`Index` : variable d'une boucle plus une constante), les variables des boucles une fois chacune.

Le premier nid descend à la place du second ; les bornes qui ne s'écrivent pas pareil (`same`) sont comparées dans un `if`, dont le `else` garde les deux nids ; les corps sont partagés, celui du nid fusionné déclare les variables du second nid depuis celles du premier.

Sinon, stencil (`shifted`, `fuseShifted`) : le long d'une dimension, les deux indices sont la variable de la boucle externe plus une constante ; le premier nid prend `s` tours d'avance (le plus grand écart), sur les tours `max(lo2, lo1 - s)..min(hi2, hi1 - s)` (`fuse.lo`, `fuse.hi`), les tours de chaque nid sans partenaire tournant seuls avant et après, seules les boucles externes fusionnées, une boucle seule par blocs (`BlockTurns`, `fuse.block`, `fuse.end`) pour que chacune reste vectorisée ; avec `-fthreads`, pas de `parallel for` dont les tours ne seraient plus indépendants.

Éteint avec les contrôles debug.

### Erreurs de move et de garde-fous

Les erreurs de move et de garde-fous (§3.4) viennent de l'élaboration, qui ne tourne que si `Sema` n'a rien signalé : un test `--verify` ne mélange pas les deux familles d'erreurs.

## CodeGen, LLVM et runtime

### `parallel for` et threads (§3.13, D49, D107)

`parallel for` (§3.13) : `ForStmt::IsParallel`, puis `hir::ForStmt::Parallel` sur chaque boucle du nid. `Sema` tient une pile `ParallelFrames` (variables déclarées dans le corps, variables du `reduce`, profondeur de boucle) : `checkParallelWrite` refuse d'écrire ou d'emprunter en `&mut` une variable de dehors, et `break`, `return`, `try` y sont refusés.

Une variable de dehors dont le type contient une `&mut` y est refusée dès son nom (`lendsWrites`, D42). CodeGen (`emitFor`) marque après coup les `load`, `store` et appels du corps d'un `llvm.access.group`, que la boucle cite dans `llvm.loop.parallel_accesses`. `break` et `continue` y sont refusés, comme dans un `reduce(...) for` (`Sema::WholeLoops`, D50).

Threads (`-fthreads`, D49) : `emitFor` passe à `emitThreadedFor` pour la première boucle d'un `parallel for` ; les boucles suivantes du nid que donne `sharedWith` (seule instruction de la précédente, bornes `invariant`, une boucle dedans) la joignent à l'exécution tant qu'il y a moins de quatre itérations par thread (D107) : la région partage leurs itérations ensemble, chacune reçoit dans `Ranges` le compteur de début et de fin que `emitFor` lui fait parcourir, une seule itération quand elle joint, toutes sinon ; les variables d'un `reduce` (`hir::ForStmt::Reductions`, sur la première boucle du nid) ont une copie par thread, initialisée au neutre (`neutral`), rangée dans une case par thread et combinée après la région dans l'ordre des threads (`combine`) ; une réduction par un opérateur du programme part du `zero()` ou du `one()` du type (`ForStmt::Reduction::Neutral` et `Combine`, que `Sema::checkFor` trouve comme pour `sum` ; `hir::ForStmt::Reduction::Neutral`, `Part`, `Combine` : `Var op Part`, `Part` n'étant déclarée par aucune instruction) et reste séquentielle sans neutre (`sharesOut`) ; le seuil d'itérations suit le coût du corps (`BodyCost`, une somme de termes : des instructions fois les comptes de boucles), le compte d'une boucle interne connu seulement à l'exécution étant calculé avant la région quand ses bornes ne lisent que des variables et des extents de dehors (`ahead`, `countedAhead`, `loopCount`) ; `llvm::OpenMPIRBuilder` (`CodeGenModule::OMP`) fait la région et le partage statique, `finalize` l'extrait en fonction à la fin de chaque fonction.

Dans la région les `alloca` vont dans son bloc (`RegionAllocaBB`), et les blocs morts du corps sont retirés avant que le builder ne l'inspecte. Le pilote lie `libomp` (`SVERD_OMP_DIR`).

### Portées d'alias (D108)

Portées d'alias (D108, `CodeGen.cpp`, `ParamScopes`) : chaque paramètre en lecture seule (`hir::readsOnly`) d'une fonction sans `[[may_alias]]` a sa portée ; une lecture dont la place remonte à lui (`scopesOfPlace`), ou à une variable dont l'élaboration a noté qu'elle ne tient que de tels paramètres (`hir::Local::ReadsThrough`, dans `declare`), et l'appel d'une fonction Sverd qui ne fait que lire à travers eux (`readOnlyCall`), y sont ; à la fin, `scopeAccesses` met `!noalias` sur les écritures et les appels de fonctions Sverd sans code d'un autre langage (`hir::Effects::Foreign`, que les fonctions mémoire du runtime et `sverd_panic` ne donnent pas).

`optimize` refuse la promotion des arguments à une fonction dont un appel porte ces métadonnées : elle les perdrait.

### Pipeline LLVM (D54, D110, D111)

Pipeline LLVM (`optimize`, `lib/Driver/Driver.cpp`) : le pipeline par défaut, le vectoriseur SLP allumé à partir de `-O2` (`PipelineTuningOptions`, éteint sinon, contrairement à ce que font Clang et Flang), avec `enable-load-in-loop-pre` mis à faux (sinon GVN fait de `y[i]` une récurrence sur `y[i + 1]`, que le vectoriseur paie en mélanges), et `epilogue-vectorization-minimum-VF` à 8 (D110 : le reste d'une boucle vectorisée par 8 l'est aussi, au lieu de 7 tours scalaires).

Après le vectoriseur, `InterleavePairsPass` (D111, `lib/CodeGen/Interleave.cpp`) part de chaque mélange qui réentrelace deux vecteurs et refait l'arithmétique sur les paires (`complex<T>`) au lieu des parties séparées, avec des mélanges qui restent dans la paire ; un nœud qui ne s'y prête pas laisse la racine telle quelle ; elle fait aussi de deux récurrences d'une boucle dont les valeurs s'apparient (les sommes des parties réelles et imaginaires) une seule sur les paires, séparée après la boucle.

La mise à jour d'une variable de `reduce` par un opérateur du programme qui opère champ par champ (`fieldwise` dans `CodeGen.cpp`, `+` de `complex<T>`) réassocie chaque champ (`emitReduced`).

À `-O3` (`CodeGenOptions::UnrollAndJam`, D54), CodeGen marque de `llvm.loop.unroll_and_jam.count` la boucle externe d'une paire qui s'y prête (`jams`, `JamScan`), et `optimize` ajoute avant le vectoriseur la passe de LLVM puis `indvars`, `early-cse`, `dse`, avec `da-disable-delinearization-checks` : `JamScan` n'admet que les indices dont le langage garantit qu'ils restent dans leur extent, les deux se changent ensemble.

`QuietHints` tait l'avertissement de LLVM quand il refuse une boucle marquée. Les performances se comparent en lisant l'assembleur (`bench/rajaperf/README.md`) ; un temps qui sert une conclusion suit `bench/PROTOCOLE.md`.

### Sondes de pile

Toute fonction qui a un corps porte `"probe-stack"="inline-asm"` (D112) : un cadre plus grand qu'une page est atteint page par page, et s'arrête sur la page de garde au lieu de la sauter. LLVM n'émet la boucle que pour ces cadres ; le code des autres fonctions ne change pas.

### Runtime

Le runtime (`runtime/sverd_rt.c`, `libsverd_rt.a` à côté de `sverdc`) est lié à chaque exécutable. `-fcore-dump` (`CodeGenOptions::CoreDump`) fait définir `sverd_core_dump` à 1 par le module de `main` ; la définition du runtime est faible, et sans l'option un panic ne laisse pas de core dump. Les attributs LLVM de ses déclarations (`readonly captures(none)` sur les extents) sont une promesse sur son code : les deux se changent ensemble.

## Modules et autres langages

### Modules (§3.14)

Modules (§3.14) : le pilote (`ModuleLoader`) lit les fichiers importés, chacun un tampon de plus du `SourceManager` (`addFile`), et verse leurs déclarations dans le même `TranslationUnit`, marquées de leur `ModuleInfo` (`Module`, nul pour le prélude).

`Sema` garde un jeu de noms par module (`NameSet` : structs, enums, concepts, constantes, fonctions), échangé par `enterModule` quand l'analyse passe à une déclaration d'un autre module (`ModuleScope`) ; `seedImportedNames` y met avant toute déclaration les types `pub` des modules importés et ceux du prélude, `mergeImportedFunctions` les fonctions une fois déclarées. Avec un seul module, rien n'est échangé.

Le lowering et la suite voient le programme entier ; le symbole porte le nom du module de la déclaration. Les entrées des tests sont dans `test/modules/Inputs` (exclu de lit). `Sema::mayWitness` tient la cohérence (D37) : témoins, `impl` et destructeurs dans le module du type ou du concept. Un champ sans `pub` est privé à son module (`FieldDecl::IsPub`, `Sema::fieldHidden`, D44).

### `import c` (§3.15)

`import c "h";` (§3.15) : `importCHeader` (`lib/Driver/CImport.cpp`, seul fichier qui inclut Clang, lié par `libclang-cpp`) fait lire le header à Clang et écrit ses déclarations en source Sverd (constantes, enums aux valeurs de C, structs à champs `pub`, un bloc `extern "C"`), que `ModuleLoader::loadC` analyse comme un tampon de plus. Tous les headers du programme sont un seul `ModuleInfo` nommé `c`.

Ce qui n'a pas d'équivalent est omis, avec sa raison dans `TranslationUnit::CSkipped`, que `Sema::noteCSkipped` dit après un nom inconnu. Le `Builder` met le texte produit dans la clé du module (`Unit::CHash`).

Une fonction C à struct par valeur (§6.7) donne un thunk C (`CImport::Thunks`, gardé dans `TranslationUnit::CThunks`), que `compileCThunks` fait compiler par Clang et que le pilote lie au module après `generateLLVM`, et une fonction Sverd à corps qui l'appelle (`FunctionDecl::IsCWrapper` : `unsafe` à l'appel, linkage `LinkOnce`) ; le pilote retire les wrappers et thunks sans appelant.

Une fonction C déclarée par le module et par un header importé, avec le même type, est une seule fonction (`mergeImportedFunctions`). `test/exec/import-c-cblas.sverd` demande CBLAS (`REQUIRES: cblas` : celui du système, ou `SVERD_CBLAS=<préfixe>`) ; le job `aarch64` de la CI passe les tests d'`import c` sur ARM.

### `extern "fortran"` (§3.15, D55)

`extern "fortran"` (§3.15, D55) : `FunctionDecl::IsFortran`, en plus d'`IsExternC`. `Sema` exige des paramètres par référence ou pointeur et un littéral chaîne pour un `*u8` ; le lowering donne à la fonction HIR le symbole (`nom_` en minuscules) et un `usize` de plus par `*u8` dans son type, et `lowerCallTo` ajoute les longueurs à l'appel. Le pilote passe `-l`, `-L`, `.o` et `.a` à l'éditeur de liens (`Options::LinkArgs`). `x.as_ptr()`, `x.as_mut_ptr()` et `x.stride(d)` (D56, `BuiltinFn::AsPtr`, `AsMutPtr`, `Stride`) sont un `hir::ExtentExpr` dont `What` dit ce qui est lu du descripteur. Les tests qui appellent du Fortran demandent `gfortran` (`REQUIRES: gfortran`).

### Compilation séparée (`--build-dir`)

Compilation séparée (`--build-dir`, tout dans `lib/Driver/Driver.cpp`) : `Builder` parcourt les imports en lisant seulement les jetons, calcule la clé de chaque module (compilateur, options, source, interfaces importées) et appelle `compile` pour ceux dont la clé a changé, avec `--emit-interface` et `--interfaces`.

`markExported` (avant `Sema`, sur les jetons) marque `FunctionDecl::Exported` ce qu'un autre objet peut appeler ; `writeInterface` réécrit les jetons du module sans les corps (`FunctionDecl::keptInInterface` dit lesquels restent) ni les fonctions non exportées. À la lecture d'une interface (`Parser::Interface`, `ModuleInfo::IsInterface`), une fonction sans corps est `IsImported`.

Linkage du HIR : `LinkOnce` pour une instance (`hir::Module::Separate`, noms de types qualifiés par `mangleType`), `Available` pour un corps venu d'une interface. Une règle qui change ce qu'un autre module peut appeler se reporte dans `markExported`.

## Bibliothèque

### Prélude : `str`, `String`, `List` (M5b)

Bibliothèque du prélude (M5b, `lib/Driver/Std.inc`, inclus à la suite de `PreludeSource`) : `str` (D81 : struct à champ privé, une vue d'octets UTF-8), `String`, `List<T>` (un bloc du runtime, `sverd_mem_*` ; ce qui peut le déplacer prend la liste `[[replaces]]`), `Unit`. Un champ sans `pub` d'un struct du prélude est invisible du programme (`Sema::fieldHidden`).

Le littéral chaîne est une classe de littéral (`LitClass::Str`, `literalDefault`, `literalFits`) : un `str`, ou un `*u8` terminé par un zéro là où C l'attend (paramètre `*u8`, argument variadique, cast vers un pointeur) ; le lowering fait d'un littéral `str` un `StructLitExpr` autour d'un `ViewFromRawExpr`.

`p.read()` et `p.write(v)` (D80, `BuiltinFn::PtrRead`, `PtrWrite`) sont un `hir::CopyExpr` et un `hir::AssignStmt` marqués `Raw`, que l'élaboration laisse passer sans move ni destruction.

Le programme passe devant la bibliothèque (D86) : un struct du programme masque celui du prélude de même nom (`Sema::MaskedPrelude`, le prélude retrouvant le sien par `nameAt` ; à plusieurs modules, par le jeu de noms du module), et `Sema::prunePrelude` retire des candidats d'un appel les fonctions du prélude que les arguments ne peuvent pas viser.

Une fonction du prélude (instances de ses génériques et destructeurs compris, `hir::Function::PreludeFn`) n'est gardée par la monomorphisation que si une fonction gardée l'appelle (`PreludeCalls`) ou, pour un destructeur, a une valeur de son type.

### Collections (D105)

Collections (D105, `lib/Driver/StdCollections.inc`, inclus après `Std.inc`) : `Map`, `Set`, `Deque`, `Heap`, `BitSet`, en Sverd au-dessus de `List` (seul `Deque` a son bloc). `Map` range clés, valeurs et hachages dans trois listes et les rangs dans `slots` (adressage ouvert, suppression par recul) : une valeur move-only ne sort pas d'un champ, d'où les listes séparées. Une fonction du prélude ne s'appelle pas `count` (réservé aux réductions `[[fused]]`). Épreuves : `test/torture/execute/lib-collections*.sverd`, contre un modèle lent.

### Fonctions mathématiques (D99)

Fonctions mathématiques (D99) : déclarées sans corps dans `lib/Driver/Math.inc` (avant `Std.inc`), bloc `extern "llvm"` ou `extern "libm"`, que le parseur ne lit que dans le prélude (`parseMathBlock`) et range dans `ASTContext::MathFns`, pas dans les fonctions du programme. `MathFn` (AST.h) est l'une d'elles ou `Abs`, `Min`, `Max`, du compilateur. Une nouvelle fonction est une ligne de `Math.inc` ; déclarée `const`, elle a aussi son cas dans `evalMath` (`ConstEval.cpp`).

### Complexes (D89)

Complexes (D89) : `complex<T> where T: Float` est un struct générique de `Std.inc`, pas un type du compilateur ; ses opérateurs sont des opérateurs génériques (D64) sur `Float` (`f32`, `f64`, scellé comme `Plain` par `Sema::isSealed`), il est `Zero`, `One`, `Format` et `Plain` (`<c16`, `<c8`).

Dans le prélude, un appel d'un nom de fonction `Math` est toujours celle du langage (`E->Loc.isPrelude()` dans `checkCall`), et `checkOperator` passe ses candidats par `prunePrelude`.

Vers C et Fortran (§3.15) : par pointeur rien à faire ; par valeur ou en résultat, `Sema` marque la déclaration (`FunctionDecl::PassesComplex`, `complexElementOf` dit si un type est un complexe de la bibliothèque), le lowering donne à la fonction HIR le nom et le type d'un thunk (`makeComplexThunk`, source C dans `hir::Module::ExternThunks`, que le pilote fait compiler par `compileCThunks`) et `lowerCallTo` passe chaque complexe par référence, le résultat par un premier argument dans un `hir::BlockValueExpr` ; `import c` (`CImport.cpp`) traite `_Complex` comme un struct par valeur.

### `linalg` (M6, D91)

Bibliothèque `linalg` (M6, D91, `std/linalg.sverd`) : BLAS et LAPACK derrière des vues. Le fichier est écrit par `tools/gen_linalg.py` (les quatre `impl` de `Blas` ne diffèrent que par la lettre des routines) : on change le générateur, pas le fichier, et `test/driver/gen-linalg.sverd` vérifie que les deux sont d'accord.

Les routines à argument `CHARACTER` sont déclarées `extern "C"` sous leur symbole (`dgemm_`), les autres `extern "fortran"` ; `zdotc` rend son complexe par le thunk de D89. Toute fonction contrôle ses extents avant l'appel (panic), et `lu_solve` ses pivots ; les fonctions complexes contrôlent d'abord `cdotc` ou `zdotc` (`check_zdotc`, §13, point 71 : faux dans OpenBLAS 0.3.26 sur Neoverse-V3) : rien de ce que LAPACK lit ou écrit ne sort des vues.

Les tests (`test/exec/linalg-*.sverd`) demandent OpenBLAS (`REQUIRES: cblas`). Un fichier de test ne s'appelle pas `linalg.sverd` : il serait le module.

### Bibliothèque numérique (D94)

Bibliothèque numérique (D94) : `std/random.sverd`, `std/sort.sverd`, `std/fft.sverd`, `std/stats.sverd`, en Sverd seul. Une fonction de bibliothèque prend une `View<T, 1, Strided>` (une vue contiguë ou un tableau s'y convertit ; deux surcharges, contiguë et `Strided`, seraient ambiguës) et, quand la vitesse le demande, regarde `a.stride(0) == 1`.

`where T: Float` avec `T::float_from(x)` et `float_to(x)` pour les constantes et les sommes en `f64` ; `is_contiguous(a)` (prélude) avant de lire une vue de rang quelconque comme un bloc. La fonction de comparaison de `sort` passe par référence (`less: &F`) dans les fonctions internes. Entre `sort<T: Ordered>` et `sort<T: Ordered, T: Float>`, le plus contraint est pris : c'est là que les NaN sont traités.

Un nouveau module s'ajoute à la liste de `test/lsp/arguments.sverd` ; ses programmes d'épreuve sont `test/torture/execute/lib-*.sverd` (sept jeux d'options, et `test/sanitize.py`), ses panics `test/torture/panic/lib-*.sverd`, sa comparaison à NumPy `test/exec/<module>-numpy.sverd`.

### `io`, flux, processus, réseau, bases de données (M5b, M5c)

Bibliothèque `io` (M5b, D85) : les modules sont des fichiers Sverd dans `std/`, que CMake copie à côté de `sverdc` (cible `sverd_std`) et que `moduleDirs` cherche en dernier (`Options::StdDir`, `findStdDir`). `import io::raw;` (D87) est le module `raw` du fichier `io/raw.sverd` (`ModuleInfo::Import::Dir`, `moduleFile` ; le `Builder` lit le même chemin dans les jetons).

Les appels système sont dans `runtime/sverd_io.c` (`sverd_io_*` : chemin avec sa longueur, erreur rendue en code négatif, `EINTR` relancé ; branche `_WIN32` jamais compilée ici), seul endroit qui dépend du système. `IoError` et `IoErrorKind` sont dans le prélude (`IoError::from_os` lit `sverd_io_error_kind`, dont l'ordre est celui de l'enum : les deux se changent ensemble). `Fd` est move-only par son destructeur, `close` le consomme.

Un test qui écrit des fichiers le fait dans un répertoire à lui (`cd %t.d`). `std/io.sverd` (module `io`) : `Reader` et `Writer` à tampon sur un `Fd`, `File`, `Path` et `Directory` (structs vides qui servent d'espace de noms), `args()` (le runtime garde `argc` et `argv` par un constructeur de glibc, sinon `/proc/self/cmdline`).

Une fonction qui prend un chemin ou un texte a une surcharge par `String` prise par valeur, faute de pouvoir emprunter un temporaire ([journal](JOURNAL.md), point 64). `Parse` (`f64::parse(s) -> Option<f64>`, les flottants par `sverd_parse_f64`) et `ok_or` sont dans le prélude.

`Plain` (entiers et flottants : tout motif de bits est une valeur) est un concept scellé (`Sema::isSealed` : ni `impl` ni témoin hors du prélude), que `read_array`, `write_array`, `read_npy` et `write_npy` demandent ; ces fonctions sont génériques sur le rang et font la vue d'octets d'une vue contiguë (une vue à pas est un autre type, `View<T, 1, Strided>`). `read_npy::<f64, 2>(path)` choisit par `match R` (D79).

`test/exec/io-npy.sverd` demande NumPy (`REQUIRES: numpy`, `SVERD_PYTHON=<python>` pour en donner un autre que celui de lit). Flux (M5c, D103) : `Reader<S>` et `Writer<K>` sont au-dessus des concepts `Source` et `Sink` de `std/io.sverd` ; un concept s'y nomme sans son module (`where S: Source`). Le tampon de `Writer` est un `Array` et non une `List`, pour que `&mut w.k` et `w.buf[0..n]` soient deux champs disjoints aux yeux des garde-fous.

`std/process.sverd` (commandes, `runtime/sverd_process.c`) : un processus est attendu une fois, par la valeur qui l'a lancé. `std/net.sverd` (`runtime/sverd_net.c`) : une prise n'est jamais bloquante, l'attente est `sverd_io_poll`. `std/db.sverd` et `std/sqlite.sverd` (`REQUIRES: sqlite`, `%sqlite_lib`) : la bibliothèque C est déclarée à la main.

`std/postgres.sverd` de même, testé contre une doublure (`test/exec/Inputs/fake_pq.c`) et, dans la CI, un vrai serveur (`REQUIRES: postgres`, `SVERD_PG`). Deux modules de la bibliothèque n'exportent jamais le même nom de type ; un nouveau module s'ajoute à `test/modules/library-together.sverd`. Un test ne porte pas le nom d'un module de la bibliothèque.

Les threads de lecture sont dans `runtime/sverd_thread.c` (`sverd_worker_*`, `sverd_channel_*`) et n'ont d'API que `io::ahead`, `io::merge` (`std/io.sverd`) et `Channel<T>` (`std/io/channel.sverd`). Toute attente du runtime passe par `sverd_io_wait`, qui surveille aussi le descripteur de réveil du thread (`wake_fd`) : un nouvel appel bloquant l'appelle d'abord, sans quoi abandonner un flux bloque.

`test/sanitize.py --threads` fait passer un programme sous ThreadSanitizer, code de `sverdc` compris. `test/sanitize.py` compile chaque programme en objet (`-c`), le lie à un runtime compilé avec `-fsanitize=address,undefined` et refuse tout rapport : le code de `sverdc` n'est pas instrumenté, l'allocateur et les fonctions de la libc le sont.

## Outils, guide et installation

### Éditeurs (M9, D93)

Éditeurs (M9, D93, `editors/`, voir son `README.md`) : `tree-sitter-sverd/grammar.js` est la grammaire de référence, à changer avec `lib/Parse/Parser.cpp` ; `src/parser.c` en est produit par `tree-sitter generate --abi 14` (la version 15 est refusée par Emacs 30 et Neovim 0.10) et versionné. Un nouveau mot-clé va aussi dans `vim/syntax/sverd.vim`, `vscode/syntaxes/sverd.tmLanguage.json`, `queries/highlights.scm` et `emacs/sverd-ts-mode.el`. `editors/check.py` compare tout cela au compilateur (chaque `.sverd` que `sverdc --emit-ast` lit doit passer) ; sans outils npm il ne contrôle que les mots-clés et Vim, ce que fait `test/driver/editors.sverd`.

### Serveur de langage (M9)

Serveur de langage (M9, `tools/sverd-lsp/main.cpp`, sur la bibliothèque LSP de LLVM) : un fil lit les messages, un autre lance pour chaque fichier ouvert modifié `sverd-lsp --check`, un processus à part (un plantage du compilateur n'arrête pas le serveur ; une analyse périmée est tuée), qui appelle `checkFile` (`include/sverd/Driver/Check.h`, `lib/Driver/Driver.cpp`) : les phases de `compile` jusqu'à `analyzeEffects`, les textes de l'éditeur remplaçant ceux du disque (`Options::Open`, `readSource`).

Une phase d'analyse ajoutée à `compile` s'ajoute à `checkFile`. Une erreur de syntaxe n'y arrête pas l'analyse (`ASTContext::Recover`) : le parseur garde ce qui est inachevé et range chaque déclaration abîmée dans `TranslationUnit::Damages`, `dropConsequences` retire de ce que dit `Sema` ce qui peut en venir, et `setAsideBroken` ôte leur corps aux fonctions fautives pour que les moves des autres soient contrôlés.

`Parser::atLostItem` reconnaît, à son indentation, la déclaration qui suit une fonction sans `}`. Les positions de LSP sont en unités UTF-16.

Autocomplétion : `completeFile` met au curseur le nom `CompletionMarker` (`ASTContext::CompletionName`), le parseur garde alors ce qu'il aurait abandonné (signature, `match`, en-tête de `for` inachevés ; `CompletionAt` pour ce qu'il perd quand même), `Sema` ne vérifie que le corps qui tient le curseur, et chaque endroit qui cherche un nom dans `Sema` appelle d'abord une fonction de `lib/Sema/Complete.cpp` (`completeName`, `completeMember`, `completePath`, `completeType`...), qui remplit `Sema::Completions` : une nouvelle recherche de nom dans `Sema` a besoin de son appel, et de sa situation dans `test/lsp/Inputs/complete.txt`.

Rien de cela ne joue sans `CompletionName`.

La documentation d'une proposition est le commentaire qui précède la déclaration (`commentBefore` : `///`, et `//` dans le fichier ouvert), ou `languageDoc` pour ce qui est du langage : une nouvelle fonction de la bibliothèque a son `///`, avec une ligne ``- `nom`: ...`` par argument (contrôlé par `test/lsp/arguments.sverd` ; le premier d'une fonction libre peut s'en passer), un nouveau nom du langage son texte.

Aide sur les arguments (`helpWithCall`) : `callAt` trouve l'appel dans les jetons, l'analyse repart avec le marqueur à la place de l'appel, et `offerFunction`, `offerVariants`, `offer` et `offerVariables` rangent dans `Sema::Signatures` ce qui porte le nom `ASTContext::SignaturesOf` ; `completeArgument` (après `(` et `,`) en tire les variables du type attendu.

Navigation (`lookupFile`, survol et définition) : le texte reste entier, `ASTContext::Querying` fait noter dans `Sema::Use` ce qu'est le nom situé à `CompletionLoc` (`noteUse` après chaque expression, `resolveType`, `declareVar`, les motifs ; `findDeclared` pour une déclaration), et à défaut on demande à la complétion ce nom-là : un nouveau nœud qui nomme quelque chose a sa ligne dans `noteUse` et sa situation dans `test/lsp/Inputs/navigate.txt`.

Usages et renommage (`lib/Driver/Refactor.cpp`) : avec `ASTContext::Indexing`, les mêmes appels notent tous les noms du programme dans `Sema::Uses` (`isQueried` répond oui partout, `note` range), et `Sema::SameName` lie les déclarations qui ont un seul nom (exigence et témoin, capture et variable) ; `Finder` analyse chaque fichier qui peut voir la déclaration, et `renameAt` réanalyse le texte changé et compare les deux index : un nom que l'index manque fait échouer un renommage, il ne casse rien.

Extraction d'une fonction (`lib/Driver/Extract.cpp`, `textDocument/codeAction`) : le parseur note avec `Indexing` où commence et finit chaque instruction et chaque expression (`ASTContext::Spans`, par `Parser::spanned` : un nouveau niveau d'expression y passe) ; `plan` en tire ce qui entre, sort et quitte la sélection (`Sema::Changes` : les usages qui changent une variable), `write` écrit la fonction pour une façon de passer chaque variable (`Pass`), et `extractFunction` réanalyse le programme et passe à la façon suivante pour la variable que l'erreur nomme.

L'analyse ne voit pas un changement de sens sans erreur : ce qui en donnerait un (copie d'une variable qu'une référence désigne aussi, destructeur plus tôt, `a = b` de tableaux, `[[may_alias]]`) est traité dans `plan`, avec son cas dans `test/lsp/Inputs/extract.txt`. Le plan du fichier (`tools/sverd-lsp/Symbols.cpp`) est lu dans les seuls jetons : une nouvelle sorte de déclaration s'y ajoute.

Le prélude s'ouvre dans `build/prelude.sverd` (`sverdc --print-prelude`, écrit après l'édition de liens). Une réponse de complétion vide ou partielle est `isIncomplete`, sans quoi asyncomplete ne redemande rien. Les clients sont `editors/vim/plugin/sverd.vim` (vim-lsp) et `editors/vscode/extension.js` (sans dépendance, essayé par `test/lsp/vscode.sverd` avec un faux éditeur, `REQUIRES: node`).

Tests : `test/lsp` (`--lit-test`, messages séparés par `// -----`, une réponse attendue avant de lire le suivant).

### Guide (D96)

Guide (D96, `docs/guide/*.md`) : un changement du langage, de la bibliothèque, d'une option ou du texte d'une erreur qu'il montre se reporte dans le guide. `test/guide.py` (lancé par `test/driver/guide.sverd`) compile et exécute chaque bloc ```` ```sverd ```` et compare ce qu'il écrit au bloc ```` ```text ```` qui suit ; des commentaires HTML devant le bloc disent le reste (`refused`, `panics`, `file`, `run`, `sverdc`, `needs` : voir son en-tête). `--update` récrit les sorties, à relire avant de committer. Ce qui est dit hors d'un bloc n'est pas vérifié : l'essayer avant de l'écrire.

### Installation et versions (D95, D97)

Installation (D95) : ce que les programmes lisent à l'exécution est cherché par rapport à eux, à côté (`build/`) puis dans `../lib/sverd` une fois installé (`findStdDir`, `findRuntime`, `findOpenMP`, `preludeFile`, et `resourceDir` dans `CImport.cpp`) : un nouveau fichier de ce genre a sa règle `install` dans `CMakeLists.txt`, sa recherche, et son épreuve dans `test/install.sh` (lancée par `test/driver/install.sverd` et, sur des conteneurs sans LLVM, par `.github/workflows/release.yml`).

La version vient du dernier tag (`tools/version.py`, D97 ; `SVERD_VERSION` la donne là où git manque, comme dans le conteneur), redemandée à chaque commit ; elle n'est écrite que dans `lib/Driver/Version.cpp`, par CMake.

`SVERD_STATIC_LLVM` met LLVM dans les programmes ; `tools/package.sh` fait l'archive dans Ubuntu 22.04 ; une ligne `Version: patch` (`minor`, `major`) dans un commit poussé fait publier la version suivante par la CI verte (jobs `version` et `release` de `ci.yml`) : ne l'écrire que si l'auteur demande une version. Un tag `v<version>` poussé à la main publie aussi.

## Tests

### Suite de torture

Suite de torture (`test/torture/`, voir son `README.md`) : des programmes sans ligne `RUN`, que le format de `torture_format.py` compile avec sept jeux d'options ; `execute/` rend 0 et écrit la même chose partout, `modules/<cas>/main.sverd` aussi avec `--build-dir`, `reject/` est refusé avec le statut 1 et le texte de ses lignes `// error:`. `panic/` s'arrête sur un panic, avec le texte de ses lignes `// panic:`, aux quatre jeux qui gardent les contrôles debug. Un bogue corrigé y laisse un test `fix-*`.

### Exemples

Exemples (`examples/`, voir son `README.md`) : un répertoire par programme, `main.sverd` avec ses lignes `RUN`, `ref.c`, `ref.cpp`, `ref.f90` ; chacun écrit `<préfixe>_<nom>.npy`, et `examples/common/compare.py` exige que les trois références soient d'accord avec Sverd. `examples/lit.cfg.py` reprend la configuration de `test/` (features `numpy`, `gfortran`) et ajoute `%cxx` ; ce n'est pas dans `check-sverd`, la CI le lance à part.

### Organisation des tests

Tests : `test/driver` (options du pilote, `--build-dir` après chaque sorte de modification), `test/parse` (`--emit-ast`), `test/sema` (`--verify` avec commentaires `// expected-error {{...}}`), `test/hir` (`--emit-hir`), `test/codegen` (`--emit-llvm`), `test/exec` (compile et exécute). Toute fonctionnalité arrive avec ses tests.
