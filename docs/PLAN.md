# Sverd — Plan de conception et d'implémentation d'un langage HPC sur LLVM

> **Nom** : *Sverd*, d'après Iakov Sverdlov, signataire du décret de 1918 annulant les emprunts d'État (extension `.sverd`, compilateur `sverdc`). Les versions 0.1 et 0.2 portaient le nom de travail Kern, abandonné parce qu'un autre langage le porte déjà.
>
> **Statut** : document de conception v0.3, rédigé pour être implémenté dans un autre dépôt, par une personne ou par des agents. Il remplace la v0.2 (changements en §0.1 et §0.2).
>
> **Langue du projet** : spécification en français, identifiants, messages d'erreur et code en anglais.

---

## 0. Comment utiliser ce document

- Les sections **1 à 5** décrivent *quoi* construire (vision, décisions, spécification, grammaire, exemples).
- Les sections **6 à 8** décrivent *comment* (architecture du compilateur, lowering LLVM, gains attendus).
- La section **9** est la **roadmap** : jalons M-1 à M8, chacun avec livrables et critères d'acceptation vérifiables.
- Les sections **10 à 14** couvrent les tests, la bibliothèque standard, les risques, les questions ouvertes et les références.
- Convention : **DÉCIDÉ** = tranché avec l'auteur. **DÉCIDÉ (Fortran)** = tranché par la règle d'arbitrage (§1.1). **PROPOSITION** = recommandation raisonnée, modifiable. **OUVERT** = à trancher (voir §13).

### 0.1 Changements depuis la v0.1

| Sujet | v0.1 | v0.2 | § |
|-------|------|------|---|
| Règle d'arbitrage | Aucune | Dans le doute, la sémantique de Fortran | 1.1 |
| Indices et tailles | `usize` | `isize` (signés), base 0 | 3.6 |
| Ordre des tableaux | `RowMajor` suggéré | `ColMajor` par défaut, stride externe dynamique (convention `lda`) | 3.6 |
| Affectation de tableaux | Jamais de temporaire, chevauchement = UB | Membre droit évalué avant l'écriture, temporaire si le chevauchement n'est pas exclu | 3.6 |
| Passage `Array` vers `View` | Ouvert | Implicite à l'appel | 3.6 |
| Vues et sûreté | Hors garde-fous | Mêmes garde-fous que les références, analyse de provenance | 3.4 |
| Borrow checker | Ouvert | Aucun (contrat à la Fortran), linter éventuel | 3.4 |
| `mut T` | Qualificatif de type général | Limité à la cible d'une référence, d'un pointeur ou d'une vue | 3.2 |
| Génériques | Re-résolution des appels à l'instanciation | Résolution figée à la définition, witnesses, règle de cohérence | 3.9 |
| `[[pure]]` et attributs d'effets | Émis d'après la déclaration | `pure` à la Fortran (panic permis), attributs calculés sur le code réellement généré | 3.16, 7 |
| `mustprogress` | Sur toute fonction | Seulement sur les boucles `for`, finies par construction | 7 |
| Boucles `for` | `step` avec `nuw nsw` sur l'indice | Nombre d'itérations calculé à l'entrée, pas négatifs admis | 3.13 |
| `parallel for` | Équivalent `ivdep` | Sémantique `DO CONCURRENT`, forme multi-indice, règle de localité | 3.13 |
| Threads | Ouvert | OpenMP uniquement | 3.13 |
| Contraction FMA | Ouverte | Autorisée | 3.11 |
| Ternaire et propagation d'erreur | `?:` et `?` en conflit | Ternaire conservé, propagation par `try` | 3.12 |
| Types somme | M6 | Enums simples en M1, enums à charge utile en M3b | 9 |
| Architecture | AST vers LLVM IR directement | HIR structuré entre Sema et CodeGen | 6.3 |
| ABI C par valeur | Classification System V et AAPCS64 à écrire | Thunks C compilés par Clang | 6.7 |
| Driver | Non spécifié | `-march`, bibliothèque de maths vectorielle | 6.2 |
| Expérience M-1 | Critère (4) contre (2) ≥ 10 % | Trois critères : parité, valeur par défaut, plafond des nids de boucles | 9 |
| Calendrier du socle | Environ un an-développeur | 56 à 81 semaines | 9 |

### 0.2 Changements depuis la v0.2

- **Nom** : le langage s'appelle Sverd (nom de travail précédent : Kern). Extension `.sverd`, compilateur `sverdc`, préfixe de symboles `sverd_`, préfixe de mangling `_Sv`.
- **Positionnement** : nouvelle section §1.4 (langages voisins, ce qui est propre au langage, enseignements).
- **M-1** : deux variantes ajoutées (Mojo, Chapel) et un critère de positionnement.
- **Vues** : étude des projections de Hylo avant de figer les garde-fous (M1, §13).
- **Risques** : concurrence de Mojo ajoutée (§12).

---

## 1. Vision, objectifs, non-objectifs

### 1.1 Vision

Un langage compilé en AOT, fortement typé, de la famille C pour la syntaxe. Il emprunte :

- à **Fortran** : les tableaux multi-dimensionnels, la sémantique d'aliasing (pas d'alias par défaut), l'ordre des tableaux, les boucles concurrentes ;
- à **C++** : les structs, les références, le RAII, le calcul à la compilation ;
- à **C#** : les génériques vérifiés à la définition, avec contraintes (`where`) ;
- à **Rust** : l'immutabilité par défaut et le move par défaut.

Il cible le calcul haute performance, via **LLVM**. Le principe directeur est que **le chemin rapide est le chemin par défaut** : on donne à LLVM l'information que le C++ lui cache (aliasing, forme des tableaux, effets, réductions).

**Règle d'arbitrage (DÉCIDÉ)** : quand deux sémantiques raisonnables s'opposent et qu'aucun argument ne tranche, on retient celle de **Fortran**. La syntaxe reste de la famille C. La règle a tranché en v0.2 : l'aliasing, les indices signés, l'ordre des tableaux, l'affectation de tableaux, les boucles concurrentes, la contraction flottante, le passage implicite des tableaux, l'absence de borrow checker.

### 1.2 Objectifs

1. Structs, tableaux stack et heap, fonctions, génériques, références (y compris sur un élément de tableau ou un membre de struct).
2. Typage fort : aucune conversion implicite numérique.
3. Types fonction et closures (callbacks), sans surcoût à l'exécution.
4. RAII (destructeurs déterministes) et sémantique de move.
5. Interopérabilité avec C, puis Fortran, afin d'exploiter l'écosystème existant (BLAS, LAPACK, MPI, etc.).
6. Génération de code qui exploite à fond l'optimiseur LLVM (intra et interprocédural).
7. Préparer sans l'implémenter : GPU, MLIR, parallélisme.

### 1.3 Non-objectifs (v1)

- Pas de GC.
- Pas d'exceptions.
- Pas d'héritage ni de polymorphisme à l'exécution (vtables). Le polymorphisme est statique, via les génériques.
- Pas de borrow checker, ni en v1 ni comme obligation future : contrat d'aliasing à la Fortran, garde-fous statiques simples et vérification en mode debug (§3.4).
- Pas de macros textuelles. Le préprocesseur C n'existe pas : on utilise `const fn` et les génériques.
- Pas d'interop directe avec les templates ni l'ABI C++ (passer par `extern "C"`).
- Pas de GPU en v1 (mais voir §3.17 pour les réservations de design).

### 1.4 Positionnement (état en décembre 2026)

Aucune brique de Sverd n'est nouvelle. C'est l'assemblage qui n'existe pas ailleurs.

**Voisins par l'objectif**

| Langage | Ce qui est commun | Ce qui diffère |
|---------|-------------------|----------------|
| Mojo | Kernels CPU et GPU, sûreté mémoire sans GC, construit sur MLIR. Version 1.0 en août 2026, compilateur ouvert sous Apache 2.0 | Syntaxe Python, centre de gravité IA, pas de sémantique Fortran |
| Chapel | Tableaux N-dim, boucles parallèles et réductions dans le langage. Actif (2.10 en septembre 2026, projet HPSF) | Modèle distribué (locales), runtime plus lourd, communauté restreinte |
| Fortran (flang) | La référence sémantique : aliasing, tableaux, `DO CONCURRENT`. La norme 202Y prépare des templates à exigences nommées | Syntaxe et outillage hérités, pas de génériques avant 202Y |
| Julia | Calcul scientifique, tableaux en colonnes, LLVM | JIT et GC, typage dynamique |
| SaC | Syntaxe C, sémantique tableau, cible numérique, depuis 1994 | Purement fonctionnel |
| Futhark | Tableaux, fusion, kernels parallèles | Purement fonctionnel, famille ML, limité aux kernels |
| C++ avec Kokkos | `View` à layouts, portabilité de performance | Une bibliothèque : rien n'est le défaut, l'aliasing reste manuel |

**Voisins par mécanisme**

| Mécanisme | Précédents | Remarque |
|-----------|------------|----------|
| Génériques vérifiés à la définition | Carbon (conformité nominale, spécialisation), Rust (traits, cohérence, règle de l'orphelin), Go (conformité structurelle, méthodes dans le paquet du type), Fortran 202Y | La surcharge libre combinée à la conformité structurelle n'a pas de précédent éprouvé |
| Sûreté sans borrow checker | Hylo (sémantique de valeur mutable, exclusivité vérifiée aux sites d'appel), Swift (exclusivité, en partie dynamique) | Hylo vérifie ce que Sverd suppose par contrat |
| `noalias` par défaut | Fortran (contrat), Rust (prouvé par le borrow checker), Zig (proposition : `noalias` par défaut avec contrôle en debug) | Sverd : contrat, garde-fous statiques, contrôle en debug |
| Calcul à la compilation dans le même langage | Zig (`comptime`), C++ (`constexpr`), D | Interprétation (a) de §3.10 |
| Import direct des headers C | Zig (`translate-c`), Swift (ClangImporter) | Même technique : Clang en bibliothèque |
| Boucles concurrentes déclaratives | Fortran (`DO CONCURRENT`), Chapel (`forall`), ISPC (`foreach`) | Sémantique reprise de Fortran (D20) |

**Et OCaml ?** La ressemblance est de surface : `let`, immutabilité par défaut, types somme et `match`, aucune conversion numérique implicite, génériques vérifiés à la définition comme les foncteurs. Elle vient de ML par l'intermédiaire de Rust. Le modèle d'exécution est à l'opposé (GC, valeurs boxées, exceptions, aucun contrat d'aliasing). OxCaml, la branche de Jane Street (modes, types non boxés, SIMD), s'en rapproche par l'autre bord.

**Ce qui est propre à Sverd** : le contrat d'aliasing de Fortran par défaut, sans vérification statique complète, dans un langage à syntaxe C doté de tableaux N-dim natifs, de génériques vérifiés et monomorphisés, de RAII, et sans GC. Public visé : ceux qui veulent la performance et la sémantique de Fortran dans un langage moderne, sans quitter l'existant C et Fortran.

**Enseignements pour le plan**

1. Mesurer contre Mojo et Chapel dès M-1 (§9, critère D).
2. Étudier les projections de Hylo avant de figer les garde-fous des vues (M1, §13).
3. Surveiller en M3 la combinaison surcharge et conformité structurelle. Repli possible : conformité nominale seule (§13).

---

## 2. Décisions actées

| ID | Sujet | Décision | Statut |
|----|-------|----------|--------|
| D1 | Syntaxe | C-like (accolades, `;`, opérateurs C) avec déclarations **nom d'abord** : `let x: T = ...;` | DÉCIDÉ |
| D2 | Mémoire | RAII, move par défaut pour les types à destructeur, pas de GC | DÉCIDÉ |
| D3 | GPU | Plus tard, mais le design le prépare (§3.17) | DÉCIDÉ |
| D4 | Interop | Oui : C, Fortran. C++ via wrappers `extern "C"` | DÉCIDÉ |
| D5 | Génériques | À la C# : paramètres de type et de valeur, contraintes `where`, **vérification et résolution à la définition**, monomorphisation. Les contraintes sont exprimées dans un « langage dans le langage » | DÉCIDÉ ; interprétation (a) : DÉCIDÉ (§13, point 2) |
| D6 | Mutabilité | **Immutable par défaut** : `let mut`, `&mut T`, `View<mut T, R>` | DÉCIDÉ |
| D7 | Implémentation | **C++** (style LLVM), CMake | DÉCIDÉ |
| D8 | Surcharge | Autorisée (fonctions, opérateurs), avec résolution tenant compte des contraintes | DÉCIDÉ |
| D9 | Exceptions | Aucune. Erreurs par valeurs (`Result`) et `panic` (abort) | PROPOSITION |
| D10 | Aliasing | `&mut T`, `&T` et vues en paramètre supposés `noalias`, vérification optionnelle en debug | DÉCIDÉ (Fortran) |
| D11 | Overflow | Signé : UB (flag `nsw`), trap en debug. Non signé : wrap, réservé aux bits et au FFI. Fonctions `wrapping_*` explicites | DÉCIDÉ (Fortran) pour le signé, PROPOSITION pour le non signé |
| D12 | Linkage | **Privé par défaut** (`internal`), `pub` pour exporter | PROPOSITION |
| D13 | Flottants | IEEE strict par défaut. Réassociation autorisée **uniquement** dans `reduce(...)` ou via attribut explicite. Contraction FMA autorisée | DÉCIDÉ (2026-12-12, point 6 de §13) ; contraction : DÉCIDÉ (Fortran) |
| D14 | Backend | LLVM, pointeurs opaques (`ptr`). Version : dernière stable au démarrage (LLVM 23 en décembre 2026), figée dans CMake | PROPOSITION |
| D15 | Parser | Descente récursive écrite à la main, Pratt pour les expressions | PROPOSITION |
| D16 | Arbitrage | Dans le doute, la sémantique de Fortran (§1.1) | DÉCIDÉ |
| D17 | Indices et tailles | `isize` (signés) pour les indices, extents et longueurs. Base 0 | DÉCIDÉ (Fortran) ; base 0 : DÉCIDÉ (§13.1) |
| D18 | Ordre des tableaux | `ColMajor` par défaut, `RowMajor` explicite | DÉCIDÉ (Fortran) |
| D19 | Affectation de tableaux | Le membre droit est évalué entièrement avant l'écriture | DÉCIDÉ (Fortran) |
| D20 | Boucles concurrentes | `parallel for` a la sémantique de `DO CONCURRENT`. Threads via OpenMP uniquement | DÉCIDÉ (Fortran) |
| D21 | Tableaux en argument | Un `Array` passé à un paramètre `View` est converti implicitement | DÉCIDÉ (Fortran) |
| D22 | Borrow checker | Aucun. Linter optionnel possible en v2 | DÉCIDÉ (Fortran) |
| D23 | IR intermédiaire | HIR typé et structuré entre Sema et CodeGen (§6.3) | PROPOSITION |
| D24 | Cohérence des concepts | Un seul jeu de witnesses par couple (concept, type) dans le programme, règle de l'orphelin (§3.9) | PROPOSITION |
| D25 | Clang en bibliothèque | `import c` et ABI C par valeur (thunks) passent par les bibliothèques Clang (§6.7). `import c` fait (M5, morceau 3) : `sverdc` est lié à `libclang-cpp` | PROPOSITION |
| D26 | Garde-fous des vues | Règles ad hoc de §3.4 (provenance locale, quatre règles), pas de projections à la Hylo (§13, point 15) | DÉCIDÉ |
| D27 | Conformité aux concepts | Hybride : structurelle par défaut, `impl Concept<T> for T` explicite comme adaptateur (§3.9 ; §13, point 3) | DÉCIDÉ |
| D28 | `Copy` | Concept prédéfini, sans fonction à fournir, satisfait par tout type qui n'est pas move-only (§3.5, §3.9 ; §13, point 16) | DÉCIDÉ |
| D29 | Concepts et emprunts | Un type qui contient une référence ou une vue ne satisfait aucun concept déclaré : un paramètre contraint par un concept est sans emprunt (§3.9 ; §13, point 17) | DÉCIDÉ |
| D30 | Contrainte d'un type associé | Écrite dans le concept (`type Real: Copy, Numeric;`), vérifiée sur chaque `impl` ; pas de contrainte au site d'usage (§3.9 ; §13, point 18) | DÉCIDÉ |
| D31 | Vue sur un pointeur brut | `View::<T, R>::from_raw(p, n0, ...)` dans `unsafe`, sans racine pour les garde-fous, contrôlée en debug (§3.6 ; §13, point 19) | DÉCIDÉ |
| D32 | Types somme | Variantes à charges positionnelles, construction qualifiée (`Option::Some(x)`), étiquette `u8` et zone commune, `Option<&T>` en un pointeur, `match` instruction à motifs plats et exhaustivité vérifiée, `try` sans conversion d'erreur (§3.12 ; §13, point 9) | DÉCIDÉ |
| D33 | Affectation d'un tableau ou d'une vue | Toujours sur les éléments, `c = b` et `x = 0.0` compris ; un `Array` prend par déplacement le résultat d'un appel ; `p = q` exige les mêmes extents (§3.6) ; un appel dont aucune déclaration ne rend un tableau (ni un paramètre de type) n'en est pas un : sa valeur remplit le tableau (`h = complex(0.0, 1.0)`) | DÉCIDÉ (Fortran) |
| D34 | Limites d'une fonction `[[pure]]` | Ni bloc `unsafe`, ni destruction d'une valeur dont le type a un `drop` (§3.16) | DÉCIDÉ |
| D35 | Localité d'un `parallel for` | Une écriture à travers une référence ou un champ d'une variable déclarée hors de la boucle est refusée, comme sur la variable (§3.13) | DÉCIDÉ |
| D36 | Réaffectation d'une vue | `v => w` : la vue désigne autre chose, aucun élément n'est copié ; `-Warray-copy` signale la copie de `a = b` (§3.6 ; §13, point 20) | DÉCIDÉ (Fortran) |
| D37 | Cohérence entre modules | Un type satisfait un concept de la même façon dans tout le programme : un `impl Concept<X> for X`, comme une fonction qui sert de témoin structurel, est dans le module du concept ou dans celui du type ; le destructeur d'un struct est dans son module (§3.14 ; précise D27) | PROPOSITION |
| D38 | Compilation séparée | `--build-dir` : un objet et une interface par module ; l'interface est le source du module sans les corps que les autres modules n'utilisent pas ; recompilation sur changement du source ou d'une interface importée (§3.14 ; §13, point 21) | PROPOSITION |
| D39 | Ordre d'évaluation | De gauche à droite, dans l'ordre écrit : opérandes, arguments, champs d'un littéral de struct (pas l'ordre de la déclaration). Dans une affectation, la valeur est calculée avant que le membre gauche soit situé : `v` avant `i` dans `a[i] = v` comme dans `a[i] += v`, que l'opérateur soit celui du langage ou du programme, et les opérandes du membre droit avant les bornes de `a[lo..hi] = b * k`. Dans `a[i]`, l'indice est calculé avant que `a` soit lu : `a[take(a)]` est un usage après move | DÉCIDÉ |
| D40 | Règle 3 et enums | Remplacer un enum à charge, move-only ou non, invalide les références vers ses charges : une référence vers la charge d'une variante ne doit pas voir les octets d'une autre | DÉCIDÉ |
| D41 | Remplacement à travers `&mut` | Affecter une valeur move-only à travers un paramètre `&mut` (ou le passer à un paramètre qui le fait) demande l'attribut `[[replaces]]` sur ce paramètre ; à l'appel, les vues et références vers l'argument meurent comme après une affectation. Une lambda ne peut pas remplacer à travers une capture ; une telle fonction n'est pas encore une valeur | DÉCIDÉ |
| D42 | `parallel for` et `&mut` de dehors | Dans le corps, une variable de dehors dont le type contient une `&mut` (référence, closure qui capture en `&mut`) est inutilisable ; exception : une `&mut` vers un tableau, pour écrire ses éléments | DÉCIDÉ |
| D43 | Taille des variables locales | Avertissement localisé pour une variable locale de plus de 1 MiB ; pas d'erreur | DÉCIDÉ |
| D44 | Visibilité des champs | Un champ est privé au module de son struct, sauf `pub` : ni lecture, ni écriture, ni littéral depuis un autre module | DÉCIDÉ |
| D45 | Sorties des garde-fous | `swap(&mut u, &mut v)` du prélude échange deux vues et ce que le compilateur en sait ; `x.split_at(k, d)` coupe le long de la dimension `d` (moitiés `Strided` si ce n'est pas la dernière) ; deux indices ou sections sont disjoints quand ils sont la même expression à des constantes près (`a[..k]` et `a[k + 1..]`, colonnes `j` et `j + 1`) | DÉCIDÉ |
| D47 | Valeur des variantes | Une variante d'un enum sans charge peut donner sa valeur (`Green = 5`), les suivantes continuent de un en un ; `i32`, valeurs distinctes. Un enum C nommé de 32 bits s'importe en enum Sverd, ses énumérateurs aussi en constantes | DÉCIDÉ |
| D48 | Plusieurs réductions | Plusieurs clauses `reduce(op: ...)` devant un même `for`, une opération par clause (§3.13 ; §13, point 33) | DÉCIDÉ (2026-12-12) |
| D49 | Threads de `parallel for` | Option `-fthreads`, éteinte par défaut ; `llvm::OpenMPIRBuilder` et `libomp` ; seuil simple sur le nombre d'itérations (§3.13 ; §13, point 34) | DÉCIDÉ (2026-12-12) |
| D50 | Sorties de boucle | `break` et `continue` refusés dans un `parallel for` et dans un `reduce(...) for` : toutes les itérations vont au bout (§3.13 ; §13, point 35) | DÉCIDÉ (2026-12-12) |
| D51 | `where` sur un struct | Vérifié à chaque endroit où une instance est nommée, comme la clause d'une fonction à un appel ; un générique qui nomme `Num<U>` énonce lui-même la contrainte ; les fonctions de l'`impl` du struct l'ont d'office (§3.9 ; §13, point 37) | DÉCIDÉ (2026-12-13) |
| D52 | `impl` générique d'un concept | `impl<T> C<S<T>> for S<T> where T: C` : pour les instances d'un struct ou d'un enum générique qui ont le motif écrit (`Pair<T>`, `Result<T, f64>`), et pour les tableaux et pointeurs (`[N]T`, `*T`), deux `impl` d'un concept n'ayant aucun type en commun ; il donne lui-même chaque exigence ; `where` sur un `impl`, contraintes seulement (§3.9 ; §13, point 38) | DÉCIDÉ (2026-12-13) |
| D53 | Conditions sur les types | `sizeof(T)` (`isize`) et `is_copy<T>` (`bool`), expressions constantes sur un type quelconque, admises dans les `where` et partout ailleurs ; calculées quand le type est connu (§3.9 ; §13, point 39) | DÉCIDÉ (2026-12-13) |
| D54 | *Unroll-and-jam* | Allumé à `-O3` (`-f[no-]unroll-and-jam`), facteur 2, sur les paires que CodeGen juge utiles ; fait par la passe de LLVM avant le vectoriseur (§9, M7 ; §13, point 40) | DÉCIDÉ (2026-12-13) |
| D55 | `extern "fortran"` | Bloc de déclarations ; symbole en minuscules suivi de `_` ; paramètres par référence ou pointeur exigés ; un `*u8` est un `CHARACTER` dont la longueur cachée suit les arguments, donné par un littéral (§3.15 ; §13, point 41) | DÉCIDÉ (2026-12-13) |
| D56 | Pointeur et strides d'une vue | `as_ptr()`, `as_mut_ptr()`, `stride(d)` sur `Array` et `View` ; `stride(1)` est le `lda` (§3.15 ; §13, point 41) | DÉCIDÉ (2026-12-13) |
| D57 | `Zero` et `Numeric` du prélude | `concept Zero<T> { fn zero() -> T; }` et `concept Numeric<T> requires Copy<T>, Zero<T>` (`+`, `*`) sont déclarés partout ; `Zero` a un `impl` pour chaque type numérique du langage ; un programme peut déclarer un concept du même nom, qui prend alors le nom chez lui (§3.9 ; §13, point 42) | PROPOSITION |
| D58 | Arithmétique de pointeurs | `p.offset(n)` sur `*T` et `*mut T`, `n: isize` en éléments, dans `unsafe`, sans contrôle : le résultat doit rester dans le même objet (§3.4 ; §13, point 42) | PROPOSITION |
| D59 | `impl` d'un concept pour tout type | `impl<T> C<T> for T where ...` : le seul `impl` de son concept ; un type satisfait alors `C` si et seulement si la clause tient (§3.9 ; §13, point 43) | PROPOSITION |
| D60 | Exigence générique d'un concept | `fn fold<A>(x: &T, init: A, f: fn(A, f64) -> A) -> A;` : paramètres propres, de type ou de valeur, contraints par sa clause `where` (concepts et `Copy`) ; satisfaite par une fonction générique de même forme qui n'en demande pas plus, dans un `impl` ou non (§3.9 ; §13, point 44) | DÉCIDÉ (2026-12-14) |
| D61 | Satisfaction structurelle par une fonction générique | `fn show<V>(x: &Pair<V>) -> i32 where V: Show` fait de `Pair<X>` un `Show` dès que `X` satisfait la clause ; dans un générique, `Pair<U>` et `[2]U` de même, les témoins étant cherchés pour chaque instance (§3.9 ; §13, point 45) | PROPOSITION |
| D62 | Receveur d'un appel `x.f(...)` | `x.f(y)` passe `&x` ou `&mut x` quand `x` est une place qu'aucun `f` ne prend telle quelle et qu'un `f` prend par référence ; les autres arguments ne sont jamais empruntés (§3.7 ; §13, point 46) | DÉCIDÉ |
| D63 | Destructeur d'un struct générique | `fn drop<T>(x: &mut Box<T>)` est le destructeur de toutes les instances de `Box` : les paramètres du struct, dans leur ordre, avec une clause `where` qui ne demande rien de plus que celle du struct ; pas de destructeur pour une seule instance (§3.5 ; §13, point 47) | DÉCIDÉ |
| D64 | Opérateur générique | `fn operator+<T>(a: V2<T>, b: V2<T>) -> V2<T> where T: Numeric` : les opérandes donnent les paramètres ; un opérateur non générique passe avant ; clause `where` sans `fn(...)` (§3.7 ; §13, point 48) | DÉCIDÉ |
| D65 | `const fn` générique | Une `const fn` peut avoir des paramètres de type et de valeur ; l'interpréteur l'instancie à la demande. Un concept déclare `const fn` les exigences qu'une `const fn` générique peut appeler (`concept Add2<T> { const fn add(a: T, b: T) -> T; }`) ; le témoin de chaque type est alors une `const fn` ou un opérateur du langage, vérifié à la définition (§3.10 ; §13, point 49) | DÉCIDÉ (2026-12-14) |
| D66 | Appel d'une exigence sur un type connu | `total(&v)` et `X::zero()` appellent ce que le type donne au concept par un `impl`, y compris dans un générique pour un type fait de ses paramètres ; une fonction du programme passe avant (§3.9 ; §13, point 51) | DÉCIDÉ |
| D67 | Concept à plusieurs paramètres | Le premier paramètre est le type qui satisfait le concept, les autres (types ou valeurs) sont donnés avec lui : `concept Mul<T, Rhs>`, `impl Mul<Mat, Vec> for Mat`, `where M: Mul<V>` ; pas de valeur par défaut (§3.9 ; §13, point 52) | DÉCIDÉ |
| D68 | Vue et `Array` génériques sur le rang | `View<T, R>` avec `R: isize` paramètre de valeur ; le rang est opaque dans le générique : `len`, `extent(d)`, affectation de tableaux, passage à un autre générique, pas d'indexation ; une instance par rang (§3.9 ; §13, point 53) | DÉCIDÉ |
| D69 | Boucle sur les éléments | `for x in v` visite les éléments d'un `Array` ou d'une `View` de tout rang, premier indice le plus rapide ; `x` est une copie, immuable ; `reduce` et `parallel` s'y appliquent (§3.8 ; §13, point 54) | DÉCIDÉ |
| D70 | `Array::<T, R>::like(v)` | Un tableau neuf aux extents de `v`, `Array` ou `View` de même rang et d'élément quelconque : l'`allocate(a, mold=v)` de Fortran ; écrit dans la bibliothèque depuis D101 (§3.6, §3.9 ; §13, point 55) | DÉCIDÉ |
| D71 | Expression de tableaux comme valeur | `let r = a + 2.0 * b;` et `return a + b;` créent un `Array` aux extents des opérandes, en un seul nid ; nulle part ailleurs (pas en argument) : toute allocation du tas a un nom dans le source (§3.6 ; §13, point 56) | DÉCIDÉ |
| D72 | Masques et réductions de tableaux | Comparaisons, `&&`, `||`, `!` et `c ? x : y` s'appliquent élément par élément dans une expression de tableaux (`x = y > 0.0 ? sqrt(y) : x`, le `where` de Fortran) ; `any`, `all`, `count` réduisent une telle expression sans créer de tableau (§3.6 ; §13, point 57) | DÉCIDÉ |
| D73 | Réductions numériques de tableaux | `sum`, `product`, `minval`, `maxval` d'une expression de tableaux, sans tableau créé, ordre des éléments non dit (§3.6 ; §13, point 58) | DÉCIDÉ |
| D74 | Fonctions élément par élément | `[[elemental]]` : une fonction de valeurs copiées, pure, appliquée à chaque élément quand elle reçoit des tableaux dans une expression de tableaux, comme `ELEMENTAL` en Fortran (§3.6 ; §13, point 58) | DÉCIDÉ |
| D75 | Instruction `where` | `where m { x = sqrt(a); } else { x = 0.0; }` : des affectations de tableaux qui n'écrivent, et ne calculent, que les éléments que garde le masque ; le masque est un tableau ou une vue de `bool` qui a un nom, rien n'est alloué derrière l'instruction (§3.6 ; §13, point 58) | DÉCIDÉ |
| D76 | `break` dans un nid multi-indice | Dans `for j in 0..n, i in 0..m`, `break` quitte la boucle la plus interne, celle de `i` ; `continue` passe à son itération suivante (§3.13 ; §13, point 59) | DÉCIDÉ |
| D77 | `One` et `Ordered` | Concepts du prélude : `One<T> { fn one() -> T; }` et `Ordered<T> requires Copy<T> { fn operator<(a: T, b: T) -> bool; }` ; `product` part de `one()` par `operator*`, `minval` et `maxval` comparent par `operator<` depuis le premier élément, un tableau vide étant un panic en debug (§3.6 ; §13, point 59) | DÉCIDÉ |
| D78 | `from_raw_like` | `View::<T, R>::from_raw_like(p, v)`, dans `unsafe` : la vue de la mémoire en `p` aux extents de `v`, pendant de `Array::<T, R>::like(v)` ; seule forme de `from_raw` quand le rang est un paramètre (§3.6, §3.9 ; §13, point 59) | RETIRÉ par D101 |
| D79 | `match` sur un paramètre de valeur | `match R { 1 => { ... } 2 => { ... } _ => { ... } }` : dans le bras d'un littéral le paramètre vaut ce nombre (une `View<T, R>` s'y indexe comme une `View<T, 2>`), chaque instance ne garde que son bras ; le `select rank` de Fortran 2018, pour tout paramètre de valeur (§3.9, §3.12 ; §13, points 53 et 59) | DÉCIDÉ |
| D80 | Lecture et écriture brutes | `p.read()` sur `*T` ou `*mut T` rend la valeur en la sortant du pointeur (un move sans trace : la mémoire est tenue pour vide ensuite) ; `p.write(v)` sur `*mut T` range `v` sans détruire ce qui s'y trouvait ; les deux dans `unsafe`, `write` étant une instruction. Ce dont un conteneur est fait (`List<T>`, `String`) | DÉCIDÉ |
| D81 | Chaînes | `String` (propriétaire, move-only, extensible) et `str` (vue copiable d'octets) ; les deux sont de l'UTF-8 toujours valide : une chaîne ne se fait que d'un littéral, d'une autre chaîne ou par une fonction qui vérifie (`str::from_utf8`). Types du prélude, champs privés (§13, point 12) | DÉCIDÉ |
| D82 | Littéral chaîne | `"abc"` est un `str` ; il est un `*u8` terminé par un octet nul là où un `*u8` est attendu, et en argument variadique d'une fonction C | DÉCIDÉ |
| D83 | Chaînes interpolées | `$"x = {x:F3}"` est une `String` ; chaque trou est une expression d'un type qui satisfait `Format` (ou un `str`), avec une largeur et un format à la .NET (`{x,8:F3}`) ; `{{` et `}}` pour les accolades. Pas de fonctions variadiques | DÉCIDÉ |
| D84 | `for` sur un itérateur | `for x in it` vaut pour toute valeur qui a un `next(&mut It) -> Option<T>` visible à cet endroit (résolu comme un appel ordinaire, donc aussi pour un type qui emprunte) ; le prélude déclare le concept `Iterator` pour le code générique | DÉCIDÉ |
| D85 | Bibliothèque IO | Jalon M5b : modules `io` et `io::raw` écrits en Sverd, trouvés à côté de `sverdc` ; tout `unsafe` dans la bibliothèque et le runtime C, API portable (POSIX et Windows derrière les mêmes fonctions du runtime) ; erreurs en `Result<T, IoError>` ; `print` et `println` paniquent si l'écriture échoue | DÉCIDÉ |
| D86 | Noms de la bibliothèque | Un struct du programme qui porte le nom d'un struct du prélude (`List`, `Unit`) le masque dans le programme, le prélude gardant le sien ; `str` et `String`, types des littéraux, ne se masquent pas. Les fonctions du prélude s'effacent de même : là où le programme a des fonctions du nom, celles du prélude que les arguments ne peuvent pas viser ne sont pas candidates ; un nom que seul le prélude porte, pour des arguments qu'aucune de ses fonctions ne prend, se résout comme s'il était libre (exigence de concept, message de `clone`). | DÉCIDÉ |
| D87 | Chemin d'un module | `import io::raw;` importe le module `raw`, dont le fichier est `io/raw.sverd` (à côté du fichier qui importe, dans un répertoire `-I`, puis dans le répertoire `std` de la bibliothèque, à côté de `sverdc`) ; ce fichier commence par `module io::raw;`. Le nom du module est le dernier composant : c'est lui qui qualifie (`raw::open`), qui nomme l'interface et les symboles, et deux modules d'un programme n'ont pas le même. Le chemin ne dit que le répertoire. | DÉCIDÉ |
| D88 | Temporaire emprunté | `&make()`, et le receveur `make().get()` quand `get` prend une `&` : la valeur est rangée dans une variable faite devant l'instruction, qui vit jusqu'à la fin du bloc. En lecture seule (`&mut` reste refusé), évaluée dans l'ordre du source et seulement si son opérande l'est ; ce qui s'y réfère ne sort pas du bloc (§3.4). Pas de conversion implicite de `String` en `str` (§3.7 ; §13, point 64) Un tableau temporaire s'utilise de même en place, en lecture : `make().len()`, `make()[2]`, `make()[1..3]`, `make().view()`, `make().c.view()` ; `view_mut`, `as_ptr` et `split_at` d'un temporaire restent refusés | DÉCIDÉ |
| D89 | Complexes | `complex<f32>` et `complex<f64>` sont un struct générique de la bibliothèque, `complex<T> where T: Float` (`Float` : `f32`, `f64`, concept scellé), à champs `re` et `im`, donc à la disposition de `_Complex` de C99 ; opérateurs `+ - * /`, `==`, avec un réel d'un côté, `conj`, `norm2`, `modulus`, `Zero`, `One`, `Format`, `Plain` (`complex128` et `complex64` de NumPy). Passage à C et à Fortran : M6 (§13, point 65) | DÉCIDÉ (confirmé par l'auteur le 2026-12-15) |
| D90 | Vue brute avec strides | `View::<T, R>::from_raw_strides(p, extents..., strides...)` : les strides du layout après les extents (`lda` d'une matrice, `incx` d'un vecteur `Strided`), dans `unsafe`, contrôle debug `stride >= éléments d'avant` (§3.6 ; §13, point 66) | DÉCIDÉ (confirmé par l'auteur le 2026-12-15) |
| D91 | Module `linalg` | Wrappers de BLAS et LAPACK sur des vues ; concept `Blas` (quatre types, `Real` associé) dont les exigences sont l'API ; extents faux : panic ; échec numérique : `Result<_, LinalgError>` (§3.15 ; §13, point 67) | DÉCIDÉ (confirmé par l'auteur le 2026-12-15) |
| D92 | Tuilage des nids (`-ftile`) | Voie A de l'étude (`docs/MLIR.md`) : une passe sur le HIR concret, avant CodeGen, coupe en tuiles les nids parfaits qui relisent un bloc d'un tableau à chaque tour d'une boucle autour (`a[i, k]` sous `j` dans un produit de matrices) et met les boucles sur les tuiles autour du nid. Légal sans analyse de dépendances : aucun tableau écrit n'a à la fois une boucle tuilée et une boucle avant elle hors de sa clé (les variables qui indicent tous ses accès, avec le même décalage). Chaque élément est calculé dans l'ordre du source : résultat identique au bit près. La boucle la plus interne a des tuiles de longueur fixe et un second nid pour le reste : c'est ce qui permet à LLVM de garder l'*unroll-and-jam* (D54) dans les tuiles. Éteint par défaut et expérimental tant qu'aucun temps n'a été mesuré (§9, M7 ; §13, point 69) | DÉCIDÉ en route (2026-12-15), à confirmer par l'auteur |
| D93 | Outils d'édition (M9) | Commencés avant la fin de M7, qui attend des mesures. Le serveur de langage est dans ce dépôt, en C++, sur les bibliothèques du compilateur. Coloration : Tree-sitter est la grammaire de référence (`editors/tree-sitter-sverd`, Neovim et Emacs), avec une grammaire TextMate pour VS Code et un fichier de syntaxe pour Vim, écrits à part ; `editors/check.py` les compare au compilateur | DÉCIDÉ (2026-12-16) |
| D94 | Bibliothèque numérique | Quatre modules écrits en Sverd, `random`, `sort`, `fft`, `stats` (§11). Le facteur `1/n` d'une FFT est dans l'inverse seul ; `sort` n'est pas stable (il n'alloue rien), `argsort` l'est ; les NaN vont à la fin ; la variance et la covariance sont divisées par `n - 1` ; un argument impossible est un panic (§13, point 72) | DÉCIDÉ (2026-12-16), interface approuvée par l'auteur |
| D95 | Installation | Version 0.1.0. `cmake --install` pour une machine qui a LLVM ; pour les autres, une archive `.tar.xz` (x86-64 et AArch64) où LLVM, Clang et la bibliothèque C++ sont dans les programmes (`SVERD_STATIC_LLVM`), construite dans Ubuntu 22.04 : il ne faut que la glibc 2.35 et un compilateur C pour l'édition de liens. Les programmes trouvent le reste par rapport à eux (`../lib/sverd`), l'archive se pose donc n'importe où. Un tag `v<version>` publie (§13, point 73) | DÉCIDÉ en route (2026-12-17), demandé par l'auteur |
| D96 | Guide du langage | `docs/guide` : dix chapitres courts en français, plus « venir de Fortran » et « venir de C++ », installés avec `sverdc`. Chaque programme d'une page est compilé (à `-O0` et `-O2`) et exécuté par `test/guide.py`, et ce qu'il écrit, erreurs et panics compris, est comparé à ce que la page montre. Le guide enseigne ; ce plan reste la spécification | PROPOSITION |
| D97 | Versions | La version vient du dernier tag git (`tools/version.py`) : `0.2.0` sur le tag `v0.2.0`, `0.2.1-dev.3+1a2b3c4` trois commits plus loin ; `sverdc`, l'archive et les fichiers des éditeurs ont la même. Une ligne `Version: patch`, `minor` ou `major` dans le message d'un commit demande une publication : la CI verte sur `main`, elle calcule le numéro, fait et essaie les archives, pose le tag et publie. Sans cette ligne, rien n'est publié | PROPOSITION (approuvée par l'auteur le 2026-12-17) |
| D98 | Langage ou bibliothèque | Ce qui peut être en bibliothèque y est ; ce qui ne le peut pas est dans le langage (règle de l'auteur). Une construction nouvelle du langage dit pourquoi une bibliothèque ne suffit pas (§13, point 74) | DÉCIDÉ (2026-12-17) |
| D99 | Fonctions mathématiques déclarées | Elles sont dans le prélude (`lib/Driver/Math.inc`), sans corps : un bloc `extern "llvm"` nomme un intrinsic, `extern "libm"` une fonction de la libm (suffixe `f` en `f32`), `const fn` celles qu'IEEE 754 arrondit exactement. Ces deux blocs sont réservés à la bibliothèque. `abs`, `min` et `max` restent au compilateur. Un bloc `extern`, forme déjà dans le langage, remplace l'attribut `[[intrinsic]]` prévu. Dix-huit fonctions de plus (`atan2`, `tanh`, `round`, `erf`...) | DÉCIDÉ (2026-12-17) |
| D100 | Paramètre `[[fused]]` | Sur un paramètre `View<T, R>` : l'argument peut être une expression de tableaux, et la fonction est alors faite à l'endroit de l'appel, chaque élément étant calculé là où elle le lit, sans tableau intermédiaire. `sum`, `product`, `minval`, `maxval`, `any`, `all` et `count` sont écrites ainsi dans la bibliothèque, et une fonction du programme (`norm`, `trace`) peut l'être (§3.6 ; §13, point 75) | DÉCIDÉ (2026-12-17) |
| D101 | Tailles dans un tableau | `Array::<T, R>::new(e)` et `View::<T, R>::from_raw(p, e)` prennent aussi leurs tailles dans un `[R]isize`, quel que soit `R` ; `extents(v) -> [R]isize` (bibliothèque) donne celles d'un tableau ou d'une vue. `Array::<T, R>::like(v)` est une fonction de la bibliothèque, `from_raw_like` est retiré : `from_raw(p, extents(v))` (§3.6, §3.9 ; §13, point 76) | DÉCIDÉ (2026-12-17) |
| D102 | `std::drop` en fonction ordinaire | `fn drop<T>(x: T) { }` dans la bibliothèque : prendre une valeur suffit à la détruire. Elle ne s'appelle que `std::drop(x)`, le nom seul étant celui des destructeurs (§3.5 ; §13, point 77) | DÉCIDÉ (2026-12-17) |
| D103 | Flux, sans async dans le langage | Une source d'octets est un type qui satisfait le concept `Source` (`read`, bloquant, 0 à la fin), un puits le concept `Sink` (`write_all`, `finish`) ; `Reader<S>` et `Writer<K>` s'écrivent au-dessus. Attendre plusieurs choses à la fois est le travail de threads du runtime, cachés dans la bibliothèque : ni `async`, ni `await`, ni futures (M5c ; §13, point 78) | DÉCIDÉ (2026-12-17) |
| D104 | `std::` | `std::sum(a)`, `std::List<T>`, `std::sqrt(x)` : la bibliothèque du prélude se nomme comme un module que tout fichier importe, et ce chemin la désigne quoi que le programme déclare sous le même nom (D86 : sans chemin, le nom du programme passe devant). Un module ou un type du programme nommé `std` passe avant (§13, point 77) | DÉCIDÉ (2026-12-19) |
| D105 | Collections | Dans la bibliothèque du prélude, sans `import` : `Map<K, V>` et `Set<T>` (table de hachage, clé `Key` : entiers, `bool`, `String`, ou un type du programme par `impl Key<P> for P`), `Deque<T>`, `Heap<T>` (file de priorité, le plus petit d'abord), `BitSet`. Écrites en Sverd au-dessus de `List` ; un nom du programme les masque (D86), `std::Map` les retrouve (D104) (§13, point 79) | DÉCIDÉ (2026-12-20) |
| D106 | Échange des boucles d'un `parallel for` | À `-O3` (`-f[no-]interchange`), sans les contrôles debug : dans un nid parfait de `parallel for` sans `reduce`, chaque variable va avec la dimension qu'elle indice le plus souvent, et les boucles sont triées de la dernière dimension (dehors) à la première (dedans), ordre stable. Légal sans analyse de dépendances (D20) ; chaque élément est calculé comme dans le source, résultat identique au bit près. Seuls les tableaux et vues en colonnes comptent ; corps sans appel (§3.13 ; §9, M7 ; §13, point 80) | DÉCIDÉ en route (2026-12-21), à confirmer par l'auteur |
| D107 | `parallel for` imbriqué | Permis, jamais partagé entre threads : avec `-fthreads`, seul le `parallel for` le plus extérieur l'est. Un `parallel for` écrit dans le corps d'un autre n'affirme que l'indépendance de ses tours, pour la vectorisation ; un `parallel for` d'une fonction appelée depuis la région s'y exécute sur un seul thread (région imbriquée, réglage par défaut d'OpenMP). Une boucle extérieure trop courte pour les threads se traite par la forme à plusieurs indices : les boucles suivantes du nid partagent alors leurs itérations avec elle, à la manière de `collapse` (§3.13 ; §9, M7 ; §13, point 81) | DÉCIDÉ (2026-12-21) |
| D108 | Mémoire possédée par une valeur lue en `&T` | Le contrat de D10 couvre aussi la mémoire qu'une valeur possède (le bloc d'une `List`, les lignes d'une `List<List<T>>`) : tant qu'une fonction la lit à travers un paramètre `&T` ou `View<T, ...>`, rien ne l'écrit, ni la fonction, ni le code Sverd qu'elle appelle. Le code d'un autre langage (C, Fortran) est hors du contrat. CodeGen en fait des portées d'alias (`!alias.scope`, `!noalias`) ; `[[may_alias]]` les retire (§3.4 ; §6.7 ; §13, point 82) | DÉCIDÉ (2026-12-21) |
| D109 | Fusion des nids de boucles | À `-O3` (`-f[no-]fuse`), sans les contrôles debug, dans le HIR (voie A de `docs/MLIR.md`) : deux nids parfaits consécutifs, de même profondeur et de mêmes pas, n'ayant entre eux que des déclarations de vues, d'extents et de tableaux neufs, dont tout élément écrit par l'un et touché par l'autre l'est par les deux aux mêmes indices (les variables des boucles, chacune une fois, au même rang), dans des tableaux d'origine connue (paramètre ou `Array` fait dans la fonction, par des vues entières ou des sections à bornes basses constantes). Un stencil, dont le second nid lit les voisins de ce que le premier écrit (indices le long de la dimension de la boucle externe : sa variable plus une constante, dans les deux nids), fusionne les boucles externes, le premier nid quelques tours en avance (prologue, nid fusionné, épilogue) ; à une boucle, par blocs de 512 tours, chaque boucle d'un bloc restant vectorisée ; avec `-fthreads`, pas quand un des deux est un `parallel for`. Bornes comparées à l'exécution quand elles diffèrent à l'écriture. Pour que les deux nids soient dans la même fonction, les petites fonctions qui n'en appellent aucune sont d'abord mises en ligne dans le HIR, là où l'appelant sait ses arguments séparés comme l'appelé les supposait (D10). Résultat identique au bit près (§3.6 ; §9, M7 ; §13, point 83) | DÉCIDÉ (2026-12-21), mise en œuvre à confirmer par l'auteur |
| D110 | Reste des boucles vectorisées par 8 | Le pipeline LLVM de `sverdc` vectorise aussi le reste d'une boucle vectorisée par 8 éléments ou plus, entrelacement compris (`epilogue-vectorization-minimum-VF` à 8, 16 par défaut dans LLVM) : sans cela, un corps trop grand pour être entrelacé (stencil 5 × 5 en `f32` sur AVX2) laisse jusqu'à 7 tours élément par élément, chacun aussi long qu'un tour vectoriel. Mesuré sur Zen 3 : stencil 5 × 5 `f32` de `examples/stencil-generic`, lignes de 60, 1,744 → 1,139 ns par point (gcc : 1,164) ; `bench/run.py`, `stencil` −10 % en petit, −3 % en grand, les autres noyaux inchangés à l'octet près (§13, point 84) | DÉCIDÉ (2026-12-21) |
| D111 | Arithmétique sur les paires entrelacées | Après le vectoriseur de boucles de LLVM, une passe de `sverdc` (`InterleavePairsPass`, `lib/CodeGen/Interleave.cpp`) refait sur les paires telles qu'elles sont rangées ce que le vectoriseur calcule sur les parties réelles et imaginaires séparées (`complex<T>`, et toute paire de flottants côte à côte) : même opération des deux côtés, soustraction et addition mêlées (`vfmaddsub`), facteur lu des deux côtés (`vmovddup`), un côté négatif (conjugué) ; chaque mélange reste dans sa paire. Chaque élément fait les mêmes opérations dans le même ordre (une opération qui commute peut voir ses opérandes échangés) : sans contraction, résultat identique au bit près ; avec, `contract` (§3.11) peut fusionner un autre produit. Ce qui ne s'y prête pas reste tel quel. Mesuré sur Zen 3, en ns par élément : `y += a * b` en `complex<f64>` 1,57 → 0,74 (gcc 0,75), `x = k * x` 1,07 → 0,30 (gcc 0,45), en `complex<f32>` 0,68 → 0,26 et 0,37 → 0,15 ; stencil complexe de `examples/stencil-generic` 4,81 → 3,02 ns par point (gcc 3,80) ; `fft::forward` −35 à −38 % sur les puissances de 2 ; `bench/run.py` inchangé à l'octet près. Réductions : la mise à jour d'une variable de `reduce` par un opérateur du programme qui opère champ par champ réassocie chaque champ (§3.13), et la passe fait des sommes des parties réelles et imaginaires une seule récurrence sur les paires, séparée après la boucle ; `s += a[i] * b[i]` en `complex<f64>` 1,33 → 0,54 ns par élément (gcc 0,89, clang 0,75, tous deux avec `-fassociative-math`), en `complex<f32>` 1,33 → 0,27 (gcc 0,76, clang 0,42) (§13, point 85) | DÉCIDÉ (2026-12-21) |
| D46 | Flottants, précisions | IEEE strict hors `reduce` ; la contraction FMA traverse les instructions (flag `contract` par opération, comme gfortran) ; le signe du zéro de `min(0.0, -0.0)` n'est pas spécifié ; les non signés bouclent | DÉCIDÉ |

---

## 3. Spécification du langage

### 3.1 Lexique

- Source UTF-8. Commentaires `// ...` et `/* ... */` (imbriqués autorisés).
- Identifiants : `[A-Za-z_][A-Za-z0-9_]*` (extension Unicode plus tard). `_` seul est réservé (motif joker de `match`).
- Littéraux entiers : `42`, `0xFF`, `0b1010`, `1_000_000`, avec suffixe de type optionnel (`42u8`, `7isize`). Par défaut `isize` s'il n'est pas contraint par le contexte (PROPOSITION).
- Littéraux flottants : `1.0`, `1e-9`, `2.5f32`, `3.0f64` (par défaut `f64` s'il n'est pas contraint par le contexte).
- Chaînes : `"abc\n"` de type `*u8` (pointeur constant terminé par NUL, pour l'interop C).
- Mots-clés réservés : `fn let mut const struct enum impl concept requires where import module pub extern unsafe return if else while for in parallel reduce step break continue match try as true false type kernel`.
- Opérateurs : `+ - * / % & | ^ ~ ! << >> && || == != < <= > >= = += -= *= /= %= &= |= ^= <<= >>= .. ..= -> => :: . , ; : ? @`.

### 3.2 Types

| Catégorie | Types |
|-----------|-------|
| Entiers | `i8 i16 i32 i64 u8 u16 u32 u64 isize usize`. `isize` est le type des indices, extents et longueurs. `usize` sert au FFI (`size_t`) et aux manipulations de bits |
| Flottants | `f16 bf16 f32 f64` (+ `f128` optionnel plus tard) |
| Autres scalaires | `bool`, `void` (absence de valeur de retour) |
| Complexes | `complex<f32>`, `complex<f64>` (layout identique à C99 `_Complex`) |
| Pointeurs bruts | `*T` (constant) et `*mut T` (mutable), utilisables seulement dans `unsafe` et pour le FFI ; `p.offset(n)` avance de `n` éléments (D58) ; `p.read()` et `p.write(v)` sortent une valeur d'un pointeur ou l'y rangent sans rien détruire (D80) |
| Références | `&T` (lecture seule), `&mut T` (lecture-écriture) |
| Tableaux stack | `[N]T`, `N` expression constante `isize` positive ou nulle, valeur Copy si `T` est Copy |
| Tableaux heap | `Array<T, R>` (propriétaire, rang `R` constant, RAII) |
| Vues | `View<T, R, Layout = ColMajor, Space = Host>` (non propriétaire, avec strides) |
| Fonctions | `fn(A, B) -> C` (pointeur de fonction compatible C) |
| Closures | Un type anonyme unique par lambda (voir §3.8) |
| Structs | `struct S { a: T, ... }`, layout C par défaut, champs dans l'ordre |
| Enums | `enum E { A, B(T) }` (voir §3.12) |
| Génériques | `S<T, N>` |

Règles :

- **Aucune conversion implicite** entre types numériques. Le cast est explicite : `x as f64`. Les littéraux sont inférés à partir du contexte attendu.
- **`mut` marque la cible**, pas la valeur : il n'apparaît que dans `&mut T`, `*mut T` et comme premier argument d'une vue, `View<mut T, R>`. Écrire `mut T` ailleurs (variable, champ, paramètre, retour, élément de tableau) est une erreur. La mutabilité d'une valeur vient de sa liaison (`let mut`).
- **Coercions implicites**, les seules du langage (aucune ne touche une valeur numérique) : `&mut T` vers `&T` ; `View<mut T, ...>` vers `View<T, ...>` ; layout statique vers `Strided` ; `Array` vers vue à l'appel (§3.6).
- **Déduction** : un paramètre de type ne se lie jamais à `mut U`. Face à un argument `View<mut f64, 1>`, le paramètre `View<T, 1>` déduit `T = f64`. La généricité sur la mutabilité n'existe pas en v1 (on écrit deux surcharges).
- Pas de `null` pour les références. L'optionnel passe par `Option<T>` (voir §3.12).

### 3.3 Mutabilité

- `let x: T = e;` : liaison immuable. `let mut x: T = e;` : liaison mutable.
- La mutabilité d'un struct ou d'un tableau stack suit celle de la liaison.
- Pour une référence ou une vue, la mutabilité est dans le **type** : `&mut T`, `View<mut T, R>`. Une liaison immuable de type `View<mut T, 1>` permet d'écrire dans les éléments, mais pas de réassigner la vue.
- Redéclarer un nom dans le même scope est une erreur. Le shadowing dans un scope imbriqué est permis.

### 3.4 Références, vues et aliasing

- `&x` et `&mut x` prennent la référence d'une *place* (variable, champ, élément de tableau, déréférencement) : `&a[3]`, `&mut s.pos`.
- Une référence est **non nulle, alignée et déréférençable** (`nonnull`, `align`, `dereferenceable` en LLVM).
- Le déréférencement explicite est `*r`. L'accès `r.champ` et `r[i]` déréférence automatiquement.
- **Contrat d'aliasing** (D10), celui des arguments muets de Fortran. Pendant l'exécution d'une fonction, toute mémoire écrite via un paramètre `&mut` ou une vue `View<mut T, ...>` n'est accessible par aucun autre chemin, y compris les autres paramètres. Les accès en lecture seule (`&T`, `View<T, ...>`) ne chevauchent pas les écritures. Violer le contrat est un **comportement indéfini**.
- **Mémoire possédée** (D108). Le contrat couvre aussi ce que possède une valeur lue en lecture seule : tant qu'une fonction lit à travers un paramètre `&T` ou `View<T, ...>`, la mémoire que la valeur atteint par ses pointeurs (le bloc d'une `List`, chaque ligne d'une `List<List<T>>`) n'est écrite par personne, ni par la fonction, ni par le code Sverd qu'elle appelle, `unsafe` compris. Le code d'un autre langage (C, Fortran) appelé pendant la fonction est hors du contrat : il peut écrire ce qu'il atteint. Le compilateur en tire que les champs d'une telle valeur, et ceux de ce qu'une variable tient d'elle seule (`let row = g.get(u)`), ne changent pas d'une itération à l'autre (§6.7).
- C'est le chevauchement des **éléments accédés** qui compte, pas celui des plages d'adresses. Deux vues entrelacées sans élément commun (indices pairs et impairs d'un même tableau) respectent le contrat, comme en Fortran.
- Annulation locale : `[[may_alias]]` sur un paramètre supprime `noalias` pour celui-ci.
  - Précision (mise en œuvre) : un paramètre `[[may_alias]]` peut recouvrir n'importe quel autre paramètre de la fonction ; `noalias` est donc retiré de tous ses paramètres, pas du seul annoté, et une affectation de tableaux entre deux paramètres dont l'un est `[[may_alias]]` passe par un temporaire quand les sections ne se comparent pas.
- **Provenance**. Toute expression de type référence ou vue a un ensemble de *racines* (paramètres ou variables locales), calculé localement dans la fonction :
  - `&x`, `x.view()`, `x[a..b, ..]`, `&x.f`, `&x[i]` ont pour racine `x` ;
  - le résultat d'un appel a pour racines l'union de celles de ses arguments référence ou vue ;
  - un struct qui contient des vues hérite de leurs racines.
- **Garde-fous statiques** (v1), pour les références **et les vues** :
  1. Dans un même appel, deux arguments de même racine dont l'un au moins est mutable sont refusés (`f(&mut x, &x)`, `axpy(a, v, v)`). Exception : sections dont la disjonction se décide à la compilation (intervalles constants disjoints, ou borne commune syntaxiquement identique comme `v[..k]` et `v[k..]`).
  2. Une fonction ne retourne qu'une référence ou une vue dont toutes les racines sont des paramètres. Jamais une vue sur un `Array` local.
  3. Utiliser une référence ou une vue après le move ou le `drop` de sa racine est une erreur (même analyse que le use-after-move, §6.5).
  4. Les champs de type référence sont interdits en v1. Les champs de type `View` sont permis ; le struct est alors soumis aux règles 1 à 3.
- **Sorties prévues** quand le compilateur ne sait pas prouver la disjonction : `split_at(v, k)` rend deux vues disjointes de `v` ; à défaut, l'appel s'écrit dans un bloc `unsafe`, où la règle 1 n'est pas appliquée et où le programmeur répond du contrat.
- **`split_at`** (PROPOSITION) : `x.split_at(k)`, sur un `Array` ou une `View`, rend un `Split<T, R>` (ou `Split<mut T, R>`, avec le layout de `x`), struct défini par le compilateur à deux champs `left` et `right` : les vues `x[.., ..k]` et `x[.., k..]`. La coupe se fait le long de la **dernière** dimension, ce qui conserve le layout ; `x.split_at(k, d)` coupe le long de la dimension `d`, une constante, et ses moitiés sont `Strided` quand `d` n'est pas la dernière (D45). Les moitiés sont mutables quand les éléments de `x` le sont, comme pour une sous-vue ; `0 <= k <= extent` est vérifié en debug. Les deux moitiés d'un même `Split`, et tout ce qui en dérive (copies, sous-vues, nouvelles coupes), sont disjointes pour la règle 1, à condition que la variable qui tient le `Split` ne soit pas `mut`.
- **Précisions de l'implémentation** (PROPOSITION) :
  - Une racine est soit une variable (sa mémoire, ou ce qu'elle possède), soit ce qu'un paramètre référence ou vue a reçu de l'appelant. Seul le second cas peut être retourné : `&x` ou `a.view()` sur un paramètre passé **par valeur** est refusé comme pour une variable locale.
  - Règle 1, disjonction décidée à la compilation : en plus des sections, deux champs distincts d'un même struct (`g.cur` et `g.next`) et deux positions constantes distinctes (`&mut t[0]`, `&t[1]`), tant que le chemin ne traverse ni référence ni vue après le point de séparation. Un paramètre `[[may_alias]]` n'est pas soumis à la règle.
  - Règle 2, étendue à l'écriture : ranger dans la mémoire de l'appelant (`*out = a.view()`) une référence ou une vue sur une variable locale est refusé. Vu de l'appelant, un appel peut ranger ce que désigne un argument dans tout ce qu'un autre argument permet d'écrire : une `&mut` vers une vue ou un détenteur, à n'importe quelle profondeur (`Option<&mut View<T>>`, un struct, un tableau fixe), et les variables qu'une closure appelée a capturées en `&mut`. La variable ainsi atteinte prend les racines des autres arguments. De même, quand une variable qui tient une vue ou une référence en reçoit une autre (`r => b.view()`, `h.v => ...`, `k = H { ... }`), tout ce qui se réfère à cette variable (`let rr = &r`, une closure qui l'a capturée) atteint les nouvelles racines.
  - Règle 2 à travers un appel : si un argument permet de ranger une référence ou une vue dans de la mémoire de l'appelant de la fonction courante (un paramètre `&mut` vers un détenteur, une closure qui l'a capturé), un autre argument ne peut pas désigner une variable locale ni un temporaire (`put(h, a.view())` avec `h` un paramètre et `a` un tableau local). Hors `unsafe`.
  - Une valeur ne tient pas de vue ni de référence sur elle-même : `h.v => h.arr.view()` est refusé (rien ne préviendrait la vue quand `h.arr` est réaffecté ou `h` déplacé).
  - Exception à la règle 1 pour deux sections (`v[..k]` et `v[k..]`, `v[k]` et `v[k + 1..]`) : elle ne vaut que si aucun argument de l'appel n'appelle une fonction ni ne déplace une valeur, faute de quoi `k` peut changer entre les deux évaluations (`two(a[..k], dec(&mut k), a[k..])`). Les deux moitiés d'un `split_at` ne sont connues disjointes que tant que vit la variable qui tient le `Split` : dans une boucle, une moitié gardée d'un tour ne l'est pas de celles du tour suivant.
  - Règle 3, étendue à l'affectation : remplacer une valeur move-only (`a = Array::new(...)`, `g.data = ...`) invalide les références et les vues de même racine, l'ancienne valeur étant détruite. De même pour un enum à charge, même `Copy` (D40) : `*r = E::B(2.0)` invalide une référence vers la charge de `E::A`.
  - **`[[replaces]]`** (D41) : une fonction ne remplace une valeur move-only à travers un paramètre `&mut` (`*a = Array::new(n)`, `g.data = ...`), ou ne le passe à un paramètre `[[replaces]]`, que si ce paramètre porte l'attribut : `fn regrow([[replaces]] a: &mut Array<f64, 1>)`. Chez l'appelant, l'appel vaut alors une affectation de l'argument : les vues et références prises avant sont mortes après. Sans l'attribut, un appel ne tue rien, et c'est le corps qui est refusé. Un destructeur n'y est pas soumis. Une lambda ne peut pas remplacer à travers une capture `&mut` ; une fonction à paramètre `[[replaces]]` utilisée comme valeur « is not supported yet » (un type de fonction ne porte pas l'attribut). L'attribut fait partie de l'interface du module.
  - **Indices prouvés distincts** (D45) : deux bornes ou deux indices sont comparés comme « même expression plus une constante » : `a[..k]` et `a[k + 1..]`, `a[..k - 1]` et `a[k..]`, les colonnes `m[.., j]` et `m[.., j + 1]`, `&mut a[k]` et `&mut a[k + 1]`, un élément `&mut a[k]` et une section `a[k + 1..]`. Même condition que pour les sections : aucun argument de l'appel n'appelle de fonction.
  - **`swap`** (D45) : `swap(&mut u, &mut v)`, fonction du prélude sur tout type `Copy`, appliquée à deux variables, échange aussi leurs racines ; si les deux vues n'avaient rien en commun avant, le compilateur le retient pour la paire (y compris à la jonction de deux chemins, donc en tête de boucle), jusqu'à ce que l'une soit réaffectée. C'est l'écriture du double tampon : `relax(front, back); swap(&mut front, &mut back);`.
  - Règle 3, dans une même expression : un argument (ou un champ de littéral) ne peut pas déplacer la racine d'une référence ou d'une vue faite par un argument qui le précède (`f(&b, b)`, `S { v: a.view(), k: take(a) }`).
  - Règle 3, à la destruction : un destructeur peut lire ce à quoi sa valeur se réfère. Une valeur move-only qui tient une référence ou une vue ne peut pas être détruite (fin de portée, réaffectation) après la disparition de sa racine, y compris quand la racine est déclarée après elle et donc détruite avant. La règle ne vaut que pour un type dont la destruction exécute un destructeur (le sien, celui d'un champ, d'une charge d'enum ou d'un élément) : une valeur move-only sans destructeur ne lit rien en disparaissant.
  - L'analyse suit les racines par variable, pas par chemin : après `g.data = ...`, une référence prise sur `g.nx` est refusée elle aussi.
- **Garde-fou dynamique** (`-fcheck-alias`, actif avec les contrôles debug, à `-O0` ou avec `-fchecks`, depuis le cadrage, issue #17, B1 ; `-fno-check-alias` le retire) : à l'entrée de chaque fonction, vérification qu'aucun paramètre mutable (référence ou vue) ne chevauche un autre paramètre. Le test est exact pour les vues contiguës et pour les vues à pas de rang 1 (intersection de progressions arithmétiques). Dans les autres cas, il ne signale que les chevauchements certains (`-fcheck-alias=strict` signale aussi les cas indécidables).
- Pas de borrow checker (D22). Une analyse plus poussée peut venir plus tard comme linter optionnel.

### 3.5 Propriété, move, RAII

- **Types Copy** : scalaires, pointeurs, références, vues, tableaux stack et structs de types Copy sans `drop`. Les copies sont implicites et se font par valeur.
- **Types move-only** : tout type avec destructeur, ou contenant un champ move-only. L'affectation `let b = a;` **déplace** `a`. L'utilisation de `a` ensuite est une erreur statique.
- **Copie profonde explicite** : par le concept `Clone` et la fonction `clone(x)`.
  - **Précisions (PROPOSITION, mises en œuvre en M3)** : `Clone` est un concept prédéfini, `concept Clone<T> { fn clone(x: &T) -> T; }`. L'appel s'écrit `clone(&x)` et ne consomme pas `x`. Le langage le donne à un `Array` (nouveau tableau de mêmes extents, éléments copiés) et à tout type dont les valeurs se copient (la copie). Un struct qui possède (un champ `Array`, un destructeur) l'a par une fonction du programme, `fn clone(s: &Signal) -> Signal`, ou par `impl Clone<Signal> for Signal` : rien n'est dérivé. `where T: Clone` et `requires Clone<T>` s'emploient comme tout concept ; la fonction du programme passe avant ce que donne le langage. `a = clone(&a)` est sûr : l'ancien tableau est libéré une fois le nouveau construit. Pas de forme `a.clone()`, pas de `clone` d'une vue ni dans une `const fn`.
- **Destructeur** : fonction spéciale `fn drop(x: &mut T)`, au plus une par type, non appelable directement. `std::drop(x)` consomme une valeur pour la détruire tôt. Pour un struct générique (D63), c'est une fonction générique sur les paramètres du struct, dans leur ordre : `fn drop<T>(b: &mut Box<T>)`, `fn drop<T, N: isize>(a: &mut Arr<T, N>)`. Elle vaut pour toutes les instances, qui sont alors toutes move-only ; une instance seule n'a pas de destructeur à elle (`fn drop(b: &mut Box<i32>)` est refusé), et sa clause `where` ne demande que ce que celle du struct demande déjà (concepts, `Copy`, et les mêmes conditions sur des valeurs), pour que chaque instance ait son destructeur. Son corps compte sur les conditions du struct même sans les redire.
- **Ordre** : à la sortie d'un scope, destruction des variables en ordre inverse de déclaration. Pour un struct, d'abord son `drop`, puis ses champs dans l'ordre de déclaration.
- **Chemins de sortie** : `return`, `break`, `continue`, `try` et sortie normale exécutent les destructions requises (pas d'exceptions, donc pas de unwinding).
- **Moves conditionnels** : un *drop flag* dynamique par variable potentiellement déplacée (voir §6.6). Les moves partiels (sortir un champ d'un struct à destructeur) et les moves depuis un indice de tableau sont **interdits en v1**.
- Les paramètres passés par valeur à un type move-only transfèrent la propriété à l'appelé.

### 3.6 Tableaux et vues

- **Statut** : `View` et `Array` sont des types connus du compilateur (ABI, provenance, indexation, constructeur à `R` extents). Leur runtime (allocation, libération) est en bibliothèque.
- **Indices et tailles** (D17) : type `isize`, base 0. `len()` et `extent(d)` rendent un `isize`. Un indice valide vérifie `0 <= i < extent`, contrôlé en mode debug. Indexer avec un autre type entier demande un cast (assouplissement OUVERT, §13).
- **Stack** : `let a: [64]f64 = [0.0; 64];` (littéral de répétition) ou `[1.0, 2.0, 3.0]`.
- **Heap** : `Array<T, R>`, créé par `Array::<f64, 2>::new(nx, ny)`. Ou par `Array::<f64, 2>::like(v)` (D70), qui prend les extents d'un `Array` ou d'une `View` de même rang, d'élément quelconque, comme `allocate(a, mold=v)` en Fortran : `v` est nommé, pas un tableau temporaire. Alloué par un allocateur (paramètre `Alloc`, défaut : `malloc` aligné sur 64 octets), libéré par `drop`. Move-only. Un extent négatif provoque un `panic`.
- **Indexation multi-dimensionnelle** : `a[i, j]`, avec `a[i][j]` non supporté sur les tableaux de rang ≥ 2.
- **Ordre** (D18) : `ColMajor` par défaut. Le **premier** indice varie le plus vite en mémoire ; la boucle interne d'un nid porte donc sur le premier indice. `RowMajor` reste disponible explicitement (interop C).
- **Vues** : `View<T, R, Layout, Space>`. Une vue est un triplet *(pointeur, extents, strides)*. `Space` : `Host` par défaut (réservé pour le GPU). Layouts :
  - `ColMajor` : le stride de la première dimension vaut statiquement 1 ; les strides des dimensions suivantes sont dynamiques. C'est la convention `lda` de BLAS et LAPACK. En rang 1, la vue est contiguë.
  - `RowMajor` : symétrique, le stride de la dernière dimension vaut statiquement 1.
  - `Strided` : tous les strides sont dynamiques.
- **Sous-vues** : `a[1..n, ..]` donne une vue ; le rang est réduit pour chaque indice scalaire. `..` désigne un intervalle complet. Layout du résultat : `ColMajor` est conservé si l'indice de la première dimension est un intervalle (un bloc `a[i0..i1, j0..j1]` et une colonne `a[.., j]` restent `ColMajor`) ; sinon le résultat est `Strided` (une ligne `a[i, ..]`). Règle symétrique pour `RowMajor` et la dernière dimension.
- **Création** : `arr.view()` (lecture), `arr.view_mut()` (écriture).
- **Vue sur un pointeur brut** (D31) : `View::<f64, 2>::from_raw(p, m, n)` et `View::<mut f64, 1>::from_raw(p, n)`, dans `unsafe`. C'est l'entrée de la mémoire qui vient de C : un noyau exporté par `pub extern "C" fn` reçoit des pointeurs et des tailles, en fait des vues et appelle le code Sverd ordinaire.
  - `p` est un `*T` (un `*mut T` est exigé pour `View<mut T, R>`), suivi d'un extent `isize` par dimension. Les éléments sont rangés comme ceux d'un `Array` : `ColMajor`, le stride d'une dimension étant le produit des extents qui la précèdent. La vue peut aussi être déclarée `Strided`.
  - Ce que le programme promet : `p` désigne bien ce nombre d'éléments, et ils vivent aussi longtemps que la vue. En debug (`-O0` ou `-fchecks`), un extent négatif ou un pointeur nul pour une vue qui a des éléments provoque un `panic` ; un pointeur nul avec un extent à 0 est accepté, c'est ce que C donne pour un tableau vide. Les contrôles de bornes portent ensuite sur les extents donnés.
  - **Avec strides** (D90, M6) : `View::<T, R>::from_raw_strides(p, n0, ..., s1, ...)` prend après les extents les strides que le layout garde, en éléments : un par dimension sauf la première pour `ColMajor` (pour une matrice, le `lda` de BLAS : `from_raw_strides(p, m, n, lda)` est le bloc `m` par `n` d'une matrice de `lda` lignes), tous pour `Strided` (`View::<f64, 1, Strided>::from_raw_strides(p, n, incx)`). Contrôle debug de plus : chaque stride vaut au moins ce que prennent les éléments avant lui (`lda >= m`), donc pas de stride négatif ni nul. Un `*T` ne s'indexe pas : la vue est le seul accès indexé.
  - Une telle vue n'a pas de racine : les garde-fous statiques de §3.4 ne savent rien d'elle, elle peut être retournée, et deux vues tirées du même bloc ne sont pas confrontées à la compilation. Passées à une fonction, elles sont `noalias` comme toute vue en paramètre (D10) : c'est à l'appelant C de ne pas donner deux fois la même mémoire, et `-fcheck-alias` le contrôle à l'entrée de la fonction en debug.
  - Pas dans une `const fn`.
- **Passage en argument** (D21) : un `Array<T, R>` passé à un paramètre `View<T, R>` ou `View<mut T, R>` est converti implicitement, sans `&`, comme un tableau passé à un argument muet en Fortran. La forme mutable exige une place mutable. L'argument n'est pas déplacé.
- **Opérations élément par élément** : `c = a + 2.0 * b` sur des vues ou tableaux de mêmes extents compile en **une seule boucle fusionnée**. Les extents sont vérifiés en debug. Les intrinsics mathématiques s'appliquent élément par élément (`c = sqrt(a) + b`). Les fonctions du programme déclarées `[[elemental]]` aussi (D74).
- **Affectation de tableaux** (D19) : le membre droit est évalué entièrement avant toute écriture dans le membre gauche. Le compilateur n'introduit aucun temporaire quand il exclut un chevauchement nuisible : racines distinctes (le contrat d'aliasing s'applique entre paramètres), ou même vue avec la même correspondance d'indices (`a = a + b`). Sinon (`x[1..n] = x[0..n-1]`), il choisit un sens de parcours sûr ou un temporaire. `-Wtemporary` signale chaque temporaire.
  - **Précisions** (mises en œuvre) :
    - **Une affectation dont le membre gauche est un tableau ou une vue porte toujours sur les éléments** (D33), comme en Fortran : `x[1..n] = ...`, `c = a + 2.0 * b`, `x += y`, et aussi `c = b`, qui copie les éléments de `b` dans ceux de `c` sans changer ce que `c` désigne. Les extents doivent être les mêmes (contrôle debug) ; `c` doit permettre l'écriture (`View<mut T, R>`, ou un `Array` déclaré `mut`).
      - Seule exception : un `Array` qui reçoit le résultat d'un appel (`p = make(n)`) le prend par déplacement, avec ses extents, comme un `allocatable` de Fortran réalloué à l'affectation.
      - **Réaffectation d'une vue** (D36) : `v => w` fait désigner à `v` ce que `w` désigne, sans copier d'élément, comme l'affectation de pointeur de Fortran. Le membre gauche est une place de type vue (une variable `mut`, un champ, `*r`) ; le membre droit, une vue du même type, ou `View<mut T, R>` pour une `View<T, R>`. Les garde-fous de §3.4 s'y appliquent. Sur un `Array`, `=>` est une erreur.
      - **`-Warray-copy`** : signale `a = b` quand le membre droit est un tableau ou une vue tels quels (pas `a[..] = b`, ni `a = 2.0 * b`), pour qui attendrait de `=` qu'il partage les données, comme en Python ou en C#.
    - **Membre droit** : des tableaux ou des vues du rang et du type d'élément du membre gauche, des scalaires, les opérateurs `+ - * / %` et ceux sur les bits, le moins unaire et les fonctions de `math`, appliqués élément par élément. Un scalaire seul remplit le membre gauche (`x = 0.0`, `x[..] = 0.0`). Les opérandes sont évalués une fois, avant la boucle.
    - **Éléments** : types numériques seulement pour l'instant.
    - **Ordre de parcours** : le compilateur compare le membre gauche à chaque tableau du membre droit.
      - Deux variables différentes ne se chevauchent pas si chacune est un paramètre (contrat de §3.4) ou un `Array` : parcours dans l'ordre.
      - La même variable, avec les mêmes sections : parcours dans l'ordre (`a = a + b`, `x[1..n] *= 2.0`).
      - La même variable, avec des sections décalées d'une constante le long d'une dimension (`x[1..n] = x[0..n-1]`) : parcours dans l'ordre si la source est devant, à rebours le long de cette dimension si elle est derrière.
      - Tout le reste passe par un tableau temporaire : décalages de sens opposés (`x[1..n-1] = x[0..n-2] + x[2..n]`), bornes que le compilateur ne sait pas comparer (`x[i..n] = x[j..n]`), une ligne et une colonne, une vue gardée dans une variable locale, un champ. `-Wtemporary` signale ces cas.
    - **Extents** : en debug, ceux de chaque tableau du membre droit sont comparés à ceux du membre gauche avant la boucle ; une différence est un `panic`.
    - **Fusion des nids** (D109) : à `-O3`, le nid d'une affectation de tableaux (ou d'une boucle écrite à la main) s'exécute dans celui qui le précède quand ils parcourent les mêmes itérations et que chaque élément que l'un écrit et que l'autre touche l'est par les deux à la même itération, aux mêmes indices : `let t = a + b; c = t * d;` lit chaque élément de `t` juste après l'avoir écrit, au lieu de le relire après que tout `t` est passé. Un stencil aussi, `let t = f(a); e[1..n-1] = t[0..n-2] + t[2..n];` ou ses boucles écrites à la main : le second nid lit des voisins, il tourne quelques pas derrière le premier (par blocs de 512 tours pour une boucle seule, colonne par colonne sinon). Deux tableaux sont distincts quand chacun est un paramètre (contrat de §3.4) ou un `Array` fait dans la fonction ; une section à borne basse non constante, ou une vue d'origine inconnue, peut être n'importe quoi, et le nid reste à part. Avec `-fthreads`, un `parallel for` dont un stencil lirait les voisins garde ses tours indépendants, sans fusion. Entre les deux nids, seules des déclarations de vues et d'extents. Les bornes sont comparées à l'exécution quand elles ne s'écrivent pas pareil : les deux nids tels quels si elles diffèrent. Chaque élément est calculé comme dans le source, résultat identique au bit près. `-fno-fuse` l'éteint, `-ffuse` l'allume à `-O1` et `-O2` ; rien avec les contrôles debug.
    - **Éléments d'un autre type** : les éléments sont de tout type copié. Quand ce ne sont pas des nombres du langage (un struct, un paramètre de type), les opérateurs de l'affectation sont ceux du programme (§3.7), ou ceux que les concepts du paramètre exigent (`fn axpy<T, R: isize>(y: View<mut T, R>, a: T, x: View<T, R>) where T: Numeric { y = y + a * x; }`, dont l'instance pour `f64` a le code de la version écrite pour `f64`) : chacun est un appel dans le nid, les appels se font dans l'ordre du source pour chaque élément, et le résultat du membre droit a le type des éléments. `a op= b` est `operator op=` s'il existe, sinon `a = a op b`. Les fonctions de `math` restent celles des nombres.
    - **Comme valeur** (D71) : la valeur d'un `let` ou d'un `return` peut être une expression de tableaux, `let r = a + 2.0 * b;`, `return a * x + y;`. Elle crée un `Array` du rang des opérandes, aux extents du premier opérande tableau (les autres sont comparés en debug), rempli par un seul nid : pas de tableau intermédiaire. L'élément du résultat est du type que l'expression donne pour un élément ; les opérandes tableaux peuvent donc avoir des éléments de types différents si un opérateur du programme les combine. Le rang peut être un paramètre (`fn axpy<T, R: isize>(a: T, x: View<T, R>, y: View<T, R>) -> Array<T, R> where T: Numeric { return a * x + y; }`). Nulle part ailleurs : en argument d'un appel, comme opérande d'autre chose (`(a + b).len()`), l'expression est refusée (« an expression on arrays makes a new array, which needs a name »), de sorte que toute allocation du tas se lit dans le source. Un opérande tableau est nommé (pas le résultat d'un appel). Si le programme définit l'opérateur sur des tableaux ou des vues (`fn operator+(a: View<f64, 1>, b: View<f64, 1>) -> f64`), c'est lui qui s'applique, comme avant.
    - **Opérateurs élément par élément** : `+ - * / %`, les opérateurs sur les bits `& | ^ << >>` et `~`, le moins unaire, les fonctions de `math`, et ceux des masques ci-dessous.
    - **Masques** (D72) : les comparaisons (`< <= > >= == !=`), `&&`, `||`, `!` et le ternaire s'appliquent aussi élément par élément. `let m = a < b;` est un `Array<bool, R>` ; `x = y > 0.0 ? sqrt(y) : x;` est l'affectation masquée, le `where` de Fortran : pour chaque élément, seule la branche choisie est évaluée (de même la droite de `&&` et `||`), et la boucle reste une seule boucle, que LLVM tourne en sélection vectorielle. Un `?:` n'est élément par élément que si sa condition contient un tableau ; sinon le choix est fait une fois, comme ailleurs (`x = c ? v : w` copie les éléments de la vue choisie). Les tableaux comparés, ou dans une condition, sont de tout type d'élément, du rang des autres. Les opérandes qui ne sont pas des tableaux restent évalués une fois, avant la boucle, même dans une branche.
    - **`any`, `all`, `count`** (D72) : `any(a < 0.0)`, `all(a == b)` (un `bool`), `count(a > t)` (un `isize`) réduisent une expression de tableaux qui donne un `bool` par élément, en une boucle fusionnée et sans créer de tableau ; tous les éléments sont parcourus (pas de sortie anticipée, la boucle se vectorise). Sur un tableau vide : `false`, `true`, `0`. Une fonction du programme de même nom les masque. L'appel est admis partout où va une expression, et sa boucle est faite à l'endroit de l'appel : à droite de `&&` ou `||` elle n'a lieu que si cet opérande est évalué (`if v.len() > 0 && all(v > 0.0)`), dans la condition d'un `while` à chaque tour.
    - **`sum`, `product`, `minval`, `maxval`** (D73) : de même, sur une expression de tableaux qui donne un nombre du langage par élément ; le résultat est de ce type. `sum(a * b)` est un produit scalaire sans temporaire, `maxval(abs(a))` une norme. Ce sont des réductions au sens du §3.13 : l'ordre des éléments n'est pas dit, donc la somme flottante se vectorise, et `minval` / `maxval` ignorent un NaN. Pour aucun élément : `0`, `1`, et pour `minval` `+inf` ou le plus grand entier du type (`maxval` : `-inf`, le plus petit). `min` et `max` restent les fonctions à deux arguments. **`sum` d'un autre type** : quand l'élément n'est pas un nombre du langage (un paramètre `T: Numeric`, un struct), `sum` part du `zero()` du type (concept `Zero`) et ajoute par son `operator+`, dans l'ordre des éléments ; `fn dot<T, R: isize>(a: View<T, R>, b: View<T, R>) -> T where T: Numeric { return sum(a * b); }` s'écrit ainsi, et son instance pour `f64` est la réduction vectorisée. De même (D77) `product` part de `one()` (concept `One`) par `operator*`, et `minval` / `maxval` comparent par `operator<` (concept `Ordered`) en partant du premier élément : pour un tel type un tableau vide est un panic (toujours, depuis D100). `where T: Ordered` ou `T: One` dans un générique ; les nombres du langage satisfont les deux.
    - **`[[fused]]`** (D100) : ces sept fonctions sont dans la bibliothèque (`lib/Driver/Std.inc`), en Sverd. Ce que le langage apporte est l'attribut de paramètre :
      ```
      fn norm<R: isize>([[fused]] v: View<f64, R>) -> f64 {
          let mut s = 0.0;
          reduce(+: s) for x in v { s += x * x; }
          return sqrt(s);
      }
      norm(a - b)     // une boucle, aucun tableau
      ```
      - L'appel est remplacé par le corps de la fonction, où un élément de `v` est l'expression calculée pour cet indice. Un opérande qui n'est pas un tableau est évalué une fois, avant. Un élément lu deux fois est calculé deux fois. Un panic de la bibliothèque est situé à l'appel, celui d'une fonction du programme à sa ligne.
      - Dans la fonction, le paramètre n'a pas de mémoire : il se parcourt (`for x in v`), s'indexe, donne ses tailles (`extent`, `len`), entre dans une expression de tableaux et se passe à un autre paramètre `[[fused]]`. Le reste (`let w = v;`, une section, `stride`, `as_ptr`, un paramètre ordinaire) est refusé.
      - Refusés, « is not supported yet » : un `return` ailleurs qu'à la fin, `try`, un paramètre modifiable (`&mut`, `View<mut T>`), une `const fn`, une exigence de concept. Le résultat est une valeur copiée, ni `void`, ni référence, ni move-only.
      - Prise comme valeur (`let f: fn(View<f64, 1>) -> f64 = norm::<1>;`), elle est une fonction ordinaire sur une vue.
      - La bibliothèque écrit plusieurs formes de `sum`, `product`, `minval`, `maxval` selon ce que le type d'élément a : nombre, type avec `zero` et `+` sans `*`, opérateur qui prend ses opérandes par référence. L'appel prend la plus contrainte, ou la première qui accepte le type. Toute fonction du programme de même nom les masque.
    - **`[[elemental]]`** (D74) : `[[elemental]] fn relu(x: f64) -> f64 { return x > 0.0 ? x : 0.0; }`. Dans une expression de tableaux, un appel dont un argument contient un tableau est fait pour chaque élément (`v = relu(v) * 2.0`, `let m = mix(a, b, 0.5)`, `sum(relu(v - 1.0))`), les autres arguments étant des scalaires évalués une fois ; sans tableau, c'est un appel ordinaire. La fonction est pure (l'attribut vaut `[[pure]]`, §3.16), prend au moins un paramètre, tous par valeur et de types copiés, et rend une valeur copiée : ni référence, ni pointeur, ni tableau, ni vue. Les types sont quelconques par ailleurs (un struct, un résultat d'un autre type que les arguments). L'appel est inliné comme tout autre, et la boucle se vectorise quand le corps s'y prête. Une fonction qui n'est pas `[[elemental]]` ne reçoit pas un tableau pour un scalaire. Elle peut être générique (`[[elemental]] fn sq<T>(x: T) -> T where T: Numeric`, arguments déduits de l'élément ou écrits), dans un `impl` d'un type (`S::twice(a)`), et s'appelle en méthode (`a.sq()`, §3.7). Un concept peut la demander : `concept Act<T> { [[elemental]] fn act(x: T) -> T; }` (seul attribut admis devant une exigence), que le corps d'un générique appelle alors sur des tableaux (`fn apply<T>(v: View<mut T, 1>) where T: Act, T: Copy { v = act(v); }`), comme le programme sur ceux d'un type connu (D66 : `b = act(b) + 1.0`). Son témoin est une fonction `[[elemental]]`, dans l'`impl` du concept ou dans le programme, comme celui d'une exigence `const fn` est une `const fn` ; une fonction `[[elemental]]` satisfait aussi une exigence qui ne l'est pas.
    - **`where`** (D75) : `let m = a > 0.0; where m { x = sqrt(a); y = 1.0; } else { x = 0.0; }`. Le masque est un `Array` ou une `View` de `bool` désigné par son nom : une expression (`where a > 0.0`) est refusée, elle demanderait un tableau caché. Les blocs ne contiennent que des affectations de tableaux (`=`, `op=`, sections comprises), du rang du masque et de ses extents (contrôle debug) ; chacune est un nid à part, dans l'ordre, qui pour un élément que le masque écarte n'écrit rien et ne calcule rien (ni `sqrt` d'un négatif, ni division par zéro). Le `else` prend les éléments où le masque est faux. Le masque n'est pas écrit dans le `where` ; quand la cible a des éléments `bool`, masque et cible sont deux paramètres ou deux `Array` distincts. Les boucles se vectorisent en écritures masquées. Pas de `else where` en chaîne.
    - **Jamais** : une affectation de tableaux copie, donc des éléments move-only y sont refusés (§13, point 58) ; elle n'existe pas dans une `const fn`, qui n'a ni `Array` ni vue (§3.10).
- Les fonctions mathématiques sont déclarées dans la bibliothèque (D99, `lib/Driver/Math.inc`), dans un bloc `extern "llvm"` (un intrinsic : `llvm.sqrt.*`, `llvm.fma.*`...) ou `extern "libm"` (`hypot`, `erf`...). Le compilateur n'a à lui que `abs`, `min` et `max`, qui prennent aussi des entiers et que `reduce` reconnaît.

### 3.7 Fonctions, surcharge, opérateurs, UFCS

```
fn name<T, N: isize>(a: T, b: &mut [N]T) -> T where T: Numeric, N > 0 { ... }
```

- Les paramètres sont passés par valeur. Pour passer par référence, on utilise `&T` ou `&mut T`.
- **Surcharge** (D8) : plusieurs fonctions du même nom, différenciées par le nombre et le type des paramètres, et par les contraintes. Jamais par le seul type de retour. Règle de résolution :
  1. Correspondance exacte non générique.
  2. Sinon, les candidats génériques dont les contraintes sont satisfaites.
  3. S'il y en a plusieurs, le plus contraint gagne (ses contraintes *impliquent* celles de l'autre). Sinon, appel ambigu : erreur.
- **« Plus contraint »** ne se calcule que sur les appartenances à un concept (fermeture par `requires` comprise) et les contraintes d'appelabilité. Les prédicats booléens constants sont opaques : deux candidats qui ne diffèrent que par eux sont ambigus.
- **Précisions** (mises en œuvre en M3) :
  - Deux génériques de mêmes paramètres sont deux surcharges dès que leurs contraintes diffèrent ; avec les mêmes contraintes (`where T: B, T: A` et `where T: B` quand `B` requiert `A`), c'est une redéfinition.
  - « Implique » se calcule sur les types de l'appel : chaque candidat dit de chaque type lié qu'il satisfait tel concept (et ceux qu'il requiert), qu'il est `Copy`, qu'il s'appelle avec telle signature. Le candidat qui dit tout ce que disent les autres, et davantage, gagne. `Copy` compte comme un concept (D28).
  - Une condition sur les valeurs (`where N > 2`) ne rend pas un candidat plus contraint, et rien ne l'implique : un candidat qui en porte une ne perd contre aucun autre. Deux candidats viables dont l'un en porte une sont donc ambigus, sauf si celui qui la porte gagne par ses autres contraintes.
  - La forme de la signature ne départage pas : `f<T>(x: T)` et `f<T>(x: View<T, 1>)` sur une vue sont ambigus.
  - Le choix se fait là où l'appel est écrit. Dans un corps générique, seules comptent les contraintes du générique : `where T: A` n'atteint jamais la surcharge `where T: B`, même pour une instance dont le type satisfait `B` (§3.9, pas de spécialisation implicite).
- **Opérateurs surchargeables** : `fn operator+(a: T, b: T) -> T`, de même pour `- * / % & | ^ << >> == != < <= > >= ! ~ []`. `a += b` utilise `operator+=` si présent, sinon se réécrit `a = a + b` (types Copy uniquement).
- `operator[]` peut retourner une référence dérivée de son premier paramètre : `fn operator[](p: &Poly, i: isize) -> &f64`.
- **Opérateur générique** (D64) : un opérateur peut avoir des paramètres de type ou de valeur, `fn operator+<T>(a: V2<T>, b: V2<T>) -> V2<T> where T: Numeric`, `fn operator*<T>(k: T, a: &V2<T>) -> V2<T>`. Les types des opérandes donnent les paramètres, un opérande étant emprunté comme pour un opérateur ordinaire ; un littéral prend le type que les autres opérandes ont fixé (`2.0 * v`). Un opérateur non générique qui convient passe avant ; deux opérateurs génériques qui conviennent sont une ambiguïté. Sa clause `where` porte `Copy`, des concepts et des conditions sur des valeurs (`where N > 1`, calculées pour les opérandes ; deux opérateurs de même forme aux conditions disjointes se partagent ainsi les cas), pas de `fn(...)` ; chaque paramètre est dans le type d'un opérande. Il sert aussi de témoin à l'exigence `operator+` d'un concept (D61).
- **UFCS** : `x.f(y)` est `f(x, y)`. La recherche inclut toutes les fonctions visibles dont le premier paramètre est compatible avec le type de `x` (y compris celles déclarées dans un bloc `impl`). Seul écart avec l'appel ordinaire (D62) : le receveur est emprunté s'il le faut. Quand `x` est une place (variable, champ, élément), qu'aucune fonction `f` de cette arité ne prend un `x` tel quel et qu'une le prend par référence, l'appel passe `&x` ; `&mut x` si toutes celles qui conviennent demandent `&mut`, et `x` doit alors être modifiable. Un receveur temporaire est emprunté en lecture seulement (D88 : `make().get()` quand `get` prend une `&`, jamais une `&mut`) ; les autres arguments ne sont jamais empruntés, et `f(x)` s'écrit toujours `f(&x)`. `&e` où `e` n'est pas une place (D88) range la valeur dans une variable faite devant l'instruction, qui vit jusqu'à la fin du bloc.
- **`impl`** : un bloc `impl<T> Array<T, R> { ... }` est un **espace de noms** associé au type, qui partage ses paramètres génériques. Il permet `Array::<f64, 2>::new(...)`. Ce n'est pas un système de méthodes. Une fonction d'un bloc `impl` qui ne prend aucun paramètre du type concerné est une *fonction associée* : `f64::zero()`.
- Récursion autorisée. Pas de fonctions imbriquées (utiliser les lambdas).

### 3.8 Types fonction et closures

- `fn(f64, f64) -> f64` : pointeur de fonction (représentation `ptr`, compatible ABI C).
- **Lambda** avec **capture explicite** : `[k, &acc, &mut out](x: f64) -> f64 { return k * x; }`.
  - `k` : copie (ou move si move-only) ; `&acc` : référence en lecture ; `&mut out` : référence modifiable.
  - Aucune capture implicite.
  - Une lambda sans capture est convertible en `fn(...)`.
- Chaque lambda a un **type anonyme unique** (struct des captures). Un appel direct est donc inlinable.
- Contrainte de type appelable : `where F: fn(f64) -> f64` (« `F` est appelable avec cette signature » : type de fonction, pointeur ou closure).
- Une closure qui capture par référence a pour racines celles de ses captures (§3.4) : elle ne peut pas être retournée si elle capture un local.
- **Précisions de l'implémentation** (PROPOSITION) :
  - Le corps ne voit que ses captures et ses paramètres ; il n'hérite ni du bloc `unsafe` ni de la boucle où la lambda est écrite.
  - Dans le corps, une capture `&x` ou `&mut x` est une variable de type `&T` ou `&mut T`, comme un paramètre référence : `*acc += x`, mais `p.x` et `v[i]` sans `*`.
  - Une capture par copie n'est pas modifiable dans le corps : appeler une closure ne la change pas.
  - Sans `-> type`, la lambda ne retourne rien, comme une fonction : le type de retour n'est pas inféré.
  - Le type de la closure n'a pas de nom dans le source : une closure vit dans une variable locale et s'appelle directement, ou se passe à une fonction générique (`fn integrate<F>(f: F, ...) where F: fn(f64) -> f64`, §3.9), qui est instanciée pour ce type. Une lambda sans capture se convertit aussi en `fn(...)`.
- Pas de type effacé (`dyn`) en v1. Un `FnRef<A..., R>` non propriétaire peut venir en v2.

### 3.9 Génériques et concepts (D5)

**Génériques à la C# : paramètres de type et de valeur, vérifiés et résolus à la définition, monomorphisés.**

```
concept Numeric<T> requires Copy<T> {
    fn zero() -> T;                      // fonction associée : T::zero()
    fn operator+(a: T, b: T) -> T;
    fn operator*(a: T, b: T) -> T;
}

fn dot<T>(x: View<T, 1>, y: View<T, 1>) -> T where T: Numeric { ... }

struct Matrix<T, M: isize, N: isize> where T: Numeric, M > 0, N > 0 {
    data: [M * N]T,
}
```

- **Paramètres** : de type (`T`) ou de valeur (`N: isize`, constante à la compilation).
- **Clause `where`** : liste de **prédicats**, évalués à la compilation :
  - appartenance à un concept : `T: Numeric` ;
  - appelabilité : `F: fn(f64) -> f64` ;
  - expression booléenne constante sur types et valeurs : `N % 4 == 0`, `sizeof(T) <= 16`, `is_copy<T>` ;
  - combinaisons : `&&`, `||`, `!`.
- **Concept** : ensemble d'exigences : fonctions et opérateurs (`fn ...;`), types associés (`type Scalar;`), plus éventuellement d'autres concepts (`requires Other<T>`).
- **Fonctions associées** : une exigence dont aucun paramètre ne mentionne `T` (`fn zero() -> T`) est satisfaite par une fonction du bloc `impl` de `T` et s'appelle `T::zero()`. Il n'y a pas de surcharge sur le type de retour.
- **Conformité hybride** (D27, DÉCIDÉ) :
  - par défaut **structurelle** : `T` satisfait `Numeric` s'il existe les fonctions requises ;
  - `impl Numeric<MyType> for MyType { ... }` permet de fournir explicitement les fonctions manquantes (adaptateur).
- **Cohérence** (D24) : pour un couple `(Concept, T)`, le jeu de fonctions témoins (*witnesses*) est **unique dans tout le programme** et ne dépend pas du site d'instanciation. Il est cherché :
  1. dans un `impl Concept<T> for T` explicite ;
  2. sinon, structurellement, parmi les fonctions du **module qui définit `T`** et du **module qui définit le concept**. Les fonctions visibles seulement au site d'appel ne comptent pas.
- **Règle de l'orphelin** : un `impl Concept<T> for T` n'est permis que dans le module de `T` ou dans celui du concept. Les opérations des types primitifs sont réputées définies dans `core`. Pour un type importé par `import c`, l'`impl` est permis dans n'importe quel module, à raison d'un seul par programme (doublon détecté à l'édition de liens par un symbole marqueur).
- **Vérification et résolution à la définition** : le corps d'un générique est typé en n'utilisant que ce que garantissent les contraintes, avec des types `TypeParam` abstraits. Chaque appel y est résolu **une fois pour toutes** :
  - opération d'un concept : liée à un *slot de witness* ;
  - appel à une autre fonction générique : la surcharge est choisie d'après les contraintes connues à la définition ;
  - appel non dépendant : résolution ordinaire.
- **Instanciation (monomorphisation)** : à l'usage avec des types concrets, on vérifie les contraintes au site d'appel, puis on substitue les types et les witnesses. Aucune résolution de surcharge n'est refaite dans le corps. Chaque instanciation est mise en cache par `(générique, arguments)`, clé suffisante grâce à la cohérence.
- **Conséquences** : une instanciation ne peut pas échouer dans le corps du générique ; son comportement ne dépend pas de ce qui est visible au site d'appel ; il n'y a pas de spécialisation implicite (un générique appelé avec `f64` ne va pas chercher une surcharge plus spécifique que celle retenue à la définition).
- **Déduction** des arguments depuis les arguments d'appel (règle sur `mut` en §3.2). Si nécessaire, forme explicite `f::<f64, 4>(x)`.
- Hors v1 : spécialisation (partielle ou par contraintes), génériques variadiques, types de genre supérieur.
- **Précisions (PROPOSITION, mises en œuvre en M3)** :
  - **Ce qu'un paramètre de type permet sans contrainte** : recevoir une valeur, la déplacer une fois, la ranger dans un struct ou un tableau, en prendre une référence, la rendre. Rien d'autre : ni opérateur, ni champ, ni conversion, ni appel. Tant que la contrainte `T: Copy` ne dit pas le contraire, un `T` **se déplace** (comme un type move-only) et **peut contenir une référence**, y compris modifiable. Les moves et les garde-fous de §3.4 sont donc vérifiés à la définition avec ces deux hypothèses, les plus prudentes : un `T` lu deux fois est une erreur, comme un `T` sorti d'un champ ou d'une référence.
  - **Conséquence sur les garde-fous** : dans un corps générique, le résultat d'un appel est supposé pouvoir pointer là où pointent ses arguments, même s'il est de type `T`. `fold(f, f(init, n), n - 1)` est refusé (les deux arguments peuvent désigner ce que désigne `f`) ; la boucle `acc = f(acc, i)` passe. Une contrainte qui dit « ce type ne contient pas de référence » lèvera ces refus ; elle vient avec les concepts.
  - **Appelabilité** : `where F: fn(A) -> R` est satisfaite par un pointeur de fonction de ce type exact, par une closure de cette signature, et par un paramètre de type qui porte la même contrainte. La signature peut mentionner d'autres paramètres : `where F: fn(T, isize) -> T`. Une valeur de type `F` ou `&F` s'appelle ; l'appel ne la consomme pas. `f: F` donne le callable (un second usage est une erreur), `f: &F` le prête.
  - **Déduction** : chaque argument qui n'est pas un littéral lie les paramètres qu'il rencontre, à travers `&`, `*`, `[N]`, `View`, `Array`, `fn(...)` et les structs génériques ; un `Array` passé pour une `View` lie l'élément. Un littéral sans suffixe prend ensuite le type déjà lié ; si le paramètre est encore libre, il prend le type que le contexte attend du résultat (`let x: i32 = id(1);`), sinon son type par défaut (`isize`, `f64`). Deux arguments qui lient le même paramètre à deux types donnent une erreur de type sur le second. Un paramètre qu'aucun argument ne lie s'écrit : `none::<i32>()`.
  - **Résolution** (§3.7, étapes 1 et 2) : une fonction non générique qui accepte les arguments l'emporte ; sinon les candidats génériques dont la déduction et les contraintes réussissent. S'il en reste plusieurs, l'appel est ambigu : l'ordre « plus contraint » attend les concepts. `fn show<T>(x: T)` et `fn show<T>(x: Box<T>)` sont donc ambigus pour un `Box<i32>` (pas de spécialisation).
  - **Structs génériques** : `struct Pair<T, U> { ... }`. Le type s'écrit `Pair<i32, f64>`. Un littéral prend ses arguments de la forme explicite `Pair::<i32, f64> { ... }`, sinon du type attendu, sinon de ses champs. Chaque instance est un struct à part entière ; ses champs ont les types de ceux du générique après substitution.
  - **`impl<T> Pair<T, U>`** : les paramètres du bloc sont ceux de chacune de ses fonctions, qui peuvent en ajouter (`fn with<V>(...)`). `Pair::<i32, f64>::new(a, b)` donne les arguments du bloc par le type ; `Pair::new(a, b)` les déduit des arguments. Le type du bloc est un motif : `impl<A> Pair<A, i32>` ne vaut que pour ces instances.
  - **Ce que seule une instance révèle** : un type que la substitution fabrique et que le langage n'a pas (`View<Array<f64, 1>, 1>`, un champ de type référence) et une suite d'instances sans fin (`f<T>` qui appelle `f::<[2]T>`). Signalé au site d'appel quand la signature suffit à le voir, sinon dans le corps avec une note « in the instantiation of ». C'est la seule exception à « une instanciation ne peut pas échouer dans le corps » ; elle disparaît quand un concept exprime ce qu'un type d'élément doit satisfaire.
  - **Monomorphisation** (`lib/Lower/Monomorphize.cpp`) : sur le HIR. Les fonctions génériques sont d'abord élaborées une fois, sur une copie, pour les erreurs à la définition. Puis chaque appel est lié à une instance, copie du corps où les types sont substitués, créée à la demande et mise en cache par `(générique, arguments)`. L'appel à travers une contrainte `fn(...)` y devient l'appel direct du corps de la lambda, ou un appel par pointeur. Les instances ont un linkage interne ; leur symbole est celui du générique suivi de `I`, des arguments et de `E` (une valeur : `v3_`, `vn3_` pour -3).
  - **Paramètres de valeur** : `N: isize`, sur une fonction, un struct ou un `impl`. Dans le corps, `N` est une valeur `isize` connue dans chaque instance (ni assignable, ni adressable) ; dans un type, il sert de taille de tableau : `[N]T`, `[M * N]T`. Un argument de valeur s'écrit avec des littéraux, des constantes, des appels de `const fn`, `+ - * / %` et des parenthèses : `Matrix<f64, 2, twice(K) + 1>`. Une comparaison ou un décalage fermerait la liste : ils se mettent entre parenthèses. Un nom seul (`Vec<K>`) est un type ou une valeur selon ce qu'il désigne.
  - **Valeur qui dépend d'un paramètre** : `N + 1`, `M * N`. Elle est gardée telle quelle, parties constantes calculées, et prend sa valeur dans chaque instance. Deux tailles sont le même type quand elles s'écrivent de la même façon : `[N + 2 * 3]T` et `[N + 6]T` oui, `[M * N]T` et `[N * M]T` non (pas d'algèbre). Elle se compose de littéraux, de constantes, de paramètres et de `+ - * / %` ; un appel de `const fn` sur un paramètre (`[next_pow2(N)]T`) est « not supported yet ».
  - **Déduction des valeurs** : `[N]T` contre `[3]f64` donne `N = 3` ; de même à travers `Matrix<T, M, N>`. Une expression (`[N + 1]T`) ne dit rien de `N`, qui s'écrit alors. La signature d'un callable renseigne les paramètres de sa contrainte : avec `where F: fn(&[N]f64) -> f64`, une lambda sur `&[9]f64` donne `N = 9`.
  - **Arguments écrits en partie** : `f::<3>(x)` donne les premiers paramètres, les suivants sont déduits. Les paramètres qu'on écrit se déclarent donc en tête : `fn stencil<K: isize, F>(...)`.
  - **Ce que seule une instance révèle, pour les valeurs** : une taille négative (`[N - 5]T` avec `N = 2`), une valeur sans résultat (division par zéro, dépassement d'`isize`), un indice constant hors du tableau (`a[2]` dans un `[N]T` avec `N = 2`). Même traitement que pour les types : au site d'appel si la signature suffit, sinon dans le corps avec la note « in the instantiation of ». Une récursion sur un paramètre de valeur (`count::<N - 1>()`) ne s'arrête pas : un test à l'exécution ne retient pas l'instanciation et il n'y a pas de spécialisation ; elle est refusée après 64 niveaux.
  - **`where T: Copy`** (D28) : `T` ne vaut alors que pour des types qui ne sont pas move-only. Dans le corps, une valeur de type `T` se copie : elle se lit plusieurs fois, sort d'un champ, d'un tableau ou d'une vue. À l'appel, un type move-only est refusé avec la contrainte en cause. La contrainte se cumule avec `F: fn(...)`. Les références et les vues étant `Copy`, les garde-fous de §3.4 restent prudents pour un `T: Copy` comme pour un `T` : il peut contenir un emprunt.
  - **Conditions sur les valeurs** : `where N > 0`, `where is_pow2(N)`, `where (M + N) % 2 == 0, M != N`. Une condition est une expression constante `bool` sur les paramètres de valeur, les constantes et les `const fn`. À un appel dont les valeurs sont des nombres, l'interpréteur la calcule ; si elle est fausse, l'erreur donne les valeurs et montre la condition. Dans un corps générique, rien n'est connu des paramètres : la condition d'un appelé n'est tenue pour vraie que si la fonction autour énonce **la même**, à la substitution près (`where N > 0` pour appeler `positive::<N>()`, `where M + 1 > 0` pour `positive::<M + 1>()`). Aucune déduction n'est faite d'une condition à une autre (`N > 0` ne donne pas `N + 1 > 0`), ni sur le corps (`[N - 1]T` reste vérifié à l'instance).
  - **`where` sur un struct** (D51) : `struct Vec<T, N: isize> where T: Numeric, N > 0 { data: [N]T }`. La clause prend `Copy`, des concepts et des conditions sur les valeurs.
    - **À chaque instance nommée** (type d'un champ, d'un paramètre, d'une variable, littéral `Vec { ... }` dont les paramètres sont déduits), elle est vérifiée comme celle d'une fonction à un appel, avec les mêmes messages : `Vec<bool, 2>` et `Vec<f64, 0>` sont refusés là où ils sont écrits.
    - **Dans un générique**, rien n'est supposé : `fn f<U>(x: Num<U>)` est refusé sans `where U: Numeric`, et `Vec<U, K>` demande que la déclaration autour (fonction ou struct) énonce la même condition, `K > 0`. Une instance n'est donc jamais refusée à la monomorphisation.
    - **Les fonctions de l'`impl` du struct ont sa clause d'office** : dans `impl<T, N: isize> Vec<T, N>`, `T` porte `Numeric` et `N > 0` est tenu pour dit, sans le récrire. Une valeur du struct n'existe que là où la clause tient.
    - `impl<T> E<T>` donne ses fonctions à un enum générique comme à un struct générique, `Option` et `Result` compris (`impl<T> Option<T> { fn twice(self: &Option<T>) -> ... }`) ; elles reçoivent ce que le `where` de l'enum donne.
    - Un champ ou la charge d'une variante peut être un type associé d'un paramètre que le `where` contraint (`struct Normed<T> where T: Scalar { v: T, r: T::Real }`) : chaque instance prend le type que l'`impl` de son argument donne, et elle est move-only si ce type l'est.
    - Un enum générique prend un `where` comme un struct (`enum Maybe<T> where T: Zero, T: Copy { Some(T), Nothing }`), vérifié aux mêmes endroits : instance écrite, instance déduite d'une variante, générique autour.
    - Une contrainte `fn(...)` vaut aussi (`struct Op<F> where F: fn(f64) -> f64 { f: F }`, de même sur un enum) : vérifiée à chaque instance, fonction, closure ou paramètre contraint de même, et dans l'`impl` du type un champ de ce type s'appelle (`(o.f)(x)`).
  - **`impl` générique d'un concept** (D52) : `impl<T> Zero<Pair<T>> for Pair<T> where T: Zero { fn zero() -> Pair<T> { ... } }` fait satisfaire le concept à chaque instance du struct dont les arguments satisfont le `where` de l'`impl`.
    - **Pour quoi** : les instances d'un struct ou d'un enum générique (`Option<T>` et `Result<T, E>` du prélude compris) qui ont la forme écrite, le *motif* : `Pair<T>`, `Result<T, f64>`, `Duo<T, Box<T>>`, `Box<Option<T>>`. Un argument du motif est un paramètre de l'`impl`, un type sans paramètre, ou une instance faite des deux ; chaque paramètre de l'`impl` y figure. **Pas de spécialisation** : deux `impl` d'un même concept n'ont aucun type en commun (`Duo<T, f64>` et `Duo<i32, U>` se recouvrent sur `Duo<i32, f64>` : erreur ; `Duo<T, f64>` et `Duo<T, i32>` vont ensemble), et un `impl` pour un type particulier que couvre un motif est une erreur. La règle de l'orphelin s'applique comme à tout `impl`.
    - **Ce qu'il donne** : chaque exigence du concept, fonctions, opérateurs et types associés (`type Real = T::Real;`). Ses fonctions sont des génériques ordinaires, vérifiés à la définition, instanciés pour chaque type qui passe par le concept.
    - **À un usage**, `Pair<bool>` ne satisfait `Zero` que si `bool` le satisfait : l'erreur nomme l'`impl` et la contrainte qui manque. `Pair<Pair<f64>>` le satisfait par deux applications.
    - **`where` sur un `impl`** : `impl<T> Pair<T> where T: Add { ... }` et `impl<T> C<S<T>> for S<T> where ...` donnent la clause à chaque fonction du bloc. Contraintes seulement (`Copy`, concepts, `fn(...)` hors `impl` de concept).
    - **Dans un générique**, un type construit sur un paramètre satisfait le concept par cet `impl` : `z::<Pair<U>>()` est accepté quand `U` porte ce que le `where` de l'`impl` demande, et `Pair<Pair<U>>` de même. C'est la seule voie : rien n'est cherché structurellement pour un tel type. Un paramètre sans concept peut être une référence ou une vue, et un type qui en contient ne satisfait aucun concept : `Free<U>` est refusé tant que `U` n'a pas de concept, même si l'`impl` ne demande rien. Les témoins d'une instance que seule la monomorphisation rencontre sont faits à ce moment-là, à partir de l'`impl`.
    - **`Option` et `Result`** ne sont d'aucun module du programme : par la règle de l'orphelin, leur `impl` d'un concept se trouve dans le module du concept.
    - **Tableaux et pointeurs** : le motif peut être un tableau ou un pointeur, ou en contenir : `impl<T, N: isize> Total<[N]T> for [N]T where T: Total` (tous les tableaux, tableaux de tableaux compris), `impl<T> Shape<[3]T> for [3]T`, `impl<T> Addr<*T> for *T` (`*T` et `*mut T` sont deux motifs), `Duo<T, [2]T>`. Mêmes règles : chaque paramètre est dans le motif, deux `impl` n'ont aucun type en commun (`[N]T` et `[4]T` en ont, `[3]T` et `[4]T` non), et un `impl` pour un type précis (`[2]f64`) ne double pas un `impl` générique qui le couvre. Un tel `impl` va dans le module du concept. Le motif peut aussi être un type de fonction (`impl<A, B> Arity<fn(A) -> B> for fn(A) -> B`, un motif par nombre de paramètres ; un paramètre du motif peut y être une référence, `fn(i32, &f64) -> bool` donnant `B = &f64`), et la taille d'un tableau peut être calculée d'un paramètre et de nombres (`[N + 1]T` : les tableaux non vides, `N` valant la taille moins un ; `[2 * N]T` : les tailles paires), le nombre disant alors le paramètre ; `[N + 1]T` et `[4]T` ont un type en commun, `[2 * N]T` et `[3]T` non. **Pas encore là** : une taille de deux paramètres ou d'un produit de paramètres (`[N + M]T`, `[N * N]T`), que rien ne résout. Une référence ou une vue ne sont jamais le type d'un `impl` (un type qui en contient ne satisfait aucun concept).
    - **Condition sur une valeur** : `impl<N: isize> Sz<M<N>> for M<N> where N > 1`. L'`impl` ne vaut que pour les instances qui la tiennent : calculée quand les arguments sont connus, et dans un générique elle doit figurer dans la clause de la déclaration autour, comme pour un appel. Elle ne sépare pas deux `impl` : `where N > 1` et `where N == 1` pour le même motif restent un conflit (pas de spécialisation). Dans l'`impl` d'un struct (`impl<N: isize> M<N> where N > 1 { ... }`), c'est la condition de chacune de ses fonctions.
  - **Conditions sur les types** (D53) : `sizeof(T)` est un `isize`, la taille en octets d'une valeur de type `T` en mémoire ; `is_copy<T>` est un `bool`, vrai quand une valeur de type `T` se copie. Les deux prennent un type quelconque (`sizeof([4]f64)`, `is_copy<Pair<T>>`), sont des expressions constantes, et s'écrivent partout où une expression va : `where sizeof(T) <= 16`, `where is_copy<T>`, `malloc((n * sizeof(P)) as usize)`. Dans une clause `where`, une condition qui interroge un type est calculée quand les arguments de type sont connus ; dans un générique elle suit la règle des conditions sur les valeurs, la fonction autour doit énoncer la même. Deux candidats peuvent ne différer que par `is_copy<T>` et `!is_copy<T>`. Un paramètre de type nu n'est pas une valeur (`where T > 4` est une erreur qui renvoie à `sizeof` et `is_copy`). Les tailles sont celles des cibles 64 bits ; CodeGen s'arrête si l'une d'elles diffère de celle que LLVM donne au type.
  - **Par une fonction générique** (D61) : `fn show<V>(x: &Pair<V>) -> i32 where V: Show` suffit pour que `Pair<i32>` satisfasse `Show`, sans `impl` ; dans `fn f<U>(...) where U: Show`, `Pair<U>` et `[2]U` le satisfont de même.
  - **Exigence générique** (D60) : `concept Fold<T> { fn fold<A>(x: &T, init: A, f: fn(A, f64) -> A) -> A; }`. Le générique appelle `fold(x, 0.0, add)` ou `fold(x, 0i32, count)` ; le type la satisfait par une fonction générique de même forme, dans son `impl` du concept, dans un `impl` générique, ou structurellement. Sa clause `where` contraint ses paramètres propres : `fn fold<R>(x: &T, init: R) -> R where R: Numeric;` (concepts et `Copy` ; une condition sur une valeur ou un `fn(...)` y sont « not supported yet », et ce que `T` doit satisfaire s'écrit dans l'en-tête du concept). Le corps d'un générique ne l'appelle qu'avec un type qui tient la contrainte ; le témoin peut demander moins que l'exigence (`Copy` là où elle demande `Numeric`, rien du tout), jamais plus.
  - **`impl` pour tout type** (D59) : `impl<T> Square<T> for T where T: Numeric { fn square(x: T) -> T { return x * x; } }` donne `Square` à tout type qui satisfait la clause, et à lui seul ; c'est alors le seul `impl` de `Square`.
  - **Concepts du prélude** (D57) : `Zero` (`T::zero()`) et `Numeric` (`Copy`, `Zero`, `+`, `*`) existent sans déclaration ni import, et les types numériques du langage les satisfont ; un type du programme satisfait `Numeric` avec ses opérateurs et un `impl Zero<X> for X`. Un programme qui déclare son propre `Zero` ou `Numeric` utilise le sien.
  - **Concepts déclarés** : `concept Numeric<T> requires Copy<T>, Zero<T> { fn zero() -> T; fn operator+(a: T, b: T) -> T; }`. Un concept a un paramètre de type et une liste d'exigences, des déclarations de fonctions et d'opérateurs sans corps qui le mentionnent ; `requires` ajoute `Copy` ou les exigences d'un autre concept. `where T: Numeric` les rend disponibles dans le corps : `a + b` est l'opérateur exigé, `f(x)` la fonction exigée (elle s'ajoute aux fonctions du même nom), `T::zero()` une exigence dont aucun paramètre ne mentionne `T`. Tout le reste est une erreur à la définition (« operator '*' does not apply to 'T': none of its concepts requires it »). Un paramètre peut porter plusieurs concepts.
  - **Satisfaction, structurelle** (D27) : vérifiée à l'appel, type par type. Pour chaque exigence, une fois `T` remplacé par le type : l'opérateur du langage s'il existe avec cette signature (`+` sur `f64`), sinon une fonction non générique de **signature exactement égale**, prise parmi les fonctions libres et celles des `impl` du type ; pour une exigence appelée `T::nom`, parmi les seules fonctions d'un `impl` du type (`impl f64 { fn zero() -> f64 }`). Pas d'emprunt implicite : `fn operator+(a: &Q, b: &Q) -> Q` ne satisfait pas `fn operator+(a: T, b: T) -> T`. Une fonction `extern "C"` ne compte pas (son appel demande `unsafe`), les fonctions de `math` non plus pour l'instant. Un paramètre de type satisfait un concept s'il le porte, ou un concept qui le requiert. L'erreur nomme la contrainte et ce qui manque : « 'Q' does not satisfy 'T: Numeric', which 'twice' requires », puis « there is no 'operator+(Q, Q) -> Q' ».
  - **Un type contraint par un concept ne contient ni référence ni vue** (D29) : un type qui en contient ne satisfait aucun concept déclaré. C'est la contrainte « sans emprunt » annoncée plus haut : dans le corps, le résultat d'une exigence ne pointe nulle part, donc `acc = acc + a[i] * b[i]` et `return sum(&local)` passent les garde-fous de §3.4. Sans elle, `dot<T>` ne s'écrit pas. `Copy` seul ne dit toujours rien des emprunts.
  - **Témoins** : les fonctions trouvées pour un couple (concept, type) sont cherchées une fois et gardées pour tout le programme (`ASTContext::Witnesses`). Dans le HIR générique, l'appel d'une exigence est l'appel d'un *slot*, fonction sans corps propre au paramètre ; la monomorphisation le remplace par l'appel direct du témoin, ou par l'opérateur du langage avec ses contrôles debug. Aucun coût à l'exécution : à `-O2`, `dot` sur un struct complexe est inliné.
  - **`impl Concept<X> for X { ... }`** (D27, l'adaptateur) : donne au type les fonctions qui lui manquent pour satisfaire le concept. Chaque fonction du bloc a la **signature exacte** d'une exigence, `T` remplacé par `X` ; une fonction qui n'est pas une exigence est une erreur. Le bloc peut n'en donner qu'une partie : le reste est cherché structurellement, et l'`impl` est refusé si le type ne satisfait toujours pas le concept (« with this impl, 'P' still does not satisfy 'Numeric' »). Ce que donne l'`impl` passe **avant** la recherche structurelle, y compris avant l'opérateur du langage. Ces fonctions s'appellent à travers le concept : dans un générique contraint, ou, sur un type connu, par l'exigence elle-même (D66) : `total(&v)` quand le type de `v` satisfait le concept par un `impl`, `Q::zero()` pour une exigence sans paramètre du type (`f64::zero()`, `C64::Real::zero()`). Cela vaut dans un générique pour un type fait de ses paramètres (`total(&d.b)` avec `b: [2]T`, par l'`impl` des tableaux) : le témoin est celui de chaque instance. Une fonction du programme de ce nom et de la même signature passe avant (l'appel direct garde alors son sens d'avant, l'`impl` restant celui des génériques) ; `X::nom` n'est cherché dans les concepts que si aucun `impl` du type n'a ce nom ; deux concepts qui donnent la même exigence au type sont une ambiguïté, sauf des jumeaux `const` (la `const fn` vaut pour les deux). `zero()` sans argument reste inconnu. Une exigence générique s'appelle de même (`fold(&p, 4)`, `fold::<i32>(&p, 7)`), ainsi qu'en méthode (`v.total()`, le receveur emprunté comme pour toute méthode, D62) et par le module du concept (`tot::total(&v)`, pour un concept `pub`). `X` est un type quelconque sans emprunt : struct, enum, scalaire (`impl Zero<f64> for f64`), tableau (`impl Numeric<[2]f64> for [2]f64`). Symbole : `C`, le nom du concept, puis celui d'une fonction d'`impl` du type.
  - **Cohérence** (D24) : un seul `impl` par couple (concept, type), le second est une erreur ; les témoins d'un couple sont cherchés une fois, quel que soit le site d'appel. La **règle de l'orphelin** est vérifiée depuis les modules (D37, `test/modules/coherence.sverd`) : le critère 6 de M3 est atteint.
  - **`Clone`** : concept prédéfini (§3.5), second après `Copy`. À la différence de `Copy`, il a une exigence, `clone`, et passe donc par les slots et les témoins comme un concept déclaré.
  - **Types associés** : `concept Scalar<T> { type Real; fn abs(x: T) -> T::Real; }` déclare un type que chaque type satisfaisant le concept nomme dans son `impl` : `impl Scalar<Cx> for Cx { type Real = f64; ... }`. `T::Real` s'écrit dans les exigences du concept, dans celles d'un concept qui le requiert, et partout dans un générique où `T` porte le concept (signature, corps, `Box<T::Real>`, `View<T::Real, 1>`). Deux concepts de `T` qui déclarent le même nom rendent `T::Real` ambigu.
    - **Seul un `impl` les donne** : un concept qui a un type associé n'est pas satisfait structurellement. L'`impl` peut ne donner que les types (`impl Scalar<f32> for f32 { type Real = f32; }`) : les fonctions sont alors cherchées comme d'habitude, `T::Real` remplacé. Un type associé manquant, en double ou inconnu du concept est une erreur de l'`impl`.
    - **À la définition**, `T::Real` est un type abstrait, distinct de tout autre : rien ne s'y applique que ce que les exigences prennent ou rendent, et ce que sa déclaration demande. Il ne contient ni référence ni vue (l'`impl` le refuse, même règle que pour le type lui-même, D29).
    - **Contraintes** (D30) : elles s'écrivent dans le concept, `type Real: Copy, Numeric;`, et nulle part ailleurs (`where T::Real: Numeric` est refusé, avec un message qui renvoie au concept). `Copy` fait qu'une valeur de type `T::Real` se copie ; sans lui elle est déplacée. Un concept donne à `T::Real` ses opérateurs et ses fonctions (`abs2(x) + abs2(y)`), et permet de le passer à un générique qui demande ce concept ou un concept qu'il requiert. Chaque `impl` est vérifié : le type donné doit satisfaire chaque contrainte, sinon l'erreur dit laquelle et pourquoi. Un concept qui requiert `Copy` rend le type associé `Copy`.
    - **À l'instance**, `T::Real` est le type de l'`impl` : `norm(z)` sur un `Cx` rend un `f64`. À l'appel, `T::Real` ne sert pas à déduire `T` ; les arguments sont comparés une fois `T` connu.
    - **D'un type associé** : le concept qui contraint un type associé peut en avoir lui-même, et être celui qui le déclare (`concept Scalar<T> { type Real: Scalar; fn re(x: T) -> T::Real; }`). `T::Real::Real` s'écrit alors comme un type, aussi loin que le programme va (`T::Real::Real::Real`, `T::Real::Real::one()`, `re(re(re(x)))`), et `C64::Real::Real` pour un type connu. Un `impl` dont le type donné doit satisfaire le concept en cours de vérification (`impl Scalar<f64> for f64 { type Real = f64; }`) est accepté : la question déjà posée est tenue pour vraie si le reste l'est. Deux concepts de la contrainte qui déclarent le même nom rendent `T::Part::Real` ambigu.
    - **D'un type qui n'est pas un paramètre** : `f64::Real`, `Cx::Real` est le type que l'`impl` d'un concept pour ce type donne sous ce nom, partout où un type s'écrit (champ, signature, corps, autre `impl`). Le concept n'est pas nommé : c'est une ambiguïté si deux concepts donnent à ce type un type associé de ce nom. Le type est un nom seul : `Pair<i32>::Real` et le type d'un autre module écrit par son chemin sont « not supported yet », comme, dans un champ ou une signature, le type associé que donne un `impl` générique (`impl<T> C<T> for T`), qui n'est connu que dans les corps.
  - Une lambda s'écrit dans une fonction générique (§3.8) : ses paramètres et ses captures peuvent avoir les types de la fonction, son type de fermeture est propre à chaque instance. Elle se passe à un générique (`where F: fn(T) -> T`), s'appelle, se convertit en `fn(...)` sans capture, et s'imbrique.
  - Une fonction générique s'utilise comme valeur (§3.8) : c'est une de ses instances, dont les arguments sont écrits (`let f = id::<i32>;`) ou viennent du type de fonction attendu (`let g: fn(i32) -> i32 = id;`, un argument `apply(id, 3)`). Pour une fonction d'un `impl` générique, les arguments de l'`impl` sont avec le type : `P::<i32>::get`, ou `P::get` devant un type attendu. Sa clause `where` est vérifiée là.
  - Une fonction que les concepts d'un type associé demandent du type lui-même s'appelle par ce type : `T::Real::zero()`, comme `T::zero()`.
  - **Plusieurs paramètres** (D67) : `concept Mul<T, Rhs> { type Out; fn mul(a: &T, b: &Rhs) -> T::Out; }`. Le premier paramètre est le type qui satisfait le concept ; les autres, types ou valeurs (`concept Sized<T, N: isize>`), sont donnés avec lui : `impl Mul<Mat, Vec> for Mat`, `where M: Mul<V>`. `Mul<Vec>` et `Mul<Mat>` sont alors deux concepts d'un paramètre : un type peut avoir un `impl` de chacun, avec chacun son `Out`, et un paramètre contraint par les deux rend `M::Out` ambigu. Tout le reste est celui d'un concept ordinaire : cohérence (module du concept ou du type), satisfaction structurelle sans type associé, `impl` génériques (`impl<T> Mul<Mat<T>, Vec<T>> for Mat<T>`), dont deux n'ont en commun aucun couple de type et d'arguments (`Mul<P<T>, T>` et `Mul<P<T>, P<T>>` sont deux ; `Mul<P<T>, T>` et `Mul<P<T>, f64>` se recouvrent). Un argument qui n'apparaît que dans la contrainte ne se déduit pas d'un appel : il s'écrit (`head::<[3]f64, 3>(&a)`). Pas de valeur par défaut. Un tel concept peut être requis par un autre (`concept Ring<T> requires Mul<T, T>`, le premier argument étant le paramètre du concept) ou demandé d'un type associé (`type Vec: Scaled<f64>, Mul<T>;`, sans le premier argument, comme dans un `where`) : le générique contraint a alors ses exigences et ses types associés (`R::Out`). Un paramètre d'`impl` peut n'être que dans les arguments du concept (`impl<V> Mul<Mat, V> for Mat where V: Val`, pour un type précis comme pour un motif) ; un `impl` pour des arguments précis (`impl Mul<Mat, Vec> for Mat`) ne le double pas. Son exigence s'appelle sur des types connus comme celle d'un concept ordinaire (D66 : `mul(&m, &v)`, `m.mul(&v)`, les arguments disant de quel `impl` il s'agit), et `Mat::Out` est le type associé d'un type qui n'a qu'un `impl` du concept, ambigu s'il en a deux.
  - **Rang générique** (D68) : le rang d'une vue ou d'un `Array` peut être un paramètre de valeur, `fn scale<R: isize>(v: View<mut f64, R>, k: f64) { v = v * k; }`, déduit de l'argument (un `Array<f64, 2>` passé donne `R = 2`, D21) ou écrit (`scale::<2>(a, k)`). Dans le générique le rang est opaque : sont permis `v.len()`, `v.extent(d)`, `v.stride(d)`, `as_ptr`, `view()`, `R` comme valeur, l'affectation de tableaux (§3.6) entre opérandes entiers, la boucle sur les éléments `for x in v` (§3.8, D69) et le passage à un autre générique sur le rang ; sont refusés l'indexation et les sections (« is not indexed: its rank is the parameter 'R' »). Chaque instance a le nid de boucles de son rang, le même que celui écrit à la main (vérifié dans l'assembleur) ; un rang hors de 1 à 7 est refusé là où l'instance est demandée. La disposition (`Strided`) est celle de la signature. `v.split_at(k)` y coupe la dernière dimension de chaque instance et `v.split_at(k, d)` la dimension `d`, vérifiée dans chaque instance (les moitiés sont alors `Strided`) ; le résultat est un `Split<T, R>`, qui s'écrit aussi dans une signature et dont `R` se déduit. Le rang peut être **calculé** des paramètres, `fn lift<N: isize>(a: View<f64, N>, b: View<mut f64, (N + 1)>)` : mêmes expressions que pour une taille de tableau, `N` se déduit d'un argument où il est seul (`a`), pas de `(N + 1)` ni de `(2 * N)`, et deux rangs sont le même quand ils s'écrivent de même (`N + 1` n'est pas `1 + N`). `Array::<T, R>::new` et `from_raw` n'y listent pas leurs extents, dont le nombre n'est pas connu : ils les prennent dans un `[R]isize` (D101), que l'on remplit (`let mut e = [0; R];`) ou que `extents(v)` donne ; `Array::<T, R>::like(v)` (D70) est `Array::<T, R>::new(extents(v))`. La forme vaut aussi pour un rang connu. **`match` sur le rang** (D79), le `select rank` de Fortran 2018 : `match R { 1 => { return v[0]; } 2 => { return v[0, 0]; } _ => { return sum(v); } }`. Dans le bras d'un littéral, `R` vaut ce nombre pour tous les types : `v: View<T, R>` y est une `View<T, 2>`, qui s'indexe, se sectionne et se passe à une fonction de rang 2 ; dans le bras `_`, obligatoire, le rang reste opaque. Chaque instance ne contient que le bras de sa valeur, les autres n'y sont pas même compilés. Cela vaut pour tout paramètre de valeur (`match N` avec un `[N]f64`), dans une `const fn` aussi, et les `match` s'emboîtent. **Pas encore là** : l'indexation par un tableau d'indices (§13, point 53).
  - **Type d'un paramètre de valeur** : un type entier ou `bool` (`fn k<K: i32>()`, `struct Flag<B: bool>`). L'argument est une expression constante de ce type : `Flag<true>`, `k::<C>()` avec `const C: i32`, `pick::<!YES>(a, b)` ; un entier sans suffixe prend le type du paramètre s'il y tient (`small::<200>()` pour un `u8`, `300` refusé). Un paramètre passé à un autre générique a le même type. Seul un `isize` sert de taille de tableau ou de rang, et entre dans une expression (`N + 1`) parmi des arguments. Une comparaison parmi des arguments s'écrit entre parenthèses.
  - **Pas encore là** (« not supported yet ») : `sizeof` ou `is_copy` d'un type qui dépend d'un paramètre dans le type d'un champ ou d'un paramètre (celui d'un struct ou d'un enum connu y est admis : `struct Buf { raw: [sizeof(S)]u8 }`, quel que soit l'ordre des déclarations ; un type qui a besoin de sa propre taille est refusé). Un opérateur générique a les mêmes clauses qu'une fonction : une contrainte `fn(...)` (`fn operator+<F>(a: W<F>, b: f64) -> f64 where F: fn(f64) -> f64`, la signature du callable disant les paramètres qu'elle nomme), et il peut être l'exigence d'un concept (`concept Scale<T> { fn operator*<U>(a: T, b: U) -> T; }`), que satisfait un opérateur générique de même forme. `extern "C"` et `main` ne sont jamais génériques.

### 3.10 Évaluation à la compilation (le « langage dans le langage »)

- **Interprétation (a), DÉCIDÉ** : le sous-ensemble compile-time du **même langage**.
- `const fn` : fonction exécutable à la compilation (pas d'I/O, pas d'allocation heap, pas d'`unsafe`, appelle uniquement des `const fn`). Ensemble : entiers, flottants, booléens, structs, tableaux stack, boucles bornées, récursion bornée.
- **`const fn` générique** (D65) : `const fn twice<T>(x: T) -> T where T: Num { return x + x; }`, avec paramètres de type ou de valeur, dans un `impl` générique aussi. Une expression constante l'appelle pour des types connus (`const N: isize = twice(4);`, `[twice(3)]u8`) : l'interpréteur en fait une instance par liste d'arguments, à la demande. Dans son corps, seule une exigence que le concept déclare `const fn` s'appelle : `concept Num<T> requires Copy<T> { const fn operator+(a: T, b: T) -> T; }`. Le témoin d'une telle exigence est un opérateur du langage ou une `const fn`, contrôlé à l'`impl` (« 'Add2' requires 'add' as a 'const fn' ») ou à la satisfaction structurelle ; une `const fn` peut aussi témoigner d'une exigence ordinaire. `Numeric` et `Zero` du prélude n'ont pas d'exigence `const fn` : leurs jumeaux `ConstZero` (`const fn zero() -> T`) et `ConstNumeric` (`Copy`, `ConstZero`, `const fn operator+`, `const fn operator*`) en ont, et les types numériques du langage les satisfont (§13, point 50). Les jumeaux sont indépendants : un type du programme qui veut les deux donne `zero` aux deux, et `where T: Numeric, T: ConstNumeric` ne rend pas `x + x` ambigu, l'exigence `const fn` valant pour sa jumelle. Une instanciation qui ne finit pas est arrêtée comme pour tout générique.
- `const X: T = expr;` : constante calculée à la compilation.
- Les prédicats `where` et les paramètres de valeur sont des **expressions constantes**, calculées par le même interpréteur.
- Mise en œuvre : un **interpréteur sur HIR** (§6.3, M3), donc un seul évaluateur et une seule sémantique partagés avec le reste du compilateur. Évolution possible : compiler la `const fn` avec LLVM ORC JIT et l'exécuter.
- Alternative (b) : un mini-langage déclaratif distinct pour les contraintes. Écartée (§13, point 2).
- **Précisions (PROPOSITION, mises en œuvre en M3)** :
  - **Contextes constants** : l'initialiseur d'un `const`, la taille d'un tableau (`[N]T`, `[v; N]`) et le rang d'un `Array` ou d'une `View`. Eux seuls forcent l'évaluation. Ailleurs, l'appel d'une `const fn` est un appel ordinaire, exécuté au run time.
  - **`const`** : au niveau du module seulement, avec un type obligatoire. Les constantes se déclarent dans n'importe quel ordre ; une dépendance circulaire est une erreur. Une variable locale de même nom masque la constante. Une constante n'a pas d'adresse : son usage est remplacé par sa valeur.
  - **Ce qui est une erreur à la compilation** : tout ce qui est indéfini ou un panic au run time, quelles que soient les options de contrôle. Overflow d'un entier signé, division par zéro, décalage hors bornes, indice hors bornes, conversion flottant vers entier hors bornes, pas de boucle nul, `panic` et `assert` qui échoue. L'arithmétique non signée boucle et la division flottante par zéro donne un infini, comme au run time.
  - **Limites de l'interpréteur** : 20 millions de pas et 256 appels imbriqués. Passer un agrégat par valeur compte autant de pas qu'il a d'éléments : la limite de pas borne aussi la mémoire. Les dépasser est une erreur qui évoque une boucle ou une récursion sans fin.
  - **Hors de l'ensemble pour l'instant** (« not supported yet ») : les références (donc les paramètres `&T`), les lambdas et les valeurs de type fonction. Pointeurs, vues, `Array` et chaînes en sont exclus par nature ; `panic` garde son message littéral.
  - **`math`** : seules `sqrt`, `floor`, `ceil`, `round`, `trunc`, `copysign`, `fma`, `abs`, `min` et `max` sont évaluées (celles que `Math.inc` déclare `const`, et les trois du compilateur), parce que IEEE 754 fixe leur résultat. `sin`, `exp`, `pow` et les autres donneraient le résultat de la libm du compilateur, pas celui de la cible : refusées dans une `const fn` pour l'instant.
  - **Limite d'ordre** : dans le type d'un champ ou d'un paramètre, une expression constante se limite aux littéraux, aux opérateurs et aux constantes définies de même ; un appel de `const fn` y est refusé (« not supported yet »). Le corps d'une fonction ne peut être vérifié qu'une fois toutes les déclarations connues. À lever avec l'instanciation des génériques.

### 3.11 Flottants (D13)

- Sémantique IEEE stricte par défaut.
- **Contraction FMA** autorisée (flag `contract` sur chaque opération), comme les compilateurs Fortran : DÉCIDÉ (Fortran). Elle ne s'arrête pas à l'expression : `let t = a * b; return t - c;` peut devenir un FMA, comme avec gfortran et à la différence de Clang (D46). Conséquence assumée : les résultats peuvent différer bit à bit entre une cible avec FMA et une cible sans. `-ffp-contract=off` la désactive.
- **Précisions** (mises en œuvre) : un littéral `f32` est le `f32` le plus proche de ce qui est écrit, sans passer par un `f64` ; un littéral qu'aucune valeur du type ne représente est une erreur. La conversion d'un flottant vers un entier qui ne le contient pas (NaN compris) est un panic avec les contrôles debug et n'est pas définie sans eux, comme un débordement d'entier signé ; à la compilation c'est une erreur (§3.10).
- `reduce(+: s) for ...` accorde `reassoc` et `nsz` **aux seules opérations de cette réduction** (cf. §3.13).
- `reduce(min: m)` et `reduce(max: m)` sur des flottants : résultat non spécifié en présence d'un NaN, comme `MINVAL` et `MAXVAL` en Fortran. Le lowering exact est choisi en M-1 pour que la réduction vectorise.
- Attribut `[[fastmath]]` sur une fonction ou un bloc pour un contrôle plus large. Jamais global par défaut. Le respect des parenthèses dans ces portées (règle Fortran) est OUVERT (§13).

### 3.12 Gestion d'erreurs (D9)

- Aucune exception. Les fonctions faillibles retournent `Result<T, E>` ou `Option<T>`, qui sont des **enums**.
- **Enums** en deux temps :
  - sans charge utile (`enum Status { Ok, Singular }`) dès M1 : représentation entière, comparaison par `==`. Ils servent aussi à `import c` ; une variante peut donner sa valeur, comme en C (`enum Color { Red, Green = 5, Blue }` : 0, 5, 6 ; D47) : un littéral entier qui tient dans un `i32`, deux variantes n'ayant jamais la même valeur. C'est la valeur que rend `c as i32` et celle en mémoire. Refusé (« not supported yet ») dans un enum à charges ;
  - à charge utile (`enum Option<T> { None, Some(T) }`), `match`, `Option`, `Result` en M3b, juste après les génériques. Entre-temps, la bibliothèque utilise des codes de retour.
- **Types somme** (D32 ; tranché le 2026-12-11) :
  1. **Variantes** : charges positionnelles seulement, `Circle(f64)`, `Rect(f64, f64)`. Pas de champs nommés : une variante qui en a besoin porte un struct.
  2. **Construction** : toujours qualifiée, `Shape::Circle(1.0)`, `Shape::Empty`, `Option::Some(x)`. Les arguments de type d'un enum générique se déduisent des charges et du type attendu, sinon s'écrivent (`Option::<f64>::None`).
  3. **Représentation** : une étiquette `u8`, puis une zone commune à toutes les variantes, de la taille de la plus grande charge et à l'alignement le plus strict. Un enum sans aucune charge reste l'entier de 32 bits de C. Une seule niche, garantie par l'ABI : `Option<&T>` et `Option<&mut T>` sont un pointeur, nul pour `None`.
  4. **Propriété** : un enum est move-only dès qu'une charge l'est, et contient un emprunt dès qu'une charge en contient un (les règles d'un struct ; une charge peut être une référence, contrairement à un champ de struct). Le détruire détruit ce que porte la variante en place. Pas de `drop` écrit par le programme sur un enum.
  5. **`match` est une instruction** : chaque bras est un bloc. `let x = match ...` ne s'écrit pas.
  6. **Motifs** : `_`, un littéral entier ou booléen, ou une variante suivie d'un nom ou d'un `_` par charge (`Shape::Rect(w, _)`). Pas de motifs imbriqués, de gardes ni d'alternatives.
  7. **Exhaustivité** : sur un enum, chaque variante une fois ou `_` pour le reste, et l'erreur nomme la variante qui manque ; sur un entier, `_` obligatoire ; sur un `bool`, `true` et `false` ou `_`. Un bras répété ou placé après `_` est une erreur.
  8. **Liaison** : `match e` lie les charges par valeur (copie, ou déplacement qui consomme `e`) ; `match &e` lie des `&T`, `match &mut e` des `&mut T`.
  9. **`try`** : sur un `Result<T, E>`, la fonction retourne un `Result<U, E>` de même `E`, sans conversion d'erreur ; sur un `Option<T>`, elle retourne un `Option<U>`. Interdit dans un `parallel for` et dans une `const fn`.
  10. **`Option` et `Result`** : deux enums génériques ordinaires, écrits en Sverd dans un prélude ajouté à chaque unité. `==` n'est pas défini sur un enum à charge (on filtre, ou on écrit `operator==`). Un enum à charge ne se passe pas à une fonction `extern "C"`, sauf `Option<&T>`.
  - **Précisions sur `match`** (mises en œuvre) :
    - Le sujet est évalué une fois. Son type décide de la liaison : un `&T` ou un `&mut T` (une variable de ce type comme `&e`) lie des références, tout autre type lie les valeurs.
    - **Par valeur** : si aucun nom ne prend une valeur move-only, le sujet est lu en place et reste entier (`match slot { Slot::Free => { ... } _ => { ... } }` ne consomme pas `slot`). Dès qu'un bras nomme une valeur move-only, le match prend le sujet entier, qui doit pouvoir être déplacé (une variable ou un temporaire, pas un champ ni un élément) ; dans le bras choisi, ce que le motif laisse de côté par `_` est détruit à l'entrée du bras, et dans un bras sans nom le sujet est détruit à la sortie du match.
    - **Par référence** : une charge qui est elle-même une référence est liée telle quelle. Les noms suivent les garde-fous de §3.4 comme une référence sur un champ : on ne les retourne pas s'ils désignent une variable locale, et on ne les utilise plus après une affectation du sujet.
    - Un nom de motif n'est pas `mut`. Un bras peut être suivi d'une virgule.
    - Sur un entier, les motifs sont des littéraux, éventuellement négatifs, du type du sujet ; sur un enum sans charge, ses variantes. Un `match` sur un entier, un `bool` ou un enum sans charge est permis dans une `const fn`.
    - Une fonction dont le corps finit par un `match` dont tous les bras retournent retourne sur tous les chemins.
  - **Précisions sur les enums génériques et le prélude** (mises en œuvre) :
    - `enum Option<T> { None, Some(T) }` : paramètres de type et de valeur comme un struct, une instance par liste d'arguments (`Option<f64>`), pas de `where` pour l'instant.
    - L'instance d'une variante est celle que le chemin écrit (`Option::<f64>::None`), sinon celle que le contexte attend (`let o: Option<f64> = Option::None;`, `return Result::Ok(x);`, un argument), sinon celle que ses valeurs donnent (`Option::Some(1.5)`). Faute des trois, l'erreur demande de l'écrire. Un motif s'écrit avec le nom du générique : `Option::Some(x)`.
    - **Prélude** : `Option<T>`, `Result<T, E>` et les fonctions `is_some`, `is_none`, `unwrap`, `unwrap_or`, `is_ok`, `is_err`, `unwrap` sont écrits en Sverd et ajoutés à chaque unité (`-fno-prelude` les retire). Ce sont des fonctions génériques libres, qui prennent `&Option<T>` ou `Option<T>` : `is_some(&o)`, `unwrap(o)`. Un programme ne peut pas redéclarer `Option` ni `Result` ; il peut surcharger les fonctions. Une erreur dans le prélude se lit `<prelude>:ligne:colonne`.
    - **Niche** : `Option<&T>` et `Option<&mut T>` sont un pointeur, tenu dans un registre, nul pour `None`. C'est le seul enum à charge qui se passe à une fonction `extern "C"` et qu'elle retourne : il déclare un pointeur que C peut donner nul.
  - **Précisions sur `try`** (mises en œuvre) :
    - `try e` est un opérateur préfixe, de la priorité de `-`. `e` est un `Option<T>` ou un `Result<T, E>` du prélude, et `try e` vaut le `T`. La fonction (ou la lambda) qui le contient retourne le même enum : `Option<U>` pour l'un, `Result<U, E>` de même `E` pour l'autre.
    - Le test se fait **avant l'instruction** qui contient le `try` : la valeur de `e` va dans un temporaire, son étiquette est lue, et la fonction retourne le `None` ou l'`Err`. C'est un `return` ordinaire : il exécute les destructions en attente, dans l'ordre inverse des déclarations (§3.5).
    - L'ordre reste celui du source : ce qui a un effet et précède le `try` dans son instruction est évalué d'abord, dans une variable (`f(g(), try h())`, `P { a: f(), b: try g() }`, `f() + try g()`, `a[i()] += try g()`, `max(f(), try g())`), et ce que ces opérandes ont créé est détruit si le `try` retourne. Dans un opérande qui n'est pas toujours évalué (droite de `&&` ou `||`, branche de `c ? x : y`), le `try` n'est fait que si l'opérande l'est.
    - Dans la condition d'un `while`, le `try` est refait à chaque tour ; dans les bornes ou le pas du premier indice d'un `for`, une fois avant la boucle. Dans les bornes d'un indice interne (`for j in 0..n, i in 0..try m(j)`), il est refusé (« not supported yet »).
    - Interdit dans une `const fn` et dans une expression constante.
  - **En place** : les dix points. **Pas encore là** (« not supported yet ») : `try` après un opérande d'une expression de tableaux ou dans un choix par élément, dans les bornes d'un indice interne d'un `for`, un enum à charge dans une expression constante ou une `const fn`.
- `panic(msg)` : affiche le message, puis `abort`. Le processus s'arrête sans core dump (le message a dit quoi et où) ; l'option `-fcore-dump` en demande un, là où le système les écrit. Le panic d'une fonction du prélude (`unwrap`) est situé à l'appel, pas dans le prélude. C'est un appel `noreturn cold` qui n'alourdit pas le CFG. `assert(cond)` est actif en debug et peut être désactivé en release.
- **Propagation** : opérateur préfixe `try e` (M3b). Si `e` vaut `Err(x)` ou `None`, la fonction courante retourne cette erreur ; sinon `try e` vaut la valeur contenue.
- Le `?` postfixe n'est pas retenu : il entrerait en conflit avec le ternaire `c ? a : b`, conservé (famille C, et expressions conditionnelles de Fortran 2023).

### 3.13 Boucles et parallélisme

- **`for i in a..b step s`** : boucle canonique. `i` est de type `isize`, immuable dans le corps. Les bornes et le pas sont évalués une fois. Le pas est non nul (vérifié en debug) ; un pas négatif donne une boucle descendante (`for i in n-1..=0 step -1`).
- **Nombre d'itérations** calculé à l'entrée, comme pour le `DO` de Fortran : `max(0, ceil((b - a) / s))` pour `a..b`, `max(0, floor((b - a) / s) + 1)` pour `a..=b` (divisions réelles). Le compilateur itère un compteur `k` de 0 au nombre d'itérations et pose `i = a + k * s` : aucun dépassement n'est possible dans la boucle.
- **Forme multi-indice** : `for j in 0..n, i in 0..m { ... }` est un nid dont le premier itérateur est le plus externe. `break` y quitte la boucle la plus interne et `continue` passe à son itération suivante (D76).
- **Boucle sur les éléments** (D69) : `for x in v { ... }`, où `v` est un `Array` ou une `View` de rang quelconque, visite tous les éléments dans l'ordre du stockage (le premier indice varie le plus vite). `x` est une copie de l'élément, immuable : l'écriture se fait par une affectation de tableaux (§3.6). `reduce(...)` et `parallel` s'y appliquent comme à un nid. C'est un nid de boucles sur les extents, écrit par le lowering ; `continue`, `return` et `break` y sont permis (`break` quitte la boucle entière, quel que soit le rang), et la boucle n'existe pas dans une `const fn`. C'est la seule façon de lire les éléments quand le rang est un paramètre (§3.9, D68).
- **`parallel for`** (D20) : sémantique de `DO CONCURRENT`. Le programmeur affirme que les itérations sont indépendantes et exécutables dans n'importe quel ordre. Le compilateur choisit la mise en œuvre : vectorisation en v1, threads en M7 au-delà d'un seuil de coût.
  - Sur un nid, utiliser la forme multi-indice : l'indépendance porte alors sur tout l'espace d'indices. LLVM ne vectorise que la boucle interne, et une annotation posée sur la seule boucle externe ne lui sert pas.
  - **Localité** : dans le corps, une variable déclarée hors de la boucle est en lecture seule, sauf les variables de `reduce`. Une variable de dehors dont le type contient une `&mut` (une référence, une closure qui a capturé en `&mut`) n'y est pas utilisable du tout, parce qu'un appel écrirait à travers elle depuis chaque itération (D42) ; seule une `&mut` vers un tableau l'est, pour en écrire les éléments. Les écritures passent par des éléments de tableaux ou de vues, ou par des variables déclarées dans le corps. Vérifié statiquement.
  - `break`, `continue`, `return` et `try` sont interdits (D50) : la boucle fait toutes ses itérations, chacune jusqu'au bout. Au programmeur de découper son corps avec `if`. Il en va de même dans un `reduce(...) for`. Une boucle ordinaire écrite dans le corps garde son `break` et son `continue`.
  - **Threads** (D49) : avec `-fthreads`, la première boucle d'un `parallel for` est partagée entre les threads du runtime OpenMP de LLVM (`libomp`, partage statique en parts contiguës, `OMP_NUM_THREADS`). Le corps devient une fonction ; ce qu'il utilise de dehors est partagé, ce que la règle de localité rend sûr. En dessous d'un seuil d'itérations la boucle reste sur un thread. Le seuil vient du coût du corps, compté en instructions à sa sortie de CodeGen (un appel en vaut dix, le corps d'une boucle interne compte autant de fois qu'elle a d'itérations) : `-fthreads-min=` (1000 par défaut) est le seuil du corps le plus simple, un élément lu, calculé et écrit ; un corps qui coûte k fois plus se partage dès k fois moins d'itérations, jamais moins de 2 ; quand la longueur d'une boucle du corps n'est connue qu'à l'exécution mais avant la région (`0..a.extent(0)`, `1..n - 1` : des nombres, des variables et des extents de dehors, leurs sommes, différences et produits, avec un pas écrit), son compte est calculé avant la région et le seuil avec lui ; un corps qui contient une boucle dont rien ne donne la longueur avant la région (un `while`, une borne qui dépend de l'itération) se partage dès 2. Avec `reduce`, chaque thread réduit dans une variable à lui, qui part du neutre de l'opération, et les parts sont combinées après la boucle dans l'ordre des threads, qui est celui des itérations : le résultat dépend du nombre de threads, pas de leur ordre d'arrivée. Une réduction par un opérateur du programme (`+` ou `*` sur un type qui n'est pas un nombre du langage) est partagée quand le type a un neutre : son `zero()` pour `+`, son `one()` pour `*`, ceux dont partent `sum` et `product` (D73, D77) ; chaque thread part du neutre, et les parts sont jointes par l'opérateur, `v = v op part`, dans l'ordre des threads. L'opérateur n'a pas à être commutatif ; il doit être associatif et `zero()` ou `one()` son neutre, ce que le `reduce` affirme déjà. Sans neutre, la boucle reste sur un thread. Un `parallel for` imbriqué n'est jamais partagé (D107) : écrit dans le corps d'un autre, il n'affirme que l'indépendance de ses tours, pour la vectorisation ; dans une fonction appelée depuis la région, il s'y exécute sur un seul thread, ce que fait OpenMP par défaut pour une région imbriquée (vérifié : niveau 2, un thread). Une première boucle trop courte pour les threads (`parallel for c in 0..3, j in 0..n, i in 0..m`, trois canaux d'une image) est jointe par les suivantes du nid, à la manière de `collapse` d'OpenMP : tant qu'elle et celles déjà jointes ont moins de quatre itérations par thread, la boucle suivante les rejoint, et les threads se partagent les itérations de l'ensemble, dont chacun déduit ses indices par division. Le choix est fait à l'exécution, avant la région ; une première boucle assez longue reste seule. Ne joint qu'une boucle qui est la seule instruction de la précédente, un `parallel for` dont les bornes ne lisent aucun indice du nid et ne peuvent pas paniquer (des nombres, des variables et des extents de dehors, leurs sommes, différences et produits), et qui a elle-même une boucle dedans : la plus interne reste entière, pour le vectoriseur ; avec les contrôles debug, les boucles ont leurs contrôles et rien ne joint. Le seuil de coût reste celui des itérations de la première boucle, le travail étant le même ; deux itérations en tout suffisent alors à partager.
  - Lowering v1 : métadonnées `llvm.loop.parallel_accesses` et `llvm.access.group` sur chaque boucle du nid, pour que le vectorizer saute l'analyse de dépendances.
  - **Ordre des boucles** (D106) : à `-O3`, le compilateur réordonne les boucles d'un nid parfait de `parallel for` pour que la plus interne parcoure le premier indice de ses tableaux, le pas d'un élément en ordre colonne. `parallel for i in 0..m, j in 0..n { c[i, j] = ... }`, écrit dans l'ordre de C, s'exécute comme `parallel for j in 0..n, i in 0..m`. Le nid n'est pas touché quand il a un `reduce` (la somme serait faite dans un autre ordre), quand une borne lit une variable du nid, quand le corps appelle une fonction, ou avec les contrôles debug. `-fno-interchange` l'éteint, `-finterchange` l'allume à `-O1` et `-O2`.
  - **Précisions** (mises en œuvre) :
    - **Ce qui compte pour une écriture** hors du corps (D35) : une affectation dont la place part d'une variable déclarée hors de la boucle (`k = i`, `s.n = i`, `t[0] = 1.0` sur un tableau `[N]T`, `*p = x`, `v = w` entre deux vues), un emprunt `&mut` d'une telle variable, sa capture `[&mut k]` par une lambda. Un élément d'un `Array` ou d'une `View` (`y[i] = ...`), une section (`a[.., i] = ...`) et une affectation de tableaux sont permis.
    - **Boucles imbriquées** : une variable du corps d'un `parallel for` est hors d'un `parallel for` écrit dans ce corps. Un `reduce` intérieur ne peut pas porter sur une variable déclarée hors du `parallel for` qui l'entoure.
    - `break` et `continue` restent permis dans une boucle ordinaire écrite dans le corps.
    - **Ce que le compilateur ne vérifie pas** : que deux itérations n'écrivent pas le même élément (`y[idx[i]] += x[i]`), ni que les fonctions appelées sont sans effet. C'est l'affirmation du programmeur, comme pour `DO CONCURRENT`.
    - **Métadonnées** : un groupe d'accès par boucle du nid ; les lectures, écritures et appels du corps portent ceux de toutes les boucles `parallel` qui les entourent.
- **`reduce(op: v1, v2) for ...`** (`op` ∈ `+ * min max & | ^ && ||`) : réduction avec réassociation autorisée sur ces seules variables. Se combine avec `parallel`. Plusieurs clauses se suivent quand les opérations diffèrent (D48) : `reduce(+: s) reduce(min: lo) reduce(max: hi) for ...` ; une variable n'est nommée qu'une fois.
  - **Précisions** (mises en œuvre) :
    - Une variable de réduction est une variable `mut` déclarée hors de la boucle. Son type convient à l'opération : numérique pour `min` et `max`, entier pour `&`, `|` et `^`, `bool` pour `&&` et `||` ; pour `+` et `*`, tout type qui a l'opérateur, paramètre de type compris (`reduce(+: s)` avec `s: T` et `where T: Numeric`).
    - Dans le corps, elle n'est que **mise à jour**, sous la forme de son opération : `s += e` ou `s -= e` pour `+`, `s *= e`, `s &= e`, `s |= e`, `s ^= e`, `m = min(m, e)` ou `m = min(e, m)` (de même `max`), `b = b && e`, `b = b || e`. Toute autre utilisation de son nom dans le corps est une erreur : sa valeur n'est pas connue avant la fin de la boucle. Elle ne se capture pas dans une lambda. Une variable qui se réfère à elle à l'entrée de la boucle (une référence, une vue, une closure qui l'a capturée, un `Option<&T>`) n'est pas utilisable dans le corps non plus : l'erreur est donnée où elle est utilisée. Les bornes de la boucle peuvent la lire.
    - Sur un nid multi-indice, la réduction porte sur tout le nid. Une boucle intérieure peut avoir ses propres variables, pas celles d'une boucle qui l'entoure.
    - Seule l'opération de la mise à jour est réassociable (`reassoc nsz`) ; les opérations de `e` restent strictes. Sur un entier ou un `bool`, `reduce` ne change rien au code. Sur un type dont l'opérateur est une fonction du programme qui opère champ par champ sur des flottants (`return S { f: a.f + b.f, ... }`, comme `+` sur `complex<T>`), chaque champ est mis à jour comme un nombre, son opération seule réassociable : réassocier les appels d'un tel opérateur, c'est cela (D111). Pour tout autre opérateur du programme, `reduce` ne change rien au code.
    - `min` et `max` flottants : `llvm.minnum` et `llvm.maxnum` avec `nsz` (un NaN est ignoré, le signe d'un zéro n'est pas dit), ce qui correspond au texte de §3.11. L'autre choix (`nnan`, plus court, mais un NaN devient un comportement indéfini) reste OUVERT (§13, point 7).
- **Threads** : OpenMP uniquement, via `OpenMPIRBuilder` (M7). Pas de runtime à tâches natif.
- Pas de modèle de mémoire concurrent ni d'atomiques en v1 (intrinsics en v2).

- **Précision** : une boucle dont la plage est plus longue que ce qu'un `isize` compte (`hi - lo` déborde) est un panic avec les contrôles debug et n'est pas définie sans eux.

### 3.14 Modules et visibilité

- Un fichier est un module. `module foo;` en tête (optionnel : nom déduit du chemin).
- `import foo;` rend visibles les éléments `pub` de `foo`. `foo::bar` pour un nom qualifié.
- **Privé par défaut** : tout élément non `pub` reçoit le linkage `internal` (D12). C'est un gain direct pour l'optimisation interprocédurale sans LTO.
- Les interfaces de module sérialisées (types, signatures, attributs inférés, HIR des génériques et des fonctions inlinables) arrivent en M5.
- **Précisions** (mises en œuvre, morceau 1 de M5) :
  - **Où est un module** : `import foo;` lit `foo.sverd` dans le dossier du fichier qui l'importe, puis dans ceux donnés par `-I dir`. Le nom déclaré par `module` doit être celui du fichier. Deux modules du programme ne portent pas le même nom. Un import circulaire est une erreur.
  - **Ce qu'un import donne** : les déclarations `pub` du module (fonctions, structs, enums, concepts, constantes), sous leur nom seul ou qualifié (`geom::norm2(p)`, `geom::ORIGIN_X`, `geom::Point`, et pour un type générique `geom::Pair<i32>`). Il ne donne pas ce que ce module importe lui-même. Le prélude est visible partout.
  - **Champs** (D44) : un champ est privé au module qui déclare son struct, `pub x: f64` l'ouvre aux autres. Un autre module ne lit ni n'écrit un champ privé et ne peut pas écrire le littéral d'un struct qui en a un : il passe par les fonctions du module. Dans un programme d'un seul module, rien ne change.
  - **Noms privés** : chaque module a les siens ; deux modules peuvent avoir chacun un `helper` ou un `struct Node`. Un nom déclaré dans un module et importé d'un autre est une redéfinition pour un type, un concept ou une constante, une surcharge pour une fonction. Un nom exporté par deux modules importés ensemble est une erreur à l'import.
  - **`impl`** : une fonction d'un bloc `impl` n'est appelable d'un autre module que si elle est `pub`. Un `impl Concept<X> for X` vaut pour tout le programme.
  - **Génériques** : un générique importé s'instancie chez l'appelant, et son corps garde l'accès aux déclarations privées de son module.
  - **Cohérence** (D37) : la façon dont un type satisfait un concept ne dépend pas du module qui instancie le générique. Un `impl Concept<X> for X` est dans le module du concept ou dans celui du type ; un témoin structurel est une fonction de l'un de ces deux modules, `pub` ou non ; le destructeur d'un struct est dans son module. Ailleurs, c'est une erreur.
  - **Compilation, deux modes**. Sans option, le programme entier, modules importés compris, est analysé et compilé en un seul objet. Avec `--build-dir dir` (D38), chaque module a son objet `dir/foo.o` et son interface `dir/foo.sverdi`, et le compilateur édite les liens. Le symbole d'une fonction porte le nom de son module (`_Sv4geom5norm2...`). Seul le module compilé peut définir `main`.
  - **Interface** : le source du module, jeton par jeton, sans commentaires. Elle garde les types, les concepts, les constantes, les signatures, et le corps des génériques, des `const fn` et des fonctions `[[inline]]`, que les autres modules instancient, évaluent et inlinent. Une fonction `[[pure]]` y porte ce que la compilation a trouvé de ses effets (`[[fx("...")]]`). Les fonctions qu'aucun autre objet ne peut appeler n'y sont pas.
  - **Recompilation** : un module est recompilé quand son source a changé, quand l'interface d'un module qu'il importe, directement ou non, a changé, ou quand le compilateur ou ses options ont changé. Changer le corps d'une fonction ordinaire ne change pas l'interface : les modules qui l'importent ne sont pas recompilés. `-v` dit ce qui est recompilé.
  - **Linkage en compilation séparée** : une instance de générique est définie par chaque objet qui en a besoin (`linkonce_odr`), sous un nom qui porte le module de chaque type ; une fonction privée reste `internal` sauf si un autre objet peut l'appeler (nommée dans un corps de l'interface, témoin possible d'un concept, fonction d'`impl`, destructeur). D12 s'applique donc moins qu'en compilation d'un seul tenant.
  - **Pas encore là** : les chemins de modules imbriqués (`a::b`, et donc une variante par `geom::Shape::Dot` ou un littéral `geom::Pair::<i32> { ... }`), une constante qualifiée dans une taille de tableau, les informations de debug par fichier. En compilation séparée : une erreur ou un panic dans un générique importé cite l'interface et non le source ; deux compilations en même temps dans le même dossier ne sont pas protégées ; pas de compilation des modules en parallèle.

### 3.15 FFI

```
extern "C" {
    fn printf(fmt: *u8, ...) -> i32;
    fn cblas_ddot(n: i32, x: *f64, incx: i32, y: *f64, incy: i32) -> f64;
}
import c "cblas.h";          // importe les déclarations via Clang (M5)

extern "fortran" {            // convention Fortran : arguments par référence
    fn ddot(n: &i32, x: *f64, incx: &i32, y: *f64, incy: &i32) -> f64;
}

pub extern "C" fn sverd_axpy(n: usize, a: f64, x: *f64, y: *mut f64) { ... }  // exporter
```

- **C** : layout de struct C par défaut. Appels variadiques supportés. Passage de structs *par valeur* : dès M5, par des thunks C compilés par Clang (§6.7), sans réimplémenter la classification d'ABI.
- **`import c "header.h"`** : utilise **Clang en bibliothèque** (API C++, même version que LLVM) pour charger un header et exposer fonctions, types, constantes et enums. Mappage : `int→i32`, `long→i64` (selon la cible), `size_t→usize`, `ptrdiff_t→isize`, `double→f64`, `T*→*mut T`, `const T*→*T`, struct→struct, enum→enum sans charge utile, pointeur de fonction→`fn(...)`. Les macros-fonctions sont ignorées, et les macros-constantes simples importées si possible.
  - **Précisions de l'implémentation** (M5, morceau 3 ; PROPOSITION) :
    - `import c "h";` cherche le header à côté du fichier qui l'importe, dans les dossiers `-I`, puis comme le compilateur C. Clang (C17 GNU) le lit, et `sverdc` écrit ce qu'il déclare en source Sverd, qu'il analyse comme un module. Tous les headers importés par le programme forment **un seul module `c`** : un type que deux headers partagent est un seul type. Un module voit les noms de C dès qu'il a un `import c`.
    - Mappage réalisé : entiers selon leur largeur sur la cible (`char` est `u8`, le type des éléments d'un littéral chaîne), `size_t`/`uintptr_t` → `usize`, `ptrdiff_t`/`ssize_t`/`intptr_t` → `isize`, `float`/`double`, `T*` → `*mut T`, `const T*` → `*T`, pointeur vers un type non exprimé → `*mut void`, struct → struct à champs `pub` (nom de l'étiquette, ou du `typedef` d'un struct anonyme), tableau dans un struct → `[N]T`, pointeur de fonction → `fn(...)`, macro d'un littéral numérique (parenthèses et signe compris) → `const`.
    - Un `enum` C nommé (par son étiquette ou par le `typedef` d'un enum anonyme) de 32 bits devient un enum Sverd aux mêmes valeurs (D47). C nommant ses énumérateurs sans le type, chacun est aussi une constante : `CIMP_GREEN` vaut `cimp_color::CIMP_GREEN`. Un second nom pour une même valeur (`CIMP_DEFAULT = 1` après `CIMP_ON = 1`) n'est que cette constante. Un enum sans nom, ou d'une autre largeur, reste son type entier et des constantes entières. Une valeur reçue de C qui n'est aucune variante n'est attrapée par aucun bras d'un `match`.
    - Laissé de côté, avec la raison dite quand le nom est utilisé (« an imported C header declares 'f', but ... ») : unions, champs de bits, `long double`, `long double _Complex`, entiers de 128 bits, structs à attributs, fonctions variadiques à struct par valeur, fonctions qui rendent un struct contenant un pointeur de fonction, fonctions `inline`, noms qui sont des mots de Sverd (`match`, `step`, `type`...), macros-fonctions et macros de chaînes, noms commençant par `__`.
    - Les fonctions importées sont des `extern "C"` : les appeler demande `unsafe`.
    - **Structs par valeur** (morceau 4, §6.7) : pour `struct R f(struct S a, int b)`, `import c` écrit un thunk C `void __sverd_thunk_f(R *out, const S *a0, int a1) { *out = f(*a0, a1); }`, que Clang compile en LLVM IR dans le module (lui seul connaît l'ABI de la plateforme), et une fonction Sverd `f(a0: S, a1: i32) -> R` qui appelle le thunk. L'appeler demande `unsafe`, comme toute fonction C. Le thunk est privé à l'objet et `alwaysinline` : à `-O1` et plus il ne reste que l'appel de `f`. Seuls les thunks appelés sont gardés, pour ne pas nommer des fonctions que le programme ne lie pas.
    - Compilation séparée : ce qu'un header déclare entre dans la clé du module qui l'importe ; le header est relu par Clang à chaque construction.
- **Fortran** :
  - arguments par référence (les scalaires `&T`, les tableaux `*T`) ;
  - mangling : minuscules + `_` (configurable : gfortran/flang) ;
  - longueurs de chaînes cachées ajoutées en fin d'argument ;
  - les vues `ColMajor`, c'est-à-dire le layout par défaut, se passent directement : pointeur, extents, et stride externe comme `lda` ;
  - `complex<T>` compatible ; le retour d'un complexe passe par un thunk.
  - **Complexes** (M6) : `float _Complex` et `double _Complex` sont `complex<f32>` et `complex<f64>` (D89), des deux côtés. Par référence ou par pointeur, rien à faire : même disposition. Par valeur vers C, ou en résultat d'une fonction C ou Fortran, l'appel passe par un thunk C que Clang compile (D25) : `sverdc` l'écrit depuis la déclaration Sverd (`extern "C" { fn csqrt(z: complex<f64>) -> complex<f64>; }`, `extern "fortran" { fn zdotc(...) -> complex<f64>; }`), chaque complexe y passant par pointeur et le résultat par un premier argument. `import c` fait de même pour les fonctions d'un header, et un champ `_Complex` d'un struct C est un champ `complex<T>`. Refusé : une fonction variadique qui prend un complexe, et prendre une telle fonction comme valeur (« is not supported yet »).
  - **Précisions de l'implémentation** (M6, morceau 1 ; D55) :
    - `extern "fortran" { fn ddot(n: &i32, x: *f64, incx: &i32, y: *f64, incy: &i32) -> f64; }` déclare des procédures ; le symbole est le nom en minuscules suivi de `_` (`DGEMV` est `dgemv_`), celui de gfortran et de flang pour une procédure externe. Les appeler demande `unsafe`.
    - Chaque paramètre est une référence (un scalaire) ou un pointeur (un tableau) : un scalaire par valeur est une erreur. Le résultat est rien (une `subroutine`), un entier, un flottant ou un `complex<T>`.
    - Un paramètre `*u8` est un argument `CHARACTER` : sa longueur, un `usize` par valeur, est ajoutée après tous les arguments, dans l'ordre des chaînes. L'argument doit être un littéral chaîne, dont la longueur est connue (`"N"`, `"Trans"`).
    - Le pilote passe à l'éditeur de liens `-l<lib>`, `-L<dir>` et les fichiers `.o` et `.a` de la ligne de commande (`sverdc p.sverd ref.o -lgfortran`, `-lopenblas`).
    - **Vues** (morceau 2, D56) : `x.as_ptr()` rend le `*T` du premier élément d'un tableau ou d'une vue, `x.as_mut_ptr()` le `*mut T` (il faut un `View<mut T>` ou un tableau modifiable), `x.stride(d)` l'écart en éléments entre deux voisins le long de la dimension `d`. Pour une matrice `ColMajor`, `a.stride(1)` est le `lda` de BLAS : un bloc `a[i0..i1, j0..j1]` garde celui de la matrice entière, et `as_ptr` donne son coin. C'est ainsi qu'une vue « se passe directement » : `dgemm("N", "N", &m, &n, &k, &alpha, a.as_ptr(), &lda, ...)`. Prendre le pointeur ne demande pas `unsafe` ; s'en servir, si. Ni les garde-fous de §3.4 ni la règle de localité de `parallel for` ne suivent ce qui est fait par lui.
    - Pas encore là : définir une fonction que Fortran appelle (`pub extern "fortran" fn`), un résultat `bool` (`LOGICAL`) ou chaîne, un argument chaîne qui n'est pas un littéral ou que Fortran écrit, une procédure prise comme valeur, les procédures de module (`__mod_MOD_f`), le choix d'un autre mangling.
    - **`linalg`** (D91, `std/linalg.sverd`) : `import linalg;` donne BLAS et LAPACK derrière des tableaux et des vues. Rien n'y est calculé : chaque fonction contrôle les extents puis appelle la routine de la bibliothèque liée (`-lopenblas`, ou `-lblas -llapack`), une vue passant telle quelle et son stride comme `lda`. Le concept `Blas` dit les types qui ont des routines (`f32`, `f64`, `complex<f32>`, `complex<f64>`, type associé `Real`), un `impl` par type ; ses exigences sont l'API : `dot`, `dotu`, `nrm2`, `asum`, `iamax`, `axpy`, `scal` ; `gemv`, `ger`, `gerc`, `trsv` ; `gemm`, `trsm` ; `lu`, `lu_solve`, `solve`, `solve_vec`, `inverse`, `cholesky`, `cholesky_solve`, `lstsq`, `eigh`, `singular_values`, `svd` ; plus `matmul` et `matvec`, génériques, qui allouent le résultat. `Trans`, `Uplo`, `Diag`, `Side` sont des enums. Des extents qui ne s'accordent pas sont un panic (comme un indice hors bornes), de même que des pivots donnés à `lu_solve` qui ne sont pas des lignes de la matrice ; ce qui dépend des valeurs (matrice singulière, non définie positive, pas de convergence) est un `Result<Unit, LinalgError>` qui porte l'`info` de LAPACK. Les routines sans lettre parmi leurs arguments sont déclarées `extern "fortran"` ; les autres le sont sous leur symbole (`dgemm_`) dans `extern "C"`, les longueurs des lettres à la fin, faute de pouvoir passer autre chose qu'un littéral à un argument `CHARACTER`. Les quatre `impl` sont écrits par `tools/gen_linalg.py`.
    - Limites de `linalg` : vecteurs contigus seulement (une ligne `a[i, ..]`, `Strided`, ne passe pas : pas d'`incx`) ; entiers 32 bits de BLAS (un extent plus grand est un panic) ; un sous-ensemble des routines ; le résultat complexe de `cdotc`/`zdotc` suit la convention de gfortran (celle d'OpenBLAS et de la BLAS de référence), pas celle de `f2c`.
- **C++** : via wrappers `extern "C"`. Générateur de bindings à partir de Clang : hors périmètre v1.

### 3.16 Attributs

| Attribut | Effet |
|----------|-------|
| `[[pure]]` | Fonction sans effet de bord, à la `PURE` de Fortran : lit via ses paramètres, n'écrit que dans ses locaux, n'appelle que des `pure`. `panic` et `assert` restent permis (comme `error stop`). Vérifié par le compilateur. Les attributs LLVM émis dépendent du code réellement généré (§7) |
| `[[inline]]`, `[[noinline]]` | `alwaysinline`, `noinline` |
| `[[cold]]` | Fonction rare (chemins d'erreur) |
| `[[may_alias]]` | Sur un paramètre : retire `noalias` |
| `[[fused]]` | Sur un paramètre `View<T, R>` : l'argument peut être une expression de tableaux, calculée sans temporaire (D100, §3.6) |
| `[[align(N)]]` | Alignement d'un struct, d'un champ ou d'une variable |
| `[[fastmath]]` | Autorise reassoc, nsz, arcp, contract dans la portée |
| `[[kernel]]` | **Réservé** (GPU) |
| `[[export_name("...")]]` | Nom de symbole explicite. Le symbole est externe, `pub` ou non : il est là pour l'éditeur de liens |

**Précisions sur `[[pure]]`** (mises en œuvre) :

- **Ce qui est vérifié**, sur le HIR élaboré (`lib/HIR/Effects.cpp`) :
  - aucun paramètre ne donne de quoi écrire ailleurs : ni `&mut T`, ni `View<mut T, R>`, ni `*mut T`, directement ou dans un struct ;
  - tout appel vise une fonction `[[pure]]` ; une fonction d'un autre langage ou un appel par une valeur de fonction (`q(x)` avec `q: fn(f64) -> f64`) sont refusés ;
  - pas de bloc `unsafe`, pas de destruction d'une valeur dont le type a un `drop` (D34).
- **Ce qui reste permis** : `panic`, les variables locales, un `Array` local (alloué puis rendu), les fonctions de `math`, une lambda, qui est pure avec la fonction où elle est écrite.
- **Génériques** : la vérification porte sur chaque instance. Le témoin d'une exigence de concept (`T::zero()`) doit donc être `[[pure]]` lui aussi ; l'erreur n'est donnée qu'une fois par endroit du source.
- **Prélude** : `is_some`, `is_none`, `is_ok` et `is_err` sont `[[pure]]`. `unwrap` et `unwrap_or` ne le sont pas, parce qu'ils peuvent détruire une valeur.
- **Attributs LLVM** (§7) : calculés par la même passe pour chaque fonction, émis pour les seules fonctions `[[pure]]`.


### 3.17 `unsafe` et réservations pour le GPU

- `unsafe { ... }` permet : déréférencer un pointeur brut, appeler une fonction `extern`, convertir des pointeurs, passer outre le garde-fou d'aliasing des appels (§3.4), et les opérations de bas niveau de la bibliothèque standard (runtime de `Array`).
- **Réservations GPU** (rien à implémenter en v1) :
  - pas d'exceptions, pas d'état global caché ;
  - `Space` dans `View` et paramètre allocateur dans `Array` ;
  - captures de closure explicites ;
  - attribut `[[kernel]]` ;
  - types de références avec espace d'adressage ajoutés plus tard sans casser la syntaxe.

---

## 4. Grammaire (EBNF v0.3)

```ebnf
(* ===== unité ===== *)
program       = [ module_decl ] { import_decl } { item } ;
module_decl   = "module" path ";" ;
import_decl   = "import" ( path | "c" STRING ) ";" ;
path          = IDENT { "::" IDENT } ;
expr_path     = IDENT [ turbofish ] { "::" IDENT [ turbofish ] } ;
turbofish     = "::" "<" targ { "," targ } ">" ;

item          = { attr } [ "pub" ]
                ( function | struct_decl | enum_decl | concept_decl
                | impl_block | const_decl | extern_block ) ;

(* ===== déclarations ===== *)
const_decl    = "const" IDENT ":" type "=" expr ";" ;
extern_block  = "extern" STRING "{" { fn_proto ";" } "}"
              | "extern" STRING function ;

struct_decl   = "struct" IDENT [ generics ] [ where_clause ]
                "{" { field } "}" ;
field         = [ "pub" ] IDENT ":" type ( "," | ";" ) ;

enum_decl     = "enum" IDENT [ generics ] [ where_clause ]
                "{" variant { "," variant } [ "," ] "}" ;
variant       = IDENT [ "(" type { "," type } ")" ] ;

impl_block    = "impl" [ generics ] ( type | concept_ref "for" type )
                [ where_clause ] "{" { function | assoc_type } "}" ;
assoc_type    = "type" IDENT "=" type ";" ;

concept_decl  = "concept" IDENT "<" IDENT { "," IDENT } ">"
                [ "requires" concept_ref { "," concept_ref } ]
                "{" { requirement } "}" ;
requirement   = fn_proto ";" | "type" IDENT ";" ;

function      = [ "const" ] "fn" fn_name [ generics ]
                "(" [ params ] ")" [ "->" type ]
                [ where_clause ] ( block | ";" ) ;
fn_proto      = "fn" fn_name [ generics ] "(" [ params ] [ "," "..." ] ")" [ "->" type ] ;
fn_name       = IDENT | "operator" OPERATOR ;
params        = param { "," param } ;
param         = { attr } IDENT ":" type ;

(* ===== génériques ===== *)
generics      = "<" gparam { "," gparam } ">" ;
gparam        = IDENT                    (* paramètre de type  *)
              | IDENT ":" type ;         (* paramètre de valeur *)
where_clause  = "where" predicate { "," predicate } ;
predicate     = IDENT ":" ( concept_ref | fn_type )  (* concept ou appelable *)
              | cond ;                               (* prédicat booléen constant *)
concept_ref   = path [ "<" targ { "," targ } ">" ] ;
attr          = "[[" IDENT [ "(" [ args ] ")" ] "]]" ;

(* ===== types ===== *)
type          = prim
              | path [ "<" targ { "," targ } ">" ]
              | "[" const_expr "]" type
              | "&" [ "mut" ] type
              | "*" [ "mut" ] type             (* pointeur brut *)
              | fn_type
              | "(" type ")" ;
fn_type       = "fn" "(" [ type { "," type } ] ")" [ "->" type ] ;
targ          = [ "mut" ] type                 (* "mut" : élément d'une View seulement *)
              | const_expr ;
prim          = "i8"|"i16"|"i32"|"i64"|"isize"|"u8"|"u16"|"u32"|"u64"|"usize"
              | "f16"|"bf16"|"f32"|"f64"|"bool"|"void" ;

(* ===== instructions ===== *)
block         = "{" { stmt } "}" ;
stmt          = let_stmt | expr ";" | "return" [ expr ] ";"
              | "break" ";" | "continue" ";"
              | if_stmt | while_stmt | where_stmt | for_stmt | match_stmt
              | "unsafe" block | block ;
let_stmt      = "let" [ "mut" ] IDENT [ ":" type ] [ "=" expr ] ";" ;
cond          = expr ;        (* sans littéral de struct au niveau supérieur *)
if_stmt       = "if" cond block [ "else" ( if_stmt | block ) ] ;
while_stmt    = "while" cond block ;
where_stmt    = "where" cond block [ "else" block ] ;
for_stmt      = [ "parallel" ] { reduction }
                "for" iter { "," iter } block ;
iter          = IDENT "in" cond ( ".." | "..=" ) cond [ "step" cond ] ;
reduction     = "reduce" "(" red_op ":" IDENT { "," IDENT } ")" ;
red_op        = "+" | "*" | "min" | "max" | "&" | "|" | "^" | "&&" | "||" ;
match_stmt    = "match" cond "{" { pattern "=>" block [ "," ] } "}" ;
pattern       = "_" | [ "-" ] INT | "true" | "false"
              | IDENT "::" IDENT [ "(" binding { "," binding } ")" ] ;
binding       = IDENT | "_" ;

(* ===== expressions ===== *)
expr          = assign ;
assign        = ternary [ ( ASSIGN_OP | "=>" ) assign ] ;
ternary       = binary [ "?" expr ":" ternary ] ;
binary        = unary { BINOP unary } ;       (* précédence ci-dessous *)
unary         = ( "-" | "!" | "~" | "*" | "&" [ "mut" ] | "try" ) unary | postfix ;
postfix       = primary { "(" [ args ] ")"
                        | "[" index { "," index } "]"
                        | "." IDENT
                        | "as" type } ;
index         = expr | [ expr ] ".." [ expr ] ;
primary       = literal | expr_path | "(" expr ")" | array_lit | struct_lit | lambda ;
array_lit     = "[" expr { "," expr } "]" | "[" expr ";" const_expr "]" ;
struct_lit    = expr_path "{" [ IDENT ":" expr { "," IDENT ":" expr } ] "}" ;
lambda        = "[" [ capture { "," capture } ] "]"
                "(" [ params ] ")" [ "->" type ] block ;
capture       = IDENT | "&" IDENT | "&" "mut" IDENT ;
args          = expr { "," expr } ;
```

**Précédence** (du plus fort au plus faible) : postfixe ; unaires ; `as` ; `* / %` ; `+ -` ; `<< >>` ; `&` ; `^` ; `|` ; comparaisons `< <= > >=` ; `== !=` ; `&&` ; `||` ; `?:` ; affectations. **Différence volontaire avec C** : les opérateurs bit à bit lient plus fort que les comparaisons (`a & m == 0` fait ce qu'on croit).

**Désambiguïsation** :

- **Littéral de struct** : interdit au niveau supérieur d'une `cond` (condition de `if`, `while`, `match`, bornes et pas de `for`, prédicat `where`), car `if x { ... }` se lirait comme le début de `x { ... }`. On parenthèse : `if p == (S { a: 1 }) { ... }`.
- Une expression constante contenant `<` ou `>` en argument générique se parenthèse : `Foo<(N > 1)>`.
- Un `>>` qui ferme deux listes d'arguments génériques est scindé par le parser.
- Une lambda commence par `[...]` suivie de `(`. Un littéral de tableau n'est jamais suivi de `(`.
- Les arguments de template en contexte expression utilisent `::<...>` (turbofish), jamais `<` nu.
- `&mut` après `&` est lu comme le marqueur de cible (type) ou l'opérateur (expression).
- `?` n'a qu'un sens : le ternaire.

---

## 5. Exemples de référence

### 5.1 axpy générique, parallèle

```
pub fn axpy<T>(a: T, x: View<T, 1>, y: View<mut T, 1>)
    where T: Numeric
{
    assert(x.len() == y.len());
    parallel for i in 0..x.len() {
        y[i] += a * x[i];
    }
}
```

### 5.2 Intégration avec callback et réduction

```
fn integrate<F>(f: F, a: f64, b: f64, n: isize) -> f64
    where F: fn(f64) -> f64
{
    let h: f64 = (b - a) / (n as f64);
    let mut s: f64 = 0.0;
    reduce(+: s) for i in 0..n {
        s += f(a + ((i as f64) + 0.5) * h) * h;
    }
    return s;
}

fn main() -> i32 {
    let k: f64 = 2.0;
    let r: f64 = integrate([k](x: f64) -> f64 { return k * x * x; }, 0.0, 1.0, 1000000);
    return 0;
}
```

### 5.3 Struct avec RAII, tableaux et références

```
struct Grid {
    nx: isize,
    ny: isize,
    data: Array<f64, 2>,
}

impl Grid {
    pub fn new(nx: isize, ny: isize) -> Grid {
        return Grid { nx: nx, ny: ny, data: Array::<f64, 2>::new(nx, ny) };
    }
}
// Pas de drop explicite : le champ `data` se détruit tout seul.

fn bump(g: &mut Grid, i: isize, j: isize) {
    let r: &mut f64 = &mut g.data[i, j];   // référence vers un élément
    *r += 1.0;
}

fn stencil(src: View<f64, 2>, dst: View<mut f64, 2>) {
    // ColMajor : le premier indice (i) est l'indice interne du nid.
    parallel for j in 1..(src.extent(1) - 1), i in 1..(src.extent(0) - 1) {
        dst[i, j] = 0.25 * (src[i-1, j] + src[i+1, j] + src[i, j-1] + src[i, j+1]);
    }
}

fn step(a: &Grid, b: &mut Grid) {
    stencil(a.data, b.data);               // Array vers View : implicite à l'appel
}
```

### 5.4 Types fonction

```
fn apply_all(xs: View<mut f64, 1>, f: fn(f64) -> f64) {
    for i in 0..xs.len() { xs[i] = f(xs[i]); }
}
```

### 5.5 Concept, impl explicite

```
concept Scalar<T> {
    type Real;
    fn abs(x: T) -> T::Real;
}

impl Scalar<complex<f64>> for complex<f64> {
    type Real = f64;
    fn abs(x: complex<f64>) -> f64 { return hypot(x.re, x.im); }
}
```

### 5.6 Tableaux à la Fortran

```
fn shift_and_scale(x: View<mut f64, 1>, a: View<mut f64, 2>, k: isize) {
    let n: isize = x.len();
    x[1..n] = x[0..n-1];                    // chevauchement : résultat défini (D19)
    a[.., k] = 2.0 * a[.., k];              // colonne k : contiguë, sans temporaire
    for i in n-1..=0 step -1 {              // boucle descendante
        x[i] = x[i] + 1.0;
    }
}
```

### 5.7 Enums et propagation (M3b, indicatif)

```
enum Status { Singular, NotConverged }

fn run(a: View<mut f64, 2>, b: View<mut f64, 1>) -> Result<f64, Status> {
    let iters: isize = try solve(a, b);     // retourne l'erreur de solve à l'appelant
    return Result::Ok(iters as f64);
}
```

---

## 6. Architecture du compilateur (C++, style LLVM)

Cette section fixe les choix de structure. Leur mise en œuvre, phase par phase, est décrite dans [ARCHITECTURE.md](ARCHITECTURE.md).

### 6.1 Arborescence

```
sverd/
├── CMakeLists.txt
├── include/sverd/
│   ├── Basic/      SourceLocation, Diagnostics, Token, Target
│   ├── Lex/        Lexer
│   ├── AST/        Decl, Stmt, Expr, Type, ASTContext, Visitor
│   ├── Parse/      Parser
│   ├── Sema/       Sema, Scope, Lookup, TypeCheck, Overload,
│   │               Generics, Concepts, Coherence
│   ├── HIR/        HIR, Builder, Verifier, Printer, Serialization
│   ├── Lower/      ASTToHIR, Monomorphize, Elaborate (drops, checks, fusion)
│   ├── Analysis/   Ownership, Provenance, DefiniteInit, Effects,
│   │               Locality, ConstEval
│   ├── CodeGen/    CodeGenModule, CodeGenFunction, CodeGenTypes,
│   │               ABI, LoopMetadata
│   ├── Driver/     Driver, Options
│   └── Interop/    CImporter (Clang), CThunks, FortranABI
├── lib/            (implémentations)
├── tools/sverdc/    main.cpp
├── tools/sverd-lsp/ serveur de langage (M9)
├── editors/        grammaires et configurations des éditeurs (M9)
├── runtime/        sverd_rt.c (panic, alloc), + intrinsics
├── stdlib/         core/, math/, linalg/
├── test/           lit + FileCheck
└── docs/
```

- Conventions : style LLVM (`StringRef`, `SmallVector`, `Expected<T>`, `BumpPtrAllocator`, `-fno-rtti`/`-fno-exceptions` si cohérent avec la version de LLVM liée).
- Format : `clang-format` (style LLVM). CI : build Linux x86-64 puis AArch64, avec cache LLVM.
- **Licence** : Apache-2.0 avec exception LLVM (tranché le 2026-12-09, fichier `LICENSE`), celle du projet LLVM : une intégration future au monorepo reste possible sans changement de licence.

### 6.2 Pipeline

```
source ─► Lexer ─► Parser ─► AST
       ─► Sema (noms, types, surcharge, contraintes, witnesses, cohérence)
       ─► AST typé ─► lowering ─► HIR générique
       ─► analyses HIR (initialisation, moves, provenance, localité, effets) + const-eval
       ─► monomorphisation ─► HIR concret
       ─► élaboration (drops, checks debug, fusion des expressions de tableaux)
       ─► CodeGen ─► LLVM IR ─► PassBuilder (O0..O3) ─► objet ─► éditeur de liens
```

- Un module IR par unité de compilation. Vérification systématique du HIR (vérificateur maison) et de l'IR (`verifyModule`) en mode debug du compilateur.
- Le driver construit le pipeline avec `llvm::PassBuilder` (`buildPerModuleDefaultPipeline`), avec des *extension points* pour insérer des passes spécifiques plus tard. Pour la liaison : appel à `clang` ou `lld`.
- **Cible** : `-march=` / `-mcpu=` (défaut : base générique de la cible ; `native` disponible), traduits en attributs de fonction `target-cpu`, `target-features`, `tune-cpu`. Sans eux, LLVM ne génère pas d'AVX ni de SVE.
- **Maths vectorielles** : `-fveclib=` (libmvec, SVML, ArmPL, SLEEF, Accelerate) configure `TargetLibraryInfo`. Sans cela, les boucles qui appellent `exp`, `log`, `sin` ne vectorisent pas. En place : `-fveclib=none|libmvec|SVML|AMDLIBM|SLEEF|ArmPL|MASSV|Accelerate|Darwin_libsystem_m`, `none` par défaut. Avec `libmvec`, l'édition de liens ajoute `-lmvec` ; les autres bibliothèques ne font pas partie du système et sont à lier par l'utilisateur.
- Autres options : `-ffp-contract=`, `-f[no-]check-alias`, `-fno-noalias`, `-fcore-dump`, `-Wtemporary`, `--emit-hir`, `--emit-llvm`.

### 6.3 HIR, l'IR intermédiaire (D23)

**Pourquoi** : les analyses de propriété, d'initialisation, de provenance et d'effets veulent toutes un graphe de contrôle ; l'évaluation à la compilation veut une forme désucrée ; et la valeur propre du langage (boucles et tableaux structurés) est perdue si l'AST est traduit directement en LLVM IR, où tout est déjà linéarisé. Flang a dû ajouter HLFIR après coup pour cette raison.

**Forme** : un IR typé, désucré et **structuré** (pas de SSA) :

- fonctions, blocs, `if`, `loop`, `match`, et `for` canonique portant ses bornes, son pas, son nombre d'itérations et ses marques `parallel` et `reduce` ;
- places explicites ; opérations `move`, `copy`, `drop` explicites ; temporaires nommés ;
- appels résolus : fonction concrète, ou slot de witness dans un corps générique ;
- accès multi-dimensionnels non linéarisés (`index(view, i, j)`) ; expressions de tableaux en nœuds `elementwise` ;
- contrôles (bornes, overflow, aliasing) en nœuds explicites.

Un CFG est dérivé à la demande pour les analyses par flot de données.

**Deux états** : *générique* (paramètres de type, slots de witness) et *concret* (après monomorphisation). Les analyses indépendantes des types concrets tournent une seule fois, sur le générique.

**Ce qui se fait sur le HIR** :

1. les analyses de §6.5 (moves, initialisation, provenance, localité, effets) ;
2. l'évaluation à la compilation (§3.10) ;
3. la monomorphisation, par substitution des types et des witnesses ;
4. l'élaboration : insertion des `drop` sur tous les chemins de sortie, drop flags, contrôles du mode debug, traduction des `elementwise` en nids `for` fusionnés, choix du temporaire pour les affectations avec chevauchement ;
5. le calcul des attributs d'effets sur le code final (§7) ;
6. la sérialisation dans les interfaces de module (M5) ;
7. plus tard, le passage vers MLIR sans revenir à l'AST (M7).

**Périmètre** : un seul niveau d'IR, minimal en M0. Pas de passes d'optimisation propres avant M4. Surcoût estimé : une à deux semaines en M0, contre une réécriture de CodeGen évitée en M1 et M3.

### 6.4 Système de types et AST (à prévoir dès M0)

- Hiérarchie `Type` : `BuiltinType`, `PointerType`, `ReferenceType(mut)`, `ArrayType(N)`, `StructType`, `EnumType`, `FunctionType`, `ClosureType`, `ViewType(mut, rank, layout, space)`, **`TypeParam`**, **`DependentType`**, `ConstValueParam`, `GenericInstance`.
- **`TypeParam` et la notion de contrainte (`ConstraintEnv`) existent dès M0**, même si les génériques arrivent en M3. Le type-checker est écrit autour d'environnements de contraintes, pour éviter une réécriture.
- Types uniqués dans l'`ASTContext` (comparaison par pointeur).
- Chaque `Decl` référencée porte son `Linkage` et ses attributs.

### 6.5 Sema et analyses

**Sur l'AST (Sema)** :

1. **Résolution de noms** : scopes imbriqués, modules, imports, `impl`.
2. **Typage** : inférence locale (littéraux et `let` sans annotation), cast explicite, vérification de mutabilité, coercions de §3.2.
3. **Surcharge** (§3.7) avec ordre partiel sur les contraintes de concept.
4. **Génériques** : typage contre `ConstraintEnv` ; résolution figée à la définition ; calcul des witnesses et contrôle de cohérence (unicité, règle de l'orphelin).

**Sur le HIR (Analysis)** :

5. **Const-eval** : interpréteur avec contrôle de limites (pas, profondeur) contre les boucles infinies.
6. **Propriété** : classification Copy / move-only ; analyse « use-after-move » par flot de données ; interdiction des moves partiels.
7. **Provenance** : racines des références et des vues, garde-fous de §3.4.
8. **Initialisation définie** : une variable n'est lue qu'après affectation sur tous les chemins.
9. **Localité** des `parallel for` (§3.13).
10. **Effets** : inférence de `pure`, `nounwind`, `willreturn`, `memory(...)` par analyse du graphe d'appels (SCC), sur le HIR élaboré.

### 6.6 Choix de CodeGen

- **HIR concret → LLVM IR**. Les destructions sont déjà explicites dans le HIR élaboré : CodeGen n'a pas de pile de cleanups à gérer.
- **Drop flags** : toute variable move-only potentiellement déplacée reçoit un booléen local dans le HIR, donc un `i1` en `alloca`. `mem2reg`, `SROA` et `SimplifyCFG` les éliminent quand ils sont statiquement décidables. Le diagnostic « use-after-move » reste statique (§6.5).
- **Instanciation lazy** des génériques à la demande, avec nom mangé stable : `_Sv` + chemin + arguments.
- **Allocas** : toujours dans le bloc d'entrée (permet `mem2reg`). `llvm.lifetime.start/end` autour des scopes.
- **Debug info** : `DIBuilder` dès M1 (lignes), types complets en M2.

### 6.7 ABI

- **ABI interne** (fonctions Sverd → Sverd) : libre, optimisée pour LLVM.
  - Une `View<T,R>` est **éclatée en arguments scalaires** : `ptr noalias`, `R` extents, puis les strides dynamiques de son layout (`R - 1` pour `ColMajor` et `RowMajor`, `R` pour `Strided`). Raison : `noalias` ne s'applique qu'aux pointeurs passés directement en argument, pas à ceux contenus dans un agrégat.
  - Les petits agrégats Copy sont passés éclatés par champ.
  - `&T`, `&mut T` : `ptr` avec attributs.
- **ABI externe** (`extern "C"`, `pub extern "C"`, `extern "fortran"`) : celle de la plateforme.
  - Scalaires et pointeurs : appel direct, avec `signext` / `zeroext` selon la cible pour les entiers de moins de 32 bits.
  - **Structs et complexes par valeur : thunks compilés par Clang** (D25). Pour chaque fonction externe concernée, `sverdc` génère un thunk C qui prend et rend les agrégats par pointeur :

    ```c
    static inline void __sverd_thunk_f(const struct S *a, struct R *out) { *out = f(*a); }
    ```

    Clang, lié en bibliothèque, compile ce thunk en LLVM IR dans le module courant et porte toute la classification d'ABI (System V x86-64, AAPCS64, etc.). Marqué `alwaysinline`, le thunk disparaît après optimisation. Pour l'export (`pub extern "C" fn` avec agrégats par valeur), thunk inverse.
  - Les définitions C des structs viennent du header importé, ou sont générées depuis la définition Sverd (layout C).
  - Contrepartie : `sverdc` dépend des bibliothèques Clang, déjà requises par `import c`.
- **Pointeurs dans les structs** : pour retrouver le `noalias`, émettre `llvm.experimental.noalias.scope.decl` et métadonnées `!alias.scope` / `!noalias` à l'entrée des fonctions qui chargent des pointeurs depuis un paramètre `&mut`.
  - Fait pour les paramètres en lecture seule (D108) : chacun a sa portée ; les lectures à travers lui, ou à travers une variable dont toutes les racines sont de tels paramètres, et les appels qui ne font que lire à travers eux (une fonction Sverd sans écriture ni code d'un autre langage), sont dans sa portée (`!alias.scope`, que l'inliner reporte sur ce qu'il copie) ; les écritures de la fonction, et ses appels de fonctions Sverd qui n'appellent pas de code d'un autre langage, sont hors de toutes (`!noalias`). Un appel de C n'en porte aucune. À `-O3`, la promotion des arguments de LLVM perdrait ces métadonnées des appels : elle n'est pas faite pour une fonction dont un appel en porte.

---

## 7. Lowering vers LLVM IR

| Sverd | LLVM IR |
|------|---------|
| `i8..i64`, `isize`, `usize` | `iN` (`isize/usize` = largeur du pointeur) |
| `f16/bf16/f32/f64` | `half/bfloat/float/double` |
| `bool` | `i1` en registre, `i8` en mémoire ; `zeroext` en paramètre |
| struct | type nommé `%struct.Name`, champs dans l'ordre déclaré, `align` explicite |
| enum sans charge utile | entier de la plus petite largeur suffisante (`i32` pour les enums importés de C) |
| `Option<&T>`, `Option<&mut T>` | `ptr`, nul pour `None` |
| enum à charge utile | `{ i8, [K x iN] }` : étiquette, puis zone de charge utile dimensionnée sur la plus grande variante, à l'alignement le plus strict ; toujours en mémoire, passé par pointeur |
| `[N]T` | `[N x T]`, `alloca` dans le bloc d'entrée |
| `&T` (param) | `ptr noalias readonly nonnull noundef align(A) dereferenceable(S)` |
| `&mut T` (param) | `ptr noalias nonnull noundef align(A) dereferenceable(S)` |
| `*T`, `*mut T` | `ptr` |
| `View<T,R>` | scalarisé : `ptr noalias`, `i64 × R` extents, strides dynamiques du layout (§6.7) |
| `Array<T,R>` | `{ ptr, [R x i64] extents, ... }`, `drop` appelle `sverd_free` |
| `fn(A)->B` | `ptr` (appel indirect) |
| lambda | struct de captures + fonction interne prenant l'environnement ; appel direct inlinable |
| `for i in a..b step s` | nombre d'itérations calculé dans le préheader ; compteur canonique `k` : header `icmp ult`, incrément `add nuw nsw` ; `i = a + k*s` ; `llvm.loop` metadata dont `llvm.loop.mustprogress` |
| `parallel for` | idem + `llvm.access.group` sur loads/stores + `llvm.loop.parallel_accesses`, sur chaque boucle du nid |
| `reduce(+: s)` | la mise à jour de `s` porte `reassoc nsz contract`, ses opérandes `contract` seul ; entiers : normales |
| `reduce(min: m)` flottant | `call nsz @llvm.minnum` (de même `maxnum`) |
| `a[i, j]` (`ColMajor`) | `gep` sur `i + j*lda`, stride interne constant (1), pas de multiplication sur l'indice interne |
| `a[i]` en debug | test de bornes en une comparaison non signée → `call sverd_panic_bounds` (`noreturn cold`) ; supprimé en release |
| arithmétique `isize` | `add/sub/mul nsw` ; en debug, `llvm.*.with.overflow` + trap |
| affectation de tableaux | nid fusionné ; sens de parcours ou temporaire si le chevauchement n'est pas exclu |
| `drop` | appels explicites issus de l'élaboration du HIR, en ordre inverse de déclaration |
| `panic` | `call void @sverd_panic(...) noreturn cold` + `unreachable` |
| `try e` | avant l'instruction : valeur dans un temporaire, test de l'étiquette, branche vers les destructions puis `ret` |
| `pub` | `external` ; non-`pub` → `internal` + `unnamed_addr` |
| `[[pure]]` | `memory(none)` / `memory(argmem: read)` / `memory(read)` et `nosync nofree`, **si** la fonction générée ne contient aucun chemin de panic, n'alloue rien et n'appelle que des fonctions dans ce cas ; un résultat rendu par `sret` ajoute `argmem: write` ; `willreturn` si, de plus, elle n'a ni `while`, ni `for` de pas inconnu, ni récursion (directe ou par un cycle d'appels), et n'appelle que des `willreturn` |
| toute fonction | `nounwind` (pas d'exceptions). Pas de `mustprogress` au niveau fonction |
| allocateurs | `allockind("alloc,...")`, `allocsize(...)`, retour `noalias` |
| math (`sqrt`, `fma`) | `llvm.sqrt.*`, `llvm.fma.*`, `llvm.exp.*`... ; variantes vectorielles en boucle via `TargetLibraryInfo` (`-fveclib`) |
| FFI avec agrégat par valeur | appel du thunk Clang `alwaysinline` (§6.7) |
| const-eval | pas de code généré, valeurs substituées |

Notes :

- **Pointeurs opaques uniquement** (`ptr`). Les `align` et `dereferenceable` sont fournis explicitement à partir des types.
- **Justesse des attributs** : aucun attribut d'effet n'est émis sur la seule foi d'une déclaration. Ils sont calculés sur le HIR élaboré, après insertion des contrôles. Une même fonction `[[pure]]` peut donc porter `memory(none) willreturn` en release et aucun des deux en debug, où un contrôle de bornes peut appeler `sverd_panic`.
- **Boucles infinies** : une boucle `while` sans effet de bord qui ne termine pas a un comportement défini (elle boucle). Seules les boucles `for`, finies par construction, portent `mustprogress`.
- **TBAA** : le typage fort sans type punning implicite permet d'émettre du TBAA (struct-path) identique à celui du C++. Gain équivalent, pas supérieur. Les accès via `*u8` et `*mut u8` peuvent aliaser tout type (règle du `char`). Tout autre type punning passe par une conversion de valeur de la bibliothèque (`mem::bitcast`), pas par un cast de pointeur.
- Une `View` read-only reçoit `readonly` sur son pointeur.

---

## 8. Gains attendus et mécanismes (résumé)

| # | Mécanisme | Passes LLVM concernées | Remarque |
|---|-----------|------------------------|----------|
| 1 | `reduce` : flags FP locaux ; `parallel for` : métadonnées | LoopVectorize, SLP | Meilleur gain : vectorise les réductions FP sans fast-math global |
| 2 | `noalias` par défaut sur `&mut`, `&T`, vues | LoopVectorize (supprime les runtime checks et le versioning), LICM, GVN, DSE, MemCpyOpt | Parité avec Fortran. Gain nul sur les kernels memory-bound |
| 3 | Tableaux N-dim structurés, layout statique, conservés dans le HIR | SCEV, vectorizer, ou MLIR `affine` pour tiling/interchange/fusion | Gain le plus élevé mais exige MLIR (M7). Chiffré par le critère C de M-1 |
| 4 | Expressions de tableaux fusionnées | Génération directe depuis le HIR | Équivalent d'Eigen/Fortran, en natif |
| 5 | Closures à type unique | Inliner, IPSCCP, FunctionSpecialization | Pas d'équivalent de `std::function` |
| 6 | Pas d'exceptions : `nounwind` partout | Inliner, SimplifyCFG | CFG plus petit |
| 7 | Linkage interne par défaut ; effets en attributs ; contrat d'aliasing dans la signature | GlobalOpt, DeadArgElim, ArgPromotion, IPSCCP, FunctionAttrs, LICM d'appels | Interprocédural sans LTO |
| 8 | Boucles `for` canoniques (nombre d'itérations connu à l'entrée, nuw/nsw), indices signés | SCEV, IndVars, LoopUnroll | Moins de cas de boucles non analysables |
| 9 | Allocateurs annotés, move par défaut | InstCombine (alloc/free), SROA, stack coloring | Moins de `memcpy`, moins de heap |
| 10 | Cible et maths vectorielles réglées par le driver | LoopVectorize, SLP | Condition préalable aux gains 1 et 2 sur les boucles à `exp`, `log`, `sin` |

**Honnêteté** : un expert C++ (`__restrict`, pragmas, fast-math local, attributs) peut atteindre une performance équivalente. La valeur du langage est la **systématicité** (c'est le défaut), l'**ergonomie**, la **sûreté** relative, et des transformations (3) qu'on ne peut pas exprimer en C++.

---

## 9. Roadmap

Estimations indicatives en **semaines-développeur à temps plein**, avec une forte incertitude (±50 %).

### M-1 — Expérience « oracle » (3–4 semaines), avant d'écrire le compilateur

**But** : chiffrer le plafond du gain avant d'investir.

- Choisir ~11 kernels : `daxpy`, `dot` (réduction), stencil 5 points 2D, `dgemm` naïf, SpMV CSR, n-body, intégrateur avec callback, norme avec réduction, transposition, prefix-sum, somme de `exp(x[i])` (maths vectorielles).
- Les écrire en 7 variantes :
  1. C++ idiomatique sans annotations, `-O3` ;
  2. C++ expert (`__restrict`, `omp simd`, fast-math local, attributs) ;
  3. Fortran idiomatique (flang et gfortran) ;
  4. **LLVM IR annoté à la main** comme `sverdc` l'émettrait (noalias, metadata de boucle, flags reassoc, linkage interne, attributs d'effets) ;
  5. plafond des nids de boucles : `dgemm` et stencil tuilés, à la main ou par Polly ;
  6. Mojo, version stable courante ;
  7. Chapel, version stable courante.
- Mesurer chaque kernel à deux tailles (en cache, hors cache) : temps, taille de code, vecteurs émis (`opt -pass-remarks=loop-vectorize`).
- **Critères de décision** (seuils indicatifs) :
  - **A, parité** : (4) atteint au moins 95 % du meilleur de (2) et (3), en moyenne géométrique. Sinon, l'IR visé ne suffit pas : corriger la conception du lowering avant M0.
  - **B, valeur par défaut** : (4) dépasse (1) d'au moins 30 % sur trois kernels en cache. C'est le gain de l'utilisateur non expert, la vraie promesse du langage. Le critère (4) contre (2) de la v0.1 est abandonné : les deux variantes donnent la même information au même optimiseur.
  - **C, plafond** : rapport (5)/(4) sur `dgemm` et stencil. Au-delà de 2, l'étude MLIR (M7) est avancée.
  - **D, positionnement** : (4) comparé à (6) et (7), sans seuil. Il situe Sverd face aux deux langages les plus proches par l'objectif (§1.4) et alimente l'argumentaire.
  - **Décision** : go si A et B. Si B échoue, le projet ne se justifie que par l'ergonomie et la sûreté : décision explicite de l'auteur, écrite, avant M0.
- Trancher en passant le lowering des réductions `min` / `max` flottantes (§3.11).
- **Livrables** : dépôt `bench/` (sources, scripts, tableau de résultats) qui deviendra la suite de non-régression des performances.

### M0 — Noyau du compilateur (5–8 semaines)

**Contenu** : lexer, parser, AST, sema de base (types scalaires, structs, `[N]T`, références `&`/`&mut`, fonctions, surcharge sur types concrets, `if/while/for`, `let/let mut`, indices `isize`, `extern "C"` pour `printf`), **HIR minimal** (lowering, vérificateur, `--emit-hir`), CodeGen depuis le HIR, driver (`-march`), tests lit.

Prévoir dès maintenant dans la structure : `TypeParam`, `ConstraintEnv`, `Linkage`, attributs.

**Acceptation** :

1. `axpy` sur `&[1024]f64` compile ; l'IR contient `noalias` sur les deux paramètres ; en `-O2`, la boucle est vectorisée (IR : `<N x double>`, contrôlé par FileCheck) **sans** bloc de vérification d'overlap.
2. Programme `fib` récursif, `hello` via `printf`, struct par valeur dans l'IR interne.
3. Erreurs de type, de mutabilité (`x = 1` sur `let x`) et de scope signalées avec ligne:colonne.
4. `sverdc --emit-llvm` produit un IR valide (`opt -verify`).
5. `sverdc --emit-hir` produit une sortie stable, contrôlée par FileCheck ; boucles `for` à pas négatif et à pas > 1 correctes aux bornes.

### M1 — Mémoire, RAII, vues (8–10 semaines)

- `View<T,R,Layout>` (scalarisation ABI, `ColMajor` par défaut, typage du layout des sous-vues), `Array<T,R>` heap (alloc/free), indexation N-dim, passage implicite `Array` vers `View`, bornes en debug, `panic`.
- Move-only, `drop`, élaboration des destructions sur le HIR, drop flags, détection use-after-move, `clone`.
- Opérateurs surchargés, UFCS, `impl` comme namespace.
- Garde-fous de §3.4 : règles ad hoc, tranché (D26).
- Provenance et garde-fous des références et des vues (§3.4), `split_at`, `-fcheck-alias` (debug).
- `unsafe` et pointeurs bruts. Modules minimaux (un fichier).
- Enums sans charge utile.

**Acceptation** : un programme alloue des `Array`, les passe en `View`, ne fuit pas (ASan/Valgrind). Sont rejetés à la compilation : un use-after-move, une vue retournée sur un `Array` local, deux vues de même racine dont une mutable dans un même appel. Sont détectés en debug : une violation d'alias, un accès hors bornes. `-fcheck-alias` accepte deux vues entrelacées disjointes.

### M2 — Types fonction et closures (3–4 semaines)

- `fn(...) -> ...`, lambdas à capture explicite, conversion lambda → pointeur, appel direct des closures.

**Acceptation** : l'`integrate` du §5.2 (passé par pointeur de fonction et par lambda) génère un appel **direct inlinable** dans l'IR pour la lambda après `-O2`.

### M3 — Génériques, concepts, const-eval (16–24 semaines)

- Paramètres de type et de valeur ; `where` ; concepts (structurel + `impl`) ; fonctions et types associés ; vérification et résolution à la définition ; witnesses et cohérence ; monomorphisation sur le HIR ; surcharge par contraintes ; `const fn` et interpréteur sur HIR.

**Acceptation** :

1. `dot<T>` et `Matrix<T,M,N>` fonctionnent.
2. Une opération absente du concept dans un corps générique produit une erreur **à la définition**.
3. Une contrainte non satisfaite à l'appel produit un message lisible avec la contrainte en cause.
4. `const fn` utilisé dans `where` et dans un paramètre de valeur.
5. Une surcharge plus spécifique, visible seulement au site d'appel, n'est jamais choisie dans le corps d'un générique.
6. Un `impl` orphelin est refusé ; deux candidats qui ne diffèrent que par un prédicat booléen sont déclarés ambigus.

### M3b — Types somme (3–4 semaines)

- Enums à charge utile, `match` (exhaustivité vérifiée), `Option<T>`, `Result<T,E>`, `try`. Migration de `core` des codes de retour vers `Result`.

**Acceptation** : l'exemple §5.7 compile ; un `match` non exhaustif est refusé ; `try` exécute les destructions en attente avant de retourner.

### M4 — Optimisation et sémantique HPC (5–7 semaines)

- `parallel for` (forme multi-indice, localité), `reduce`, métadonnées de boucle, flags FP locaux ; expressions de tableaux fusionnées et affectation à la Fortran (détection de chevauchement, `-Wtemporary`) ; `[[pure]]` avec inférence d'effets et attributs calculés sur le HIR élaboré ; linkage interne, attributs `memory`, `willreturn`, `allockind` ; `-fveclib`.

**Acceptation** :

1. La suite `bench/` de M-1 est rejouée avec le **code généré par `sverdc`**, qui doit approcher les IR oracle (cible : ≥ 90 % des performances de la variante (4) en moyenne géométrique).
2. `x[1..n] = x[0..n-1]` donne le résultat de Fortran ; `a = a + b` ne crée aucun temporaire.
3. Une fonction `[[pure]]` avec contrôle de bornes ne porte ni `willreturn` ni `memory(none)` en debug, et les porte en release.
4. La somme de `exp(x[i])` vectorise avec `-fveclib`.

### M5 — Modules et import C (12–18 semaines)

- Système de modules à plusieurs fichiers ; interfaces sérialisées (types, signatures, attributs, HIR des génériques et des inlinables) ; `import c "header.h"` via Clang en bibliothèque ; thunks pour les agrégats par valeur.
- **Découpage** :
  1. Modules à plusieurs fichiers, compilés ensemble : `import`, visibilité `pub`, noms qualifiés (**fait**).
  2. Compilation séparée : un objet et une interface par module, recompilation incrémentale, cohérence des concepts entre modules (**fait**, `--build-dir`).
  3. `import c "header.h"` par les bibliothèques Clang (**fait**).
  4. Thunks pour les agrégats par valeur (D25) (**fait** ; x86-64 dans la suite, AArch64 par un job de l'intégration continue sur une machine ARM, `aarch64` dans `.github/workflows/ci.yml`, qui compile `sverdc` et passe les tests d'`import c`).

**Acceptation** : un programme appelle `cblas_ddot` en important `cblas.h` sans déclaration manuelle ; une fonction C qui prend et rend un struct par valeur est appelée correctement sur x86-64 et AArch64 ; recompilation incrémentale d'un module sans retraiter les dépendances inchangées ; un générique se comporte de la même façon quel que soit le module qui l'instancie.

**État (2026-12-15)** : `cblas_ddot` passe (`test/exec/import-c-cblas.sverd`, `REQUIRES: cblas` : `cblas.h` et OpenBLAS du système, ou sous le préfixe que nomme `SVERD_CBLAS`). Une fonction C que le programme déclare et qu'un header importé déclare aussi (`printf`, que `cblas.h` d'OpenBLAS amène) est une seule fonction. AArch64 : le job `aarch64` de l'intégration continue compile `sverdc` sur une machine ARM et passe les tests d'`import c`, thunks compris ; `sverdc` ne compile que pour la machine où il tourne (pas d'option de cible). Ce job est vert depuis `0dccb1f` (les thunks prennent les attributs de cible du module, sans quoi l'inliner d'AArch64 les laissait en appels) : les critères de M5 passent tous, le jalon est fait.

### M5b — Bibliothèque IO (D85)

Une bibliothèque d'entrées-sorties aussi commode que celle de .NET, qui garde un étage bas du niveau de C. Tout l'`unsafe` est dans la bibliothèque et le runtime ; un programme qui ne s'en sert que par son API n'a aucun comportement indéfini.

- **Trois étages** :
  1. `io::raw`, les opérations de C sans leurs pièges : `raw::open(path, flags) -> Result<Fd, IoError>`, `raw::read(&fd, buf: View<mut u8, 1>) -> Result<isize, IoError>` (0 en fin de fichier), `raw::write`, `raw::seek`, `raw::sync`, `raw::close(fd)` (qui consomme le descripteur), `raw::stdin()`, `raw::stdout()`, `raw::stderr()`. `Fd` est move-only et se ferme à sa destruction.
  2. Flux : `Reader` et `Writer` à tampon sur un `Fd` (`read_line`, `read_exact`, `write_all`, `flush`), `read_lines` qui rend un itérateur de `String`.
  3. Étage commode : `File::read_all_text`, `read_all_bytes`, `read_all_lines`, `write_all_text`, `write_all_bytes`, `append_all_text`, `exists`, `remove`, `size` ; `Path::join`, `extension`, `file_name`, `parent`, `change_extension` ; `Directory::create`, `remove`, `list`, `exists` ; `print`, `println`, `eprint`, `eprintln` du prélude ; `parse::<T>(s)`.
  4. Volet calcul : `read_array` et `write_array` d'un tableau d'un type `Plain` (octets bruts), `read_npy` et `write_npy` (format de NumPy), `read_matrix` et `write_matrix` en texte.
- **Ce qui tient l'absence d'UB** :
  - appels système derrière des fonctions du runtime C (`sverd_io_*` : `errno` rendu par valeur, `EINTR` relancé, chemin recopié avec son octet nul), seules à dépendre du système (POSIX ou Windows) ;
  - `Fd`, `String`, `List`, `str` à champs privés (un champ sans `pub` du prélude ou d'un module de la bibliothèque est invisible du programme) ; ni entier de descripteur ni pointeur dans l'API ;
  - tampons en vues bornées ; une fonction qui peut réallouer marque son paramètre `[[replaces]]` (D41) : les vues et les `str` pris avant l'appel sont morts après ;
  - un chemin qui contient un octet nul est une erreur (`InvalidPath`), pas une troncature ; `String::from_utf8` et `str::from_utf8` vérifient ;
  - lire des octets vers un `View<T>` demande `T: Plain` (entiers et flottants : tout motif de bits est une valeur) ; `bool`, enums et structs en sont exclus ;
  - la capacité libre d'une `String` ou d'une `List` n'est jamais lisible ;
  - `mmap` hors de l'API sûre.
- **Découpage** : (1) `p.read()`, `p.write(v)` (D80) ; (2) `str` et le littéral (D81, D82) ; (3) `List<T>`, `String` ; (4) `Format`, chaînes interpolées, `print` (D83) ; (5) `for` sur un itérateur (D84) ; (6) répertoire de la bibliothèque, `import io::raw`, fonctions du runtime, `io::raw` ; (7) flux, `File`, `Path`, `Directory`, `parse` ; (8) tableaux binaires, `.npy`, matrices ; (9) la suite de la bibliothèque sous ASan et UBSan.

**Acceptation** : copier un fichier par `io::raw` sans `unsafe` dans le programme ; lire un fichier texte ligne à ligne, en extraire des `f64`, écrire un résultat formaté ; un tableau écrit en `.npy` est relu par NumPy, et l'inverse ; chaque erreur (fichier absent, droit refusé, UTF-8 invalide, fin prématurée) rend un `Err` lisible, ni panic ni crash ; la suite de la bibliothèque passe sous ASan et UBSan.

**État (2026-12-15)** : les neuf morceaux sont faits et les quatre critères d'acceptation passent : copie par `io::raw` sans `unsafe` (`test/exec/io-raw-copy.sverd`) ; lignes, `f64` et sortie formatée (`test/exec/io-file.sverd`) ; `.npy` échangé avec NumPy dans les deux sens, ordre C et ordre Fortran (`test/exec/io-npy.sverd`, `REQUIRES: numpy`) ; fichier absent, droit refusé, UTF-8 invalide, fin prématurée rendus en `Err` (`io-file.sverd`, `io-permission.sverd`). `test/sanitize.py` fait tourner les programmes de `test/torture/execute` avec le runtime sous ASan et UBSan (étape de la CI) : 943 programmes, aucun rapport. `Plain` est scellé : seul le prélude dit quels types se lisent depuis des octets. La CI passe avec NumPy et les sanitizers (`0dccb1f`) : le jalon est fait. Restent hors jalon : la branche Windows du runtime, jamais compilée, et la question de §13 point 64. Détail des morceaux 1 à 7 (module `io` : `Reader`, `Writer`, `File`, `Path`, `Directory`, `args` ; `Parse` et `ok_or` dans le prélude : le deuxième et le quatrième critère d'acceptation passent, `test/exec/io-file.sverd`, `io-permission.sverd` ; répertoire `std` copié à côté de `sverdc`, `import io::raw` (D87), `runtime/sverd_io.c`, module `io::raw` : le premier critère d'acceptation passe, `test/exec/io-raw-copy.sverd` ; `for` sur un itérateur, avec `iter` et `into_iter` d'une `List`, `chars`, `split`, `lines`, `split_whitespace` d'un `str` ; et `p.read()` et `p.write(v)`, `str` et le littéral, `List<T>` et `String` avec leur mémoire dans le runtime : `sverd_mem_realloc`, `sverd_mem_free`, `sverd_mem_move` ; `Format`, chaînes interpolées, `print`, `println`, `eprint`, `eprintln`).

**Formats (D83)** : un entier prend `D` (défaut), `X`, `x`, `B`, avec un nombre minimal de chiffres (`{n:X8}`) ; en base 16 et 2 un négatif est écrit par ses bits. Un flottant prend `F`, `E`, `e`, `G`, `g` avec un nombre de chiffres (`{x:F3}`) ; sans format, c'est le texte le plus court qui se relit en la même valeur, sans exposant entre 1e-5 et 1e15 ; `NaN`, `inf`, `-inf`. `bool`, `str` et `String` n'en prennent pas. Le format d'un type du langage est vérifié à la compilation ; celui d'un autre type est lu par son `fmt`. La largeur (`{x,8}`, `{x,-8}` à gauche) compte des caractères. Un trou est une expression quelconque ; celle qui a une virgule hors crochets se met entre parenthèses. Une place est écrite par référence (une `String` nommée dans un trou n'est pas déplacée).

### M5c — Flux (D103)

Lire ce qui arrive : réseau, sortie d'une commande, base de données, fichier trop grand pour la mémoire. Demandé par l'auteur le 2026-12-17, à une condition : le langage ne connaît jamais l'async. Toute lecture est donc un appel ordinaire, qui attend ; quand il faut calculer pendant qu'on lit, ou attendre plusieurs sources, la bibliothèque a des threads, que le programme ne voit pas.

1. **`Source` et `Sink`** : `concept Source<S> { fn read([[replaces]] s: &mut S, buf: View<mut u8, 1>) -> Result<isize, IoError>; }`, `concept Sink<K>` avec `write_all` et `finish`. `Reader<S>` et `Writer<K>` (lignes, tableaux, tampon) marchent sur toute source et tout puits, ceux du programme compris ; `File::open` rend un `Reader<Fd>`. `io::memory(bytes)` est une source en mémoire. Un type qui emprunte ne satisfait aucun concept (D29) : une source ne survit donc jamais à ce qu'elle lit, et peut partir sur un thread. Les paramètres `Reader` et `Writer` sont `[[replaces]]`.
2. **`Channel<T>`** (`import io::channel;`) : une file bornée entre deux threads. `send` attend quand elle est pleine, `receive` quand elle est vide ; `close` finit la file, `for x in &mut c` la lit jusqu'au bout ; `try_send` et `try_receive` n'attendent jamais ; `clone(&c)` est la même file, pour l'autre thread. Elle reçoit aussi ce qu'une bibliothèque C donne en rappelant le programme depuis son propre thread (`test/exec/io-channel-callback.sverd`). `T` est `Sendable` : tout type qui n'emprunte rien.
3. **`io::ahead(source, blocks)`** lit sur un thread, `blocks` blocs de 64 Kio d'avance au plus, et rend une source (`Ahead`, un seul type quelle que soit la source lue). **`io::merge(sources)`** en lit plusieurs à la fois : `for a in &mut m` donne un `Arrival` (`Bytes(i, octets)`, `End(i)`, `Failed(i, erreur)`) dès qu'il arrive. Détruire l'un ou l'autre en route arrête la lecture : le thread attend toujours avec `poll` sur un second descripteur, celui de son réveil (`sverd_io_wait`), donc toute source bâtie sur les appels de `io` s'interrompt ; une lecture faite dans une bibliothèque C est attendue jusqu'à son retour.
4. **`process`** (`import process;`) : `process::output(command("curl").arg("-sf").arg(url))` est une source, `process::input(c)` un puits, `process::run(c)` attend la fin et rend le statut. Aucun shell ne relit les arguments. La fin de la sortie d'une commande qui a échoué est une erreur (`CommandFailed`), sans quoi des données tronquées passeraient pour entières. Détruire une `CommandOutput` en route arrête la commande ; une commande qui ne lit plus donne `ConnectionLost`, pas un signal (`SIGPIPE` est retenu pendant l'écriture). POSIX seulement. `https`, `ssh`, la décompression viennent ainsi sans rien dans le langage ni dans la bibliothèque.
5. **`net`** (`import net;`) : TCP. `net::connect(host, port, ms)` et `net::accept(&listener, ms)` rendent une `TcpConnection`, à la fois source et puits ; `ms` borne chaque attente (`TimedOut`), `net::FOREVER` sinon. `net::share(&c)` est la même connexion une seconde fois, pour lire d'un côté et écrire de l'autre ; `finish` dit à l'autre bout qu'il n'y aura plus rien. `net::listen(host, 0)` prend un port libre, que `net::port` dit. Pas de TLS (`process` et `curl`), pas d'UDP. La résolution d'un nom est faite par la bibliothèque C : ni bornée, ni interruptible. POSIX seulement.
6. **Bases de données** : `db` a ce qu'elles partagent (`DbValue`, `DbRow`, `DbArgs`, `DbError`), un module par base a le reste. Une requête se lit ligne à ligne (`for row in &mut q`) ou par blocs dans un tableau (`fetch(&mut q, a)`, `NULL` y est un NaN, un texte une erreur) ; ses arguments sont liés, jamais écrits dans le SQL. **`sqlite`** (`-lsqlite3`) : fait, déclarations écrites à la main, donc sans header à installer. **`postgres`** (`-lpq`) : mêmes fonctions, arguments `$1`, `$2` ; les lignes viennent une à une du serveur, jamais toutes en mémoire. Une connexion sert une requête à la fois : celle-ci prend le lien dans un `Channel` d'une place et le rend à sa fin, une seconde en même temps est une erreur ; détruite en route, elle est annulée. `COPY` est refusé. Une attente dans `libpq` ne s'interrompt pas. Testé ici contre une doublure de `libpq` (`test/exec/Inputs/fake_pq.c`), et dans la CI contre un vrai serveur (`REQUIRES: postgres`, `SVERD_PG`).

Les types d'un module importé se nomment sans lui : deux modules de la bibliothèque n'exportent donc jamais le même nom de type (`TcpConnection`, `SqliteConnection`), ce que vérifie `test/modules/library-together.sverd`.

**État (2026-12-17)** : les six points sont faits, le test contre un vrai serveur PostgreSQL passe dans la CI.

**Acceptation** : une source lente, coupée au milieu d'un nombre, en erreur ou abandonnée en route donne le bon résultat ou un `Err`, jamais un blocage ; les threads passent sous ThreadSanitizer ; un client et un serveur locaux se parlent ; une requête se lit ligne à ligne et par colonnes.

### M6 — Fortran et algèbre linéaire (4–6 semaines)

- `extern "fortran"` (mangling, longueurs cachées, passage direct des vues `ColMajor` avec `lda`, retour de complexes par thunk) ; wrappers `linalg`.

**Acceptation** : appel de `dgemm`/`dgemv` en Fortran depuis Sverd avec des `View<f64, 2>` par défaut, sous-bloc `a[i0..i1, j0..j1]` compris, résultats comparés à une référence C.

**État (2026-12-13)** : le critère passe (`test/exec/fortran-blas.sverd`, contre des `dgemm` et `dgemv` de référence compilés par gfortran ; la référence des résultats est écrite en Sverd, pas en C). Le jalon est terminé (2026-12-15) : `from_raw_strides` (D90), le module `linalg` (D91), dont les tests tournent contre OpenBLAS dans la CI (`REQUIRES: cblas`), sur x86-64 et sur ARM. Le passage des complexes à C et à Fortran est fait (2026-12-15, §3.15).

### M7 — Parallélisme et MLIR (ouvert)

- *Unroll-and-jam* (**fait**, D54) : à `-O3`, deux passes de la boucle externe d'une paire sont fondues dans la boucle interne. C'est ce qui séparait `sverdc` de gfortran sur `dgemm` (`bench/ANALYSE.md`). CodeGen choisit la boucle (`jams`) : paire parfaite, bornes de la boucle interne indépendantes de l'externe, corps fait de calculs sur des éléments (ni appel, ni pointeur brut, ni variable de dehors écrite), indices qui sont une variable de la paire à une constante près ou qui ne dépendent pas de la paire, et au moins un élément écrit que la boucle externe ne déplace pas (`c[i, j]` sous `k`), dont les deux passes partagent alors la lecture et l'écriture. La boucle porte `llvm.loop.unroll_and_jam.count 2` ; la passe de LLVM, placée avant le vectoriseur et suivie d'`indvars`, `early-cse` et `dse`, revérifie les dépendances et fait la transformation. Son analyse de dépendances tient pour acquis qu'un indice reste dans son extent (`da-disable-delinearization-checks`) : c'est ce que dit le langage des indices admis, et elle ne sert qu'à cette passe. `-fno-unroll-and-jam` l'éteint, `-funroll-and-jam` l'allume aux autres niveaux. Reste : un facteur autre que 2, les nids que LLVM refuse (dépendance qu'il ne sait pas écarter), MLIR.
- Threads pour `parallel for` via `llvm::OpenMPIRBuilder`, avec seuil de coût (**fait**, réductions des nombres et des `bool` comprises, option `-fthreads`, D49 ; seuil fondé sur le coût du corps ; les réductions par un opérateur du programme et le coût d'un corps dont une boucle a une longueur connue seulement à l'exécution sont faits depuis le 2026-12-15). Tuilage des nids dans le HIR (**commencé**, `-ftile`, D92, éteint par défaut : `lib/HIR/Tile.cpp` ; reste : mesurer sur une vraie machine, choisir les tailles de tuiles). Échange des boucles d'un `parallel for` (**fait**, D106, à `-O3` : `lib/HIR/Interchange.cpp` ; reste : l'échange d'un `for` ordinaire, qui demande une analyse de dépendances comme celle de `JamScan`). Étude puis introduction d'un dialecte MLIR (ou `affine`/`linalg`) alimenté depuis le HIR, pour tiling, interchange, fusion des nids de boucles N-dim.
- Fusion des nids (**fait**, D109, 2026-12-21) : dans le HIR, à `-O3`, deux nids consécutifs qui touchent les mêmes éléments aux mêmes itérations (`let t = a + b; c = t * d;`) n'en font qu'un (`lib/HIR/Fuse.cpp`). Les stencils aussi : le second nid lit les voisins de ce que le premier écrit, il tourne quelques pas derrière lui (MLIR ne les fusionne pas, `docs/MLIR.md`). Reste : retirer l'écriture d'un tableau temporaire que rien ne relit après la fusion, et fusionner plus de deux nids.
- Partage de plusieurs boucles d'un nid (**fait**, D107, 2026-12-21), à la manière de `collapse` d'OpenMP : avec `-fthreads`, un nid dont la première boucle est courte (`parallel for c in 0..3, j in 0..n, i in 0..m`, trois canaux d'une image) n'occupait que trois threads. Les boucles suivantes la joignent, à l'exécution, jusqu'à quatre itérations par thread, quand leurs bornes ne dépendent pas des indices du nid (§3.13). Reste : un nid de deux boucles dont la première est courte, où joindre la plus interne demanderait de la couper en blocs pour qu'elle reste vectorisée.
- Possible : interfaces `.sverdi` stabilisées, spécialisation par contraintes (explicite).

### M8 — GPU (ouvert)

- Attribut `[[kernel]]`, `Space` dans `View`, backends NVPTX/AMDGPU, runtime d'offload LLVM.

### M9 — Outils d'édition (en cours, demandé par l'auteur le 2026-12-15)

Le langage doit s'écrire dans les grands éditeurs avec l'autocomplétion et la coloration syntaxique : Vim et Neovim, Emacs, VS Code au moins. Le jalon ne dépend ni de M7 ni de M8 et peut se faire avant eux ou en parallèle (commencé le 2026-12-16, D93).

- **Serveur de langage** (`sverd-lsp`, protocole LSP, sur l'entrée standard) : un seul serveur pour tous les éditeurs. Il réutilise `Lex`, `Parse` et `Sema` comme bibliothèque, sans seconde analyse du langage à maintenir. Par ordre d'utilité : diagnostics à la frappe (ceux de `sverdc`, élaboration comprise ; **fait** côté serveur le 2026-12-16, `tools/sverd-lsp` ; une erreur de syntaxe ne cache plus celles des types ni des moves du reste), complétion (noms visibles, champs et fonctions après `x.`, variantes après `E::`, modules après `import` ; **fait** le 2026-12-16, dans un programme en cours de frappe aussi), type au survol, aller à la définition, aide à la signature (**faits** le 2026-12-16 ; le prélude s'ouvre dans `prelude.sverd`, que la compilation écrit à côté de `sverdc`), références, renommage et symboles du document (**faits**), extraction d'une fonction (**fait** : action de code `refactor.extract.function`). Le renommage et l'extraction réanalysent le programme changé et refusent, avec la raison, ce qui en changerait le sens ou y mettrait une erreur.
- **Ce que cela demande au compilateur** : une analyse qui survit à un source incomplet (reprise sur erreur du parseur, `Sema` qui continue après un nom inconnu), des positions de fin pour chaque nœud (des intervalles, pas seulement un début), une table des usages vers les déclarations que `Sema` connaît déjà, et l'analyse d'un tampon en mémoire plutôt que d'un fichier. Les modules importés sont relus par leur interface (D38).
- **Coloration syntaxique** (**fait**, `editors/`, voir son `README.md`) : une grammaire Tree-sitter (Neovim, Emacs 29 et suivants, Helix), une grammaire TextMate pour VS Code, un fichier de syntaxe Vim classique. Le serveur peut ajouter les *semantic tokens* (un paramètre de type n'a pas la couleur d'un struct).
- **Intégrations** : une extension VS Code (grammaire et client du serveur, **fait**), Vim par `vim-lsp` (**fait**), la configuration pour `nvim-lspconfig`, pour `eglot` et `lsp-mode`, dans `editors/`.
- Reste : essayer Neovim et Emacs avec le serveur (configurations écrites dans `editors/README.md`), remis à plus tard par l'auteur le 2026-12-16 : [#3](https://github.com/comuafr/sverd/issues/3), qui suit l'essai des quatre éditeurs.
- Possible ensuite : formateur (`sverd-fmt`, [#4](https://github.com/comuafr/sverd/issues/4)), linter (D22, [#5](https://github.com/comuafr/sverd/issues/5)), autres actions de code.

**Acceptation** : dans VS Code, Neovim et Emacs, un fichier `.sverd` est coloré, les erreurs de `sverdc` s'affichent à la frappe, `x.` propose les champs et les fonctions du type de `x`, et « aller à la définition » fonctionne à travers un `import`, prélude et `std/` compris. Les réponses du serveur sont testées par lit sur des échanges LSP enregistrés.

**Total du socle (M0 à M6)** : 56 à 81 semaines, soit de l'ordre d'**un an et demi-développeur**, avec la même incertitude. M3 et M5 en portent la plus grande part.

---

## 10. Tests et validation

- **Tests de langage** : `lit` + `FileCheck`, sur quatre niveaux :
  1. *parse* : AST dump attendu ;
  2. *sema* : diagnostics attendus (`// expected-error {{...}}` à la Clang) ;
  3. *hir* : HIR attendu (destructions, contrôles, witnesses résolus, nids fusionnés) ;
  4. *codegen* : IR attendu (attributs `noalias`, métadonnées, `nuw nsw`, appels directs).
- **Tests d'exécution** : programmes compilés et exécutés, sortie comparée.
- **Vérification** : vérificateur HIR et `verifyModule` après chaque génération.
- **Justesse des attributs** : chaque test codegen portant sur un attribut d'effet existe en debug et en release.
- **Sémantique Fortran** : tests différentiels dédiés (affectation avec chevauchement, nombre d'itérations, pas négatifs, sous-blocs avec `lda`) contre gfortran et flang.
- **Tests différentiels** : kernels Sverd vs référence C/Fortran (tolérances flottantes explicites).
- **Sanitizers** : ASan/UBSan sur le runtime et les programmes de test ; `-fcheck-alias` et bornes en debug.
- **Fuzzing** : parser (libFuzzer) sur des entrées aléatoires, vérification de l'absence de crash.
- **Performance** : suite `bench/` (M-1), exécutée en CI nocturne, avec détection de régression.
- **Compatibilité LLVM** : job CI qui construit contre la dernière stable et contre `main` (alerte uniquement).

---

## 11. Bibliothèque standard (plan)

| Module | Contenu | Jalon |
|--------|---------|-------|
| `core` | `Range`, `Clone`, `Copy`, `drop`, `panic`, `assert`, `mem::swap/move/bitcast` ; puis `Option`, `Result` ; `Zero`, `Numeric` (D57, dans le prélude) | M1, M3b |
| `array` | `Array<T,R>`, `View<T,R,L,S>`, `Layout`, `Alloc`, `split_at`, opérations élément par élément | M1, M4 |
| `math` | `sqrt, cbrt, exp, exp2, expm1, log, log2, log10, log1p, sin, cos, tan, asin, acos, atan, atan2, sinh, cosh, tanh, pow, hypot, floor, ceil, round, trunc, copysign, fma, erf, erfc, abs, min, max` (intrinsics LLVM + libm, D99) | M1 |
| `num` | concepts `Numeric`, `Float`, `Integer`, `Scalar`, et leurs `impl` pour les types primitifs | M3 |
| prélude | `str`, `String`, `List<T>`, `Format`, `Parse`, `Iterator`, `Unit`, `print`, `println`, `eprint`, `eprintln` (D81 à D84) | M5b |
| `io` | `File`, `Path`, `Directory`, `Reader`, `Writer`, `read_lines`, tableaux binaires et `.npy` ; `io::raw` : `Fd`, `open`, `read`, `write`, `seek`, `close` (D85) | M5b |
| `linalg` | Wrappers typés BLAS/LAPACK via FFI Fortran/C | M6 (fait, D91) |
| `random` | `Rng` (xoshiro256\*\*, semé par splitmix64) : `uniform`, `normal`, `exponential`, `below`, `fill_uniform`, `fill_normal`, `shuffle`, `stream`, `jump`, état à sauver et à reprendre | fait (D94) |
| `sort` | `sort`, `sort_by`, `argsort`, `argsort_by`, `is_sorted`, `is_sorted_by`, `search`, `search_after` | fait (D94) |
| `fft` | `fft`, `ifft`, `rfft`, `irfft`, `fft2`, `ifft2`, toutes longueurs, `f32` et `f64` ; `Plan` et `RealPlan` (`forward`, `inverse`) pour répéter une longueur | fait (D94) |
| `stats` | `mean`, `variance`, `std_dev`, `median`, `quantile`, `histogram`, `covariance`, `correlation` | fait (D94) |
| `parallel` | Primitives de réduction, barrières (v2) | M7 |

**Bibliothèque numérique (D94)**, dans `std/`, en Sverd, sans dépendance :

- Les fonctions prennent une `View<T, 1, Strided>` (ou de rang quelconque pour `stats`) : un tableau, une colonne et une ligne de matrice passent tous. Le résultat d'une FFT va dans une vue contiguë.
- `random` : la même graine donne les mêmes nombres partout. Dans un `parallel for`, `r.stream(k)` donne un générateur à chaque tour : le résultat ne dépend pas du nombre de threads. Ce n'est pas un générateur pour la cryptographie.
- `sort` : tri rapide, par insertion sur les petits morceaux, par tas quand les pivots sont mauvais (`n log n` au pire). `argsort` est un tri par fusion.
- `fft` : y[k] est la somme des x[j] exp(-2 i pi j k / n). Facteurs 4, 2, 3, 5 et premiers jusqu'à 31 ; un facteur plus grand passe par une convolution (Bluestein). `forward` et `inverse` d'un `Plan` n'allouent rien, sauf pour un tel facteur ; ceux d'un `RealPlan` allouent un tableau de travail, sauf `forward` pour une longueur paire et une vue contiguë. `fft2` prend aussi un bloc d'une matrice. `fft2` partage les colonnes puis les lignes entre les threads.
- `stats` : les sommes sont faites en `f64`, même pour des `f32`. `quantile` interpole entre deux éléments et `histogram` compte la borne haute dans la dernière classe, comme NumPy ; ce qui est hors des bornes et les NaN ne sont pas comptés. Un NaN parmi les éléments donne un NaN.

---

## 12. Risques et mitigations

| Risque | Gravité | Mitigation |
|--------|---------|------------|
| Génériques vérifiés à la définition : le sema est complexe (types abstraits, surcharge par contraintes, cohérence) | Haute | `TypeParam`/`ConstraintEnv` dès M0 ; résolution figée et cohérence spécifiées (§3.9) ; M3 est le plus long. Limiter la v1 (pas de spécialisation, pas de variadiques) |
| Attributs d'effets faux, donc miscompilation silencieuse | Haute | Attributs calculés sur le HIR élaboré ; tests debug et release (§10) |
| Bugs LLVM autour de `noalias` (historique de Rust : activé/désactivé/réactivé) | Moyenne | Suite de tests ciblée ; option `-fno-noalias` pour diagnostiquer ; suivre les trackers LLVM ; tester avec/sans LTO |
| `noalias` perdu pour les pointeurs dans des agrégats | Moyenne | ABI interne scalarisée (§6.7) ; métadonnées `alias.scope` pour les pointeurs chargés |
| UB silencieux si le contrat d'aliasing est violé | Moyenne | Garde-fous statiques étendus aux vues + `-fcheck-alias` en debug + documentation claire |
| HIR : coût initial et tentation de sur-conception | Moyenne | Un seul niveau, minimal en M0, pas de passes d'optimisation propres avant M4 |
| `ColMajor` par défaut surprend les utilisateurs venant du C | Moyenne | Documentation ; `RowMajor` explicite ; avertissement quand la boucle interne d'un nid parcourt l'indice externe |
| Temporaires cachés dans les affectations de tableaux | Faible | `-Wtemporary` ; aucun temporaire dans les cas courants |
| Dépendance aux bibliothèques Clang (taille du binaire, couplage de version) | Faible | Version commune à LLVM, figée par release |
| `import c` : mappage complet de C (macros, bitfields, unions, variadiques) | Moyenne | Sous-ensemble documenté ; repli sur des déclarations manuelles |
| IR naïf du front-end plus lent que Clang (allocas non promues, GEP, absence de TBAA) | Moyenne | Allocas en entrée, TBAA, vérifier l'IR avec `opt -O2` ; comparer à Clang sur la suite `bench/` |
| Dérive de périmètre (traits, GPU, macros…) | Haute | Roadmap stricte ; fonctionnalités hors périmètre notées en §1.3 |
| Évolution rapide des API LLVM/Clang | Moyenne | Version figée par release, `find_package(LLVM)` dans CMake, mise à jour trimestrielle |
| Gain de performance faible face à du C++ expert | Moyenne | M-1 et ses critères comme décision go/no-go ; valeur par l'ergonomie sinon |
| Concurrence : Mojo 1.0, ouvert, couvre déjà les kernels CPU et GPU via MLIR | Haute | Différenciation par la sémantique et l'interop Fortran, la syntaxe C, un compilateur AOT simple ; mesure directe en M-1 (critère D) |
| Calendrier : M3 et M5 sous-estimés | Haute | Estimations doublées depuis la v0.1 ; M3b et M6 sont compressibles, pas M3 |
| Adoption/écosystème | Haute | Interop C/Fortran dès le début ; bibliothèques de base ; documentation |

---

## 13. Questions ouvertes (à trancher au fil des jalons)

Tranchées en v0.2 par la règle d'arbitrage : passage `Array` vers `View`, contraction FMA, overflow signé et type des indices, borrow checking, layout par défaut, modèle de parallélisme. Tranchée par la roadmap : date des enums.

1. **Base des indices** : **tranché le 2026-12-08 : base 0** (cohérent avec la syntaxe C et les intervalles semi-ouverts). Les alternatives écartées étaient la base 1 et les bornes inférieures libres, à la Fortran ; c'est le seul point où la règle d'arbitrage n'a pas été suivie.
2. **Langage dans le langage** : **tranché le 2026-12-09 : (a), sous-ensemble compile-time du même langage** (`const fn`, interpréteur sur HIR, §3.10). L'alternative écartée était (b), un mini-langage déclaratif de prédicats. Mise en œuvre étalée : d'abord les expressions constantes sans appel, puis les `const fn`.
3. **Conformité aux concepts** : **tranché le 2026-12-09 : hybride structurel + `impl` explicite avec cohérence** (D27, §3.9). L'alternative écartée était le strictement nominal (choix de Carbon et de Rust). L'exception accordée aux types importés de C suit le texte de §3.9 et reste liée à D24 (PROPOSITION).
4. **Indexation par un autre entier signé** : **tranché le 2026-12-12 : pas d'indexation par `i32` sans cast.** Question posée : sans cast : exception sans perte à la règle de non-conversion, utile pour les formats creux (CSR).
5. **Non signés** : **tranché le 2026-12-12 : les non signés bouclent (wrap), comme aujourd'hui.** Question posée : wrap *(actuel)* ou overflow illégal comme pour les signés, avec opérateurs wrapping explicites.
6. **Réassociation flottante** : **tranché le 2026-12-12 : IEEE strict hors `reduce` (D13 devient DÉCIDÉ).** Question posée : IEEE strict hors `reduce` *(proposé)* ou règle Fortran (réassociation libre hors parenthèses). Dans les deux cas, respect des parenthèses sous `[[fastmath]]` : `llvm.arithmetic.fence` existe, son support par cible est à vérifier.
7. **Réductions `min` / `max` flottantes** : **tranché le 2026-12-12 : `minnum`/`maxnum` ; le signe d'un zéro rendu par `min`/`max` n'est pas spécifié (D46), comme pour le point 24.** Question posée : lowering exact, à choisir en M-1.
8. **Fonctions élémentaires** : application élément par élément des fonctions utilisateur `[[pure]]`, à la `ELEMENTAL`.
9. **Enums et `match`** : **tranché le 2026-12-11** (D32, §3.12) : charges positionnelles, construction qualifiée, étiquette `u8` et zone commune avec la seule niche de `Option<&T>`, `match` instruction à motifs plats, exhaustivité vérifiée, `try` sans conversion d'erreur, `Option` et `Result` dans un prélude. Écartés pour la v1 : champs nommés, `Some(x)` sans qualification, `match` expression, motifs imbriqués et gardes, conversion de l'erreur par un concept.
10. **`-fcheck-alias` sur les cas indécidables** : **tranché le 2026-12-12 : silencieux sur les cas indécidables ; `-fcheck-alias=strict` les refusera tous (pas encore implémenté, l'option est refusée).** Question posée : silencieux *(proposé)* ou erreur.
11. **Généricité sur la mutabilité des vues** : absente en v1 ; à évaluer si les doubles surcharges prolifèrent.
12. **Strings** : **tranché le 2026-12-15** (D81, D82) : `String` propriétaire et `str` vue, en UTF-8 garanti ; le littéral est un `str`.
13. **Licence, hébergement** : licence **tranchée le 2026-12-09 : Apache-2.0 avec exception LLVM** (`Apache-2.0 WITH LLVM-exception`). L'hébergement (dépôt indépendant *(actuel)* vs sous-projet LLVM) reste ouvert.
14. **MLIR** : moment de bascule, éclairé par le critère C de M-1. Étude faite le 2026-12-15 (`docs/MLIR.md`) : elle propose de transformer d'abord dans le HIR (tuilage et échange des nids d'un `parallel for` et d'une affectation de tableaux, légaux sans analyse de dépendances) et de garder MLIR pour la fusion et le décalage temporel. À trancher par l'auteur.
15. **Garde-fous des vues** : **tranché le 2026-12-09 : règles ad hoc de §3.4** (D26). L'alternative écartée était les projections à la Hylo : elles prouvent l'exclusivité, mais retirent les vues en champ et les vues entrelacées, et reviennent à un vérificateur d'exclusivité que D22 écarte. La revue détaillée de Hylo prévue en préalable n'a pas été faite.
16. **Origine de `Copy`** : **tranché le 2026-12-10 : concept prédéfini** (D28), satisfait par tout type qui n'est pas move-only, sans fonction à fournir. L'alternative écartée était une propriété propre au compilateur, hors du système de concepts. Les références et les vues sont `Copy` : la contrainte ne dit donc pas qu'un type est sans emprunt.
17. **Concepts et emprunts** : **tranché le 2026-12-11 : un type qui contient une référence ou une vue ne satisfait aucun concept déclaré** (D29, §3.9). Les garde-fous de §3.4 restent vérifiés à la définition. Écartées : une contrainte séparée à écrire dans chaque générique (`T: Value`), et le report des erreurs de garde-fous à l'instance. Si un concept sur un type à vues devient nécessaire, la voie retenue est une marque sur le concept qui autorise les emprunts, pas une contrainte de plus sur les génériques numériques.
18. **Contrainte d'un type associé** : **tranché le 2026-12-11 : dans le concept** (D30, §3.9), `type Real: Copy, Numeric;`, vérifiée sur chaque `impl`. Écartée : la contrainte au site d'usage (`where T::Real: Numeric`), qui se répéterait dans chaque fonction alors qu'elle fait partie du contrat du concept.
19. **Vue sur un pointeur brut** : **tranché le 2026-12-11 : `View::<T, R>::from_raw(p, n0, ...)`** (D31, §3.6), dans `unsafe`, sans racine, avec contrôle debug du pointeur nul et des extents négatifs. La forme avec strides (`lda`) est renvoyée à M6.
20. **Réaffectation d'une vue** : **tranché le 2026-12-11 : `v => w`** (D36, §3.6), à la manière de l'affectation de pointeur de Fortran, avec `-Warray-copy` pour signaler la copie de `a = b`. Le choix du symbole `=>` reste modifiable.
21. **Forme de l'interface d'un module** : **tranché le 2026-12-12 : (a), interface textuelle (D38), tant qu'aucune mesure sur un programme de taille réelle ne demande autre chose.** Question posée : le plan annonce des interfaces sérialisées avec le HIR des génériques. Le morceau 2 écrit une interface textuelle, le source du module réduit à ce que les autres modules utilisent, que l'importeur analyse de nouveau (D38). (a) garder cette forme : simple, lisible, sans format binaire à faire évoluer ; l'analyse des corps de génériques est refaite par chaque importeur. (b) sérialiser types et HIR : plus rapide sur de gros modules, mais un format à maintenir, à stabiliser en M7 (`.sverdi`). À trancher avec des mesures sur un programme de taille réelle. De même le mode par défaut : aujourd'hui un seul objet sans option, la compilation séparée avec `--build-dir`.
22. **Portée de la contraction FMA** : **tranché le 2026-12-12 : (a), comme Fortran : le flag `contract` porte sur chaque opération, la fusion traverse les instructions (D46) ; §3.11 corrigé.** Question posée : §3.11 dit « à l'intérieur d'une expression » et aussi « flag `contract`, comme les compilateurs Fortran ». Le compilateur met le flag `contract` sur chaque opération : LLVM fusionne donc aussi `let t = a * b; return t - c;`, comme gfortran, ce que Clang ne fait pas par défaut. Trouvé par la suite de torture. (a) garder (Fortran) et corriger la phrase ; (b) se limiter à l'expression avec `llvm.fmuladd`, comme Clang.
23. **Vue vivante pendant un appel qui remplace sa racine** : **tranché le 2026-12-12 : (b), l'attribut de paramètre `[[replaces]]` (D41, §3.4). Reste non couvert : `fn setv(h: &mut H) { h.v => h.arr.view(); }`, qui fabrique chez l'appelant un détenteur de lui-même.** Question posée : { h.v => a.view(); *a = Array::new(4); }`, et `fn setv(h: &mut H) { h.v => h.arr.view(); }` qui fabrique chez l'appelant le détenteur de lui-même que la règle refuse en local) : `let v = a.view(); reset(&mut a); v[0]` est accepté, et `reset` peut faire `*a = Array::new(...)` : `v` lit alors de la mémoire libérée. La règle 3 étendue à l'affectation ne voit que la fonction qui affecte. Trouvé par la suite de torture, non corrigé. (a) un appel qui reçoit `&mut` vers une valeur move-only invalide les vues et références vers elle (strict : refuse aussi `fill(&mut a)` avec une vue vivante) ; (b) interdire dans une fonction d'affecter une valeur move-only à travers un paramètre `&mut` sauf si la fonction le déclare (attribut), et n'invalider que pour ces fonctions ; (c) laisser ainsi et le documenter comme limite du modèle sans borrow checker.
24. **`min`/`max` et zéros signés** : **tranché le 2026-12-12 : (a), non spécifié, comme `MIN` de Fortran (D46).** Question posée : `min(0.0, -0.0)` donne `+0` à la compilation et à `-O0`, `-0` à partir de `-O1` (`llvm.minnum` ne fixe pas le cas). (a) non spécifié, comme `MIN` de Fortran ; (b) `minimumnum` d'IEEE 754-2019 partout, au prix de la vectorisation sur x86.
25. **Trou dans la localité d'un `parallel for`** : **tranché le 2026-12-12 : (a) (D42, §3.13) : une variable de dehors dont le type contient une `&mut` n'est pas utilisable dans le corps, sauf une `&mut` vers un tableau, dont on écrit les éléments. Le dernier cas, la variable d'un `reduce` lue ou écrite à travers une référence, une vue ou une closure prise avant la boucle, est refusé depuis le 2026-12-21 (§3.13) : il donnait `inf` sur un thread et un autre résultat avec `-fthreads`.** Question posée : la règle refuse une écriture dont la place part d'une variable de dehors, mais une référence `&mut` de dehors copiée dans une variable du corps (`let q = p;`), liée par un `match`, passée à une fonction qui écrit, ou capturée `[&mut n]` par une lambda de dehors appelée dans le corps, écrit hors du corps sans erreur. Trouvé par la suite de torture, non corrigé. (a) refuser dans le corps toute lecture d'une `&mut` de dehors et tout appel d'une lambda qui capture en `&mut` (strict, simple) ; (b) suivre les racines comme en §3.4 (une place dont la racine est dehors) ; (c) documenter comme limite jusqu'aux threads de M7.
26. **Référence vers la charge d'un enum `Copy`** : **tranché le 2026-12-12 : (a), la règle 3 sur l'affectation vaut pour tout enum à charge (D40).** Question posée : dans `match r { E::A(x) => { *r = E::B(2.0); *x = 7; } }`, `x` désigne la charge de la variante `A` et survit au remplacement de l'enum entier : l'écriture tombe dans les octets du `f64`. La règle 3 étendue à l'affectation ne couvre que les valeurs move-only (le même programme avec une charge move-only est refusé). Trouvé par la suite de torture, non corrigé. (a) étendre la règle 3 à l'affectation de tout enum à charge ; (b) limite documentée.
27. **Tableau local de taille démesurée** : **tranché le 2026-12-12 : (b), avertissement localisé au-delà de 1 MiB (D43).** Question posée : `let a: [1000000000000]i32` est accepté, avec pour seul message un avertissement de LLVM sans position, et le programme plante au démarrage. (a) erreur au-delà d'une taille fixée (laquelle ?) ; (b) avertissement localisé ; (c) rien, comme C.
28. **Visibilité des champs** : **tranché le 2026-12-12 : (b), privés par défaut, `pub` devant un champ l'ouvre aux autres modules (D44, §3.14).** Question posée : un champ de struct est lisible et modifiable depuis tout module qui voit le type ; le parseur accepte `pub` devant un champ et l'ignore. Le plan ne dit pas si un champ sans `pub` est privé. (a) tous les champs publics, `pub` refusé devant un champ ; (b) privés par défaut, comme les fonctions.
29. **Appel à travers une référence vers une closure** : **tranché le 2026-12-12 : (a), `r(1)` avec `r: &closure` ou `r: &fn(...)` déréférence à l'appel.** Question posée : `let r = &g; r(1)` est refusé (« cannot be called »), `(*r)(1)` marche, et `f: &F` s'appelle dans un générique. (a) déréférencement automatique à l'appel ; (b) laisser.
30. **Intrinsèques à plusieurs arguments sur des tableaux** : **tranché le 2026-12-12 : (a), élément par élément, y compris quand le résultat va dans un `Array`.** Question posée : `sqrt(a)` s'applique élément par élément, `fma`, `min`, `max`, `pow`, `hypot` sur des tableaux sont refusés avec un message de type. (a) élément par élément aussi ; (b) « not supported yet ».
31. **Frictions des garde-fous sur du code naturel** : **tranché le 2026-12-12 : trois règles de plus (D45, §3.4) : `swap` de deux vues, `split_at(k, d)` le long de toute dimension, indices prouvés distincts à une constante près. Restent à `unsafe` ou à une réécriture : `swap(&mut v[i], &mut v[j])` avec `i` et `j` quelconques, le repli générique (D29), `f(g(x))` vers une référence, une ligne passée pour une `View` contiguë.** Question posée : 35 programmes réalistes (gradient conjugué, multigrille, LU, FFT, tris, graphes…) compilent, mais avec des contournements. Par gêne décroissante : (1) le double tampon `front => back; back => tmp` puis `step(front, back)` est refusé (les deux vues ont les deux racines, D36) ; (2) un repli générique `acc = f(acc, x[i])` avec `f: F` est refusé (« may hold a mutable reference », D29) ; (3) deux lignes d'une même matrice dont une écrite (`split_at` ne coupe que la dernière dimension) ; (4) `swap(&mut v[i], &mut v[j])` ; (5) `f(a[..k], a[k + 1..])`, deux colonnes voisines `m[.., j]` et `m[.., j + 1]`, les moitiés de deux `split_at` différents ; (6) `f(g(x))` quand `f` prend une référence ou une vue demande un `let` ; (7) une ligne est une vue `Strided` et ne passe pas pour une `View` contiguë. Chacun demande aujourd'hui `unsafe` ou une réécriture. À trancher : lesquels méritent une règle de plus (indices distincts prouvés, `split_at` par dimension, échange de vues), lesquels restent à `unsafe`.
32. **`-fcheck-alias` et référence contre vue à pas** : **tranché le 2026-12-12 : (a), le test exact vaut aussi entre une référence et une vue de rang 1.** Question posée : `f(m[0, ..], &mut m[0, 2])` dans `unsafe` n'est pas signalé (une référence est comparée par plage d'octets, le test exact ne vaut qu'entre deux vues de rang 1). (a) étendre le test exact ; (b) documenter.
33. **Plusieurs opérations de réduction sur une boucle** (rencontré en portant `REDUCE_STRUCT` de RAJAPerf) : **tranché le 2026-12-12 : plusieurs clauses `reduce(...)` devant le `for`** (D48).
34. **Threads de `parallel for`** : **tranché le 2026-12-12 : option `-fthreads` éteinte par défaut, `OpenMPIRBuilder`, seuil sur le nombre d'itérations** (D49). Reste ouvert dans M7 : le choix de MLIR (point 14).
59. **Suites du §3.6 et du rang générique** : **tranché le 2026-12-14**. (1) `break` dans `for j in 0..n, i in 0..m` : il quitte la boucle interne, comme l'implémentation le faisait (D76) ; dans `for x in v`, qui est une seule boucle, il quitte tout. (2) `One` et `Ordered` à part de `Numeric` (D77), plutôt que `one()` dans `Numeric` (qui aurait cassé les `impl` existants) ou `One` seul. (3) `minval` / `maxval` d'un tableau vide pour un type sans infini : panic en debug, indéfini sans, plutôt que d'exiger `lowest()` et `highest()`. (4) `View::<T, R>::from_raw_like(p, v)` (D78), plutôt que des extents dans un `[R]isize` ou rien. (5) `match R { 2 => ... }` sur un paramètre de valeur (D79), plutôt que `match rank(v)` ou d'attendre.
85. **Paires entrelacées (D111)** : **demandé le 2026-12-21 par l'auteur** (« attaque les complexes »), après l'analyse de l'assembleur de `examples/stencil-generic` : le vectoriseur de LLVM sépare un tableau de complexes en parties réelles et imaginaires par des mélanges qui traversent le registre, puis les réentrelace, là où gcc calcule sur les paires (`vfmaddsub`). La passe `complex-deinterleaving` de LLVM fait ce travail pour AArch64 et ARM, pas pour x86. Les réductions (`reduce(+: s) for ... { s += a[i] * b[i]; }`) suivent, **demandées le même jour** : l'opérateur `+` de `complex<T>` étant une fonction, `reduce` ne réassociait rien et la boucle n'était pas vectorisée du tout ; CodeGen met maintenant à jour champ par champ, et la passe apparie les deux récurrences. Une réduction sans `reduce` reste stricte, donc scalaire.
84. **Reste des boucles vectorisées (D110)** : **demandé le 2026-12-21 par l'auteur**, après l'analyse de l'assembleur de `examples/stencil-generic` : le stencil 5 × 5 en `f32` perdait un tiers de son temps dans le reste scalaire de chaque ligne, que gcc vectorise par 4. Le réglage est global (toutes les boucles) ; la suite M-1 ne change qu'un noyau. La largeur du reste est celle que choisit le modèle de coût de LLVM (2 ou 4 `f32`).
83. **Fusion des nids (D109)** : **demandée le 2026-12-21 par l'auteur**, après l'essai de MLIR (`docs/MLIR.md`) : MLIR ne fusionne que les nids qui touchent un élément au même indice, ce que le HIR fait aussi simplement. Choix faits en route, à confirmer : (a) allumée à `-O3` comme l'échange (D106), sans les contrôles debug ; (b) quand les bornes ne s'écrivent pas pareil, elles sont comparées à l'exécution, et les deux nids restent tels quels si elles diffèrent, plutôt que de supposer les extents conformes ; (c) deux nids seulement, pas une chaîne ; (d) l'écriture du tableau temporaire reste, même quand rien ne le relit. Stencils (**demandés par l'auteur le 2026-12-21**) : (e) à une boucle, par blocs de 512 tours (une taille fixe, pas mesurée, que `-ftile-size` ne règle pas), parce que fusionnée tour par tour la boucle relirait `s` tours plus tard ce qu'elle vient d'écrire, ce qui limite le vectoriseur à deux éléments ; à plusieurs boucles, seules les externes sont fusionnées ; (f) avec `-fthreads`, deux `parallel for` dont les tours ne sont plus indépendants une fois fusionnés ne le sont pas, pour garder les threads ; (g) un écart de plus de 64 éléments n'est pas un voisin. Inlining (**demandé par l'auteur le 2026-12-21**, pour `examples/stencil-generic`) : (h) dans le HIR, allumé avec la fusion, pour les fonctions qui n'en appellent aucune, ne font que calculer (ni destruction, ni panic, ni adresse prise) et ont au plus 400 nœuds ; une instruction `f(args);`, ou un appel dont le corps est `return e;` ; (i) une fonction qui reçoit des vues ou des références n'est mise en ligne que là où chaque argument de ce genre est un paramètre de l'appelant ou un tableau qu'il a fait, et deux d'entre eux, l'un écrit, différents : sinon l'appelé perdrait ce que D10 lui garantit (l'*unroll-and-jam* de `gemm` appelée sur des vues `from_raw` le montre).
82. **Mémoire possédée par une valeur lue en `&T` (D108)** : **tranché le 2026-12-21 par l'auteur**. La comparaison du BFS de `rust-vs-rattle-bfs` (Sverd, Rust, g++, clang++) montrait que Sverd relisait à chaque voisin la longueur et le bloc de la ligne (`row.n`, `row.p`) : `push_back` écrit dans la file, et LLVM ne savait pas que la file ne recouvre pas le graphe, que le paramètre `&List<List<isize>>` ne protège qu'au premier niveau. L'auteur a étendu le contrat de D10 à la mémoire que la valeur possède. Choix faits en route : (a) le code d'un autre langage est hors du contrat, faute de savoir ce qu'il fait ; (b) les fonctions mémoire du runtime (`sverd_mem_*`, `sverd_array_*`) et `sverd_panic` n'en sont pas ; (c) une fonction importée d'une interface est tenue pour appeler du C dès qu'elle appelle du code sans corps (l'interface ne les distingue pas). Après : la boucle intérieure du BFS est celle de la version écrite à la main en assembleur, à `-O2` comme à `-O3`.
81. **`parallel for` imbriqué (D107)** : **tranché le 2026-12-21 par l'auteur**, qui y était opposé a priori : pourquoi l'écrire ? Trois raisons ont été vues, aucune ne demande de threads : (a) affirmer l'indépendance de la boucle intérieure pour qu'elle soit vectorisée (`y[idx[i], j]`, que LLVM ne sait pas prouver) ; (b) la composition, un appel à une fonction qui a son propre `parallel for` (`fft2`) ; (c) une boucle extérieure trop courte, qui relève du partage de plusieurs boucles du nid. D'où : permis, jamais partagé, et le partage de plusieurs boucles (à la manière de `collapse`) ajouté à M7. Fait le même jour (§3.13) : jointure décidée à l'exécution, jusqu'à quatre itérations par thread, la boucle la plus interne restant entière.
80. **Échange des boucles (D106)** : décidé en route le 2026-12-21, à confirmer. L'auteur a demandé de continuer le parallélisme ; l'étude M7 (`docs/MLIR.md`) proposait le tuilage puis l'échange des nids d'un `parallel for`. Choix faits : (a) allumé à `-O3` comme l'*unroll-and-jam* (D54), alors que le tuilage (D92) reste éteint : l'échange ne demande pas de taille à choisir, et son effet se lit à l'assembleur (sans lui, `c[i, j]` sous `j` n'est vectorisé que dans une version de la boucle pour un pas de colonne de 1, choisie à l'exécution et jamais prise) ; (b) les nids avec `reduce` sont laissés tels quels, pour que le résultat reste identique au bit près à celui de `-O0` ; (c) une vue `Strided` ne compte pas, ses pas n'étant pas connus ; (d) pas d'échange d'un `for` ordinaire, ni d'une affectation de tableaux, dont `planArrayAssign` choisit déjà le parcours.
79. **Collections (D105)** : demandées par l'auteur le 2026-12-20 (« une bibliothèque de collections et de collections génériques dans `std::` »). Choix faits en route, à confirmer : (a) cinq types, quatre génériques (`Map`, `Set`, `Deque`, `Heap`) et un qui ne l'est pas (`BitSet`) ; pas d'arbre ordonné ni de liste chaînée. (b) Dans le prélude plutôt que dans un module : c'est ce que `std::` nomme ; chaque compilation lit environ 400 lignes de plus (une dizaine de millisecondes). (c) `Map` garde clés et valeurs dans deux listes, dans l'ordre d'ajout ; une suppression met la dernière entrée à la place de celle qui part. Pas d'itération par paires, un champ ne pouvant pas être une référence : `keys()`, `values()`, ou `key_at(i)` et `value_at(i)`. (d) `Key` porte `hash` et `same` ensemble ; les flottants ne sont pas des clés (NaN). Le hachage n'est pas à l'épreuve d'un adversaire qui choisit les clés. (e) `Map<String, V>` et `Set<String>` se lisent aussi par un `str`. (f) `Heap<T>` demande `Ordered`, donc des valeurs copiées. (g) `swap_remove` est ajouté à `List`. Vu en route, non corrigé : `is_some(&o)` est refusé pour un `Option<String>`, une fonction `[[pure]]` ne prenant rien qui contienne un pointeur modifiable (§3.16).
78. **Flux (D103)** : le principe et l'ordre sont ceux du plan approuvé par l'auteur le 2026-12-17. Choix faits en route, à confirmer : (a) `Reader` prend un paramètre, ce qui casse les signatures qui le nomment (`Reader<Fd>` pour un fichier) et leur demande `[[replaces]]` ; (b) `IoErrorKind` a cinq sortes de plus (`TimedOut`, `ConnectionRefused`, `ConnectionLost`, `Unreachable`, `Cancelled`) et une sixième pour `process` (`CommandFailed`), donc un `match` sans `_` est à compléter. (c) Un thread ne s'ouvre pas du programme : `Channel` est public, pas le thread de lecture. **Confirmé par l'auteur le 2026-12-19 : pas de threads ouverts par le programme.** (d) Un bloc lu d'avance fait 64 Kio, taille non mesurée. (e) `sqlite` et `postgres` sont dans la bibliothèque standard, sans dépendance de `sverdc` : seul un programme qui les importe se lie avec la bibliothèque C. (f) Pas d'interface commune aux deux bases : les mêmes noms, mais deux modules. (g) `postgres::execute_rows` attend la réponse du serveur à chaque ligne : lent à travers un réseau, `COPY` ou le mode pipeline de `libpq` viendraient ensuite.
77. **`std::drop` (D102)** : **tranché par l'auteur le 2026-12-19 : `std::` expose tout ce que la bibliothèque du prélude a de public (D104)**, fonctions, types, constantes et fonctions mathématiques ; les modules (`io`, `net`) gardent leur nom. Une variante ne se nomme pas encore par ce chemin (`std::Option::Some`), comme pour un module. Question posée, point 4 de la revue, choix fait en route : l'écriture `std::drop(x)` ne change pas, et `std::` ne désigne que cette fonction ; en faire le chemin de toute la bibliothèque (`std::sum`, quand le programme a son propre `sum`) serait une règle de plus, à décider par l'auteur.
76. **Tailles dans un tableau (D101)** : point 3 de la revue, D78 rouvert avec l'accord de l'auteur sur le plan ; choix faits en route le 2026-12-17, à confirmer. (a) `like` garde son écriture, par un `impl<T, R: isize> Array<T, R>` que seule la bibliothèque peut écrire ; `from_raw_like` n'a pas de remplaçant du même nom, `from_raw(p, extents(v))` étant aussi court. (b) `from_raw` reste à côté de `from_raw_strides` : c'est le même nœud du compilateur, sans strides, et tous les appels depuis C et Fortran s'en servent. (c) `from_raw_strides` ne prend pas encore de tableaux.
75. **`[[fused]]` (D100)** : le mécanisme est le point 2 de la revue, approuvé par l'auteur ; sa forme est décidée en route le 2026-12-17, à confirmer. (a) La fonction est recopiée à l'appel plutôt que de recevoir un objet paresseux : pas de type nouveau, et la boucle est celle qu'on aurait écrite (assembleur AVX-512 comparé à celui d'avant : identique pour `dot`, `maxval(abs(a))`, `minval`, `count`, `product`, `sum` de complexes et `any`, équivalent pour `all`). (b) Un seul `return`, à la fin. (c) `minval` et `maxval` d'un type du programme s'arrêtent sur un panic pour un tableau vide, même sans contrôles debug. (d) Le langage n'y gagne pas en lignes de compilateur, mais sept cas particuliers deviennent un mécanisme que les programmes ont aussi.
74. **Ce qui peut quitter le langage (D98)** : revue faite le 2026-12-17, plan approuvé par l'auteur. À faire : (1) les fonctions de `math` déclarées en Sverd (**fait**, D99) ; (2, **fait**, D100) `any`, `all`, `count`, `sum`, `product`, `minval`, `maxval` écrites en Sverd, par un attribut de paramètre qui accepte une expression de tableaux ; (3, **fait**, D101) `like`, `from_raw_like` et `from_raw` ramenés à des tailles données dans un `[R]isize`, ce qui rouvre D78 ; (4, **fait**, D102) `std::drop` en fonction ordinaire. **Tranché par l'auteur le 2026-12-17** : l'instruction `where m { }` (D75) reste, `y = m ? f(x) : y` n'en doublant qu'une partie et écrivant tous les éléments ; `[[pure]]` reste tel quel, une promesse que le compilateur fait tenir par une erreur, et les attributs d'effets ne sont émis que pour ces fonctions. Gardés : `extern "fortran"`, `[[elemental]]`, `reduce`, `parallel for`, `split_at`, `swap`, `Array` et `View`.
73. **Installation (D95)** : demandée par l'auteur le 2026-12-17 (« un truc installable »). Choix faits en route, à confirmer : (a) une archive plutôt qu'un `.deb` et un `.rpm` ; (b) deux programmes de 90 Mo, chacun avec son LLVM, plutôt qu'une bibliothèque partagée (archive de 49 Mo) ; (c) l'édition de liens demande toujours le `cc` du système, `lld` n'est pas fourni ; (d) rien pour macOS ni Windows. Le générateur de code est celui de la machine de l'archive seule : pas de compilation croisée.
72. **Bibliothèque numérique (D94)** : l'auteur a approuvé l'interface et les trois choix (facteur `1/n`, stabilité, `n - 1`) le 2026-12-16. Choix faits ensuite, à confirmer : (a) le concept scellé `Float` a deux exigences de plus, `float_from(x: f64) -> T` et `float_to(x: T) -> f64`, sans quoi un générique ne peut pas écrire une constante de son type ; (b) `is_contiguous(a)` est dans le prélude ; (c) `uniform` est dans [0, 1[ ; (d) `Plan` ne sait que les longueurs, pas le sens : un plan sert à `forward` et à `inverse`. Manquent : FFT le long d'une dimension choisie, FFT 3D, tri de deux tableaux ensemble, autres lois (gamma, Poisson), statistiques par colonne. Les vitesses n'ont pas été mesurées, l'assembleur seul a été lu.
70. **Écritures non temporelles et alignement** : noté le 2026-12-16 à la demande de l'auteur, pour plus tard. (a) Non temporel (`vmovntpd`) : évite de lire une ligne avant de l'écrire ; gain plafonné par le trafic à 1,5 (copie, stencil de Jacobi) ou 1,33 (triade), seulement pour un tableau plus grand que le cache, écrit sans être relu, avec assez de threads pour saturer la mémoire ; attendu surtout sur AMD EPYC, peu sur Intel depuis Ice Lake et sur ARM Neoverse (non mesuré). Essai sur l'IR : `!nontemporal` posé avant le vectoriseur l'empêche de vectoriser ; posé après, sur des écritures connues alignées, il donne des `vmovntpd` ; il faudrait donc une passe à nous (itérations scalaires jusqu'à l'alignement, marquage, `sfence` après la boucle) et un attribut explicite sur la boucle. À faire avant : une mesure en C avec threads (copie, triade, stencil) ; sous 20 % de gain sur le stencil, abandonner. (b) `vmovapd` : les `Array` sont déjà alignés sur 64 octets, seule l'information se perd à travers `&Array` et `View` ; la transmettre ne change que le nom de l'instruction, sans gain attendu : non retenu. (c) Compléter les colonnes d'un tableau 2D pour les aligner casserait la contiguïté : non retenu.
71. **`zdotc` faux dans OpenBLAS sur ARM** (2026-12-16) : OpenBLAS 0.3.26 (celui d'Ubuntu 24.04), sur un Neoverse-V3 qu'il prend pour `ARMV8SVE`, calcule mal `zdotc`, donc `zheev` et ce qui s'en sert (±2,236 pour des valeurs propres qui sont 1 et 3) ; un programme C sans Sverd donne la même chose, et les variantes `ARMV8`, `NEOVERSEN1`, `NEOVERSEV1` et `NEOVERSEN2` sont justes sur la même machine. Choix fait en route, à confirmer : `linalg` contrôle `cdotc` ou `zdotc` sur deux éléments avant chaque fonction complexe qui peut s'en servir, et s'arrête sur un panic qui dit quoi faire (OpenBLAS 0.3.28, ou `OPENBLAS_CORETYPE=NEOVERSEN1`). Les autres routines ne sont pas contrôlées. Cause : l'assembleur de `kernel/arm64/zdot_thunderx2t99.c` écrit `v16` à `v31` sans le déclarer, et GCC y garde un zéro qu'il relit (lu dans le binaire d'Ubuntu). Corrigé par OpenBLAS (PR 4761, version 0.3.28) ; Ubuntu 24.04 distribue encore la 0.3.26, c'est à elle que l'auteur le signale.
69. **Tuilage des nids (D92)** : décidé en route le 2026-12-15, à confirmer. L'auteur a dit de continuer M7 après l'étude (`docs/MLIR.md`), qui proposait la voie A ; elle est commencée derrière `-ftile`, éteinte par défaut. À trancher une fois des temps mesurés sur une vraie machine : (a) allumer à `-O3` ou laisser en option ; (b) les tailles de tuiles (256 par 64 éléments de 8 octets aujourd'hui, sans mesure ; `-ftile-size=<itérations>x<octets>` les change en attendant, et `bench/avx512/`, sur la branche `bench-ftile`, compare neuf tailles sur une autre machine) ; (c) un attribut du programme sur la boucle pour demander ou interdire le tuilage. Constat fait en route : avec des tuiles bornées par un `min`, LLVM refusait l'*unroll-and-jam* de D54 (son analyse de dépendances ne sait pas que deux tuiles n'ont aucun élément en commun) ; la boucle la plus interne a donc des tuiles de longueur fixe et un second nid pour le reste.
68. **Outils d'édition (M9)** : demandé par l'auteur le 2026-12-15 (autocomplétion, donc un serveur de langage pour Vim, Emacs et VS Code au moins, et coloration syntaxique). **Tranché le 2026-12-16 (D93)**, selon les propositions : (a) l'ordre, avant M7 (MLIR) et M8 ou après : maintenant, M7 attendant des mesures ; (b) le serveur dans ce dépôt, en C++ sur les bibliothèques du compilateur (proposé), ou à part ; (c) la grammaire de référence pour la coloration, Tree-sitter avec une grammaire TextMate dérivée pour VS Code (proposé), ou l'inverse.
67. **`linalg` (D91)** : décidé en route le 2026-12-15, confirmé par l'auteur le même jour. Choix faits seul : (a) les noms sont ceux de BLAS sans la lettre du type (`gemm`, `axpy`) pour BLAS, des noms parlants pour LAPACK (`solve`, `cholesky`, `eigh`, `svd`) ; (b) tout passe par des vues modifiables et écrase ses arguments comme LAPACK, seuls `matmul` et `matvec` allouent ; (c) panic pour des extents faux, `Result` pour ce qui dépend des valeurs ; (d) `dot` conjugue son premier vecteur (`dotc`), `dotu` non ; (e) `iamax` rend un indice à partir de 0, -1 pour un vecteur vide ; (f) pas de vecteur à pas. Un type d'un autre module peut écrire son `impl Blas` (le concept n'est pas scellé) : il fournit alors ses propres fonctions, sans passer par les routines.
66. **`from_raw_strides` (D90)** : décidé en route le 2026-12-15, confirmé par l'auteur le même jour. Le point 19 renvoyait à M6 la forme de `from_raw` avec strides. Retenu : une fonction à part plutôt que des arguments de plus à `from_raw` (dont le nombre d'arguments dit le rang), les strides en éléments comme `stride(d)` les rend, et seulement ceux que le layout garde. Pas de stride négatif (`incx < 0` de BLAS) : une vue n'en a pas.
65. **Complexes en bibliothèque (D89)** : décidé en route le 2026-12-15, confirmé par l'auteur le même jour. Les exemples (`examples/`) avaient besoin de complexes et le compilateur refusait `complex`. Retenu : pas de type du compilateur, un struct générique du prélude avec des opérateurs génériques (D64), ce qui donne la disposition de C99 sans rien de plus dans `Sema` ni `CodeGen`. Conséquences : `complex<i32>` est refusé par le `where` du struct ; la division est la formule directe, sans mise à l'échelle contre le débordement des carrés ; la multiplication ne traite pas les infinis comme l'annexe G de C ; pas de littéral imaginaire, `complex(re, im)` construit. Restent pour M6 : un complexe passé ou rendu par valeur à C (`import c` l'omet toujours) et à Fortran, et les fonctions (`exp`, `sqrt`, `arg`) faute d'`atan2` parmi les fonctions `Math`. Deux règles ont suivi : dans la bibliothèque une fonction `Math` (`sqrt`) est celle du langage quoi que le programme déclare sous ce nom, et les opérateurs de la bibliothèque qui ne peuvent pas viser les opérandes ne sont pas candidats (D86 étendu aux opérateurs), pour garder « operator '+' is not defined for ... ».
64. **Emprunter un temporaire, ou passer une `String` pour un `str`** : **tranché le 2026-12-15 sur délégation de l'auteur (« fais au mieux ») : (a), D88.** Un temporaire emprunté en lecture (`&make()`, `&2.5`, receveur `make().get()`, `Path::join(d, n).as_str()`) est rangé dans une variable devant l'instruction et vit jusqu'à la fin du bloc, pas de l'instruction : c'est une variable ordinaire pour les garde-fous de §3.4, donc `let s = name().as_str();` est valide et `return name().as_str();` refusé, sans règle nouvelle. Il passe par la mécanique des `try` (ordre d'évaluation gardé, opérande de `&&`, `||`, `?:` fait seulement s'il est évalué, condition de `while` refaite à chaque tour). `&mut` d'un temporaire reste refusé : ce qu'on y écrirait serait perdu. Refusé pour l'instant (« is not supported yet ») : dans une expression de tableaux, dans la borne d'un indice interne de `for`, dans une constante. (b) est écartée : le langage n'a aucune conversion implicite, et (a) suffit. Les surcharges par valeur de M5b restent (`println($"...")` en a besoin) ; `println(name)` consomme donc toujours `name`, et s'écrit `println(&name)` pour la garder. Limites connues : le message d'une fuite nomme la variable `temporary` ; un temporaire emprunté dans la condition d'un `if` vit jusqu'à la fin du bloc autour ; `mk().len()` sur un tableau temporaire et `mk().view()` restent refusés par leurs propres règles.
63. **Chemins de modules (D87)** : décidé en route le 2026-12-15, **confirmé le même jour sur délégation de l'auteur (« fais au mieux ») : D87 est DÉCIDÉ**, `IoError` dans le prélude compris. Le plan de M5b nomme `io::raw` ; le parseur refusait tout chemin. Retenu : le chemin est un répertoire, le nom du module son dernier composant. Écarté pour l'instant : une vraie hiérarchie (`io::raw::open`, deux modules `raw` dans deux répertoires), qui touche le mangling, les interfaces et `--build-dir`. Même point : `IoError` et `IoErrorKind` sont dans le prélude, pas dans `io::raw`, pour qu'un programme qui n'importe que `io` puisse les nommer (un import n'est pas transitif).
62. **Noms pris par la bibliothèque (D86)** : décidé en route le 2026-12-15, **confirmé le même jour sur délégation de l'auteur (« fais au mieux ») : D86 est DÉCIDÉ**. Le prélude déclare maintenant `List`, `Unit`, `String` et des fonctions aux noms courants (`len`, `get`, `push`, `set`, `clone`, `find`...) : sans règle, quinze tests existants ne compilaient plus (redéfinition, appel ambigu, message changé). Retenu : le programme passe devant (D86), sauf pour `str` et `String`. Autre voie écartée : mettre `List` et `String` dans un module à importer, ce qui demandait `import` pour écrire une chaîne.
61. **Bibliothèque IO (M5b)** : **tranché le 2026-12-15**, six questions posées à l'auteur. (1) Chaînes : `String` et `str` en UTF-8 garanti (D81), plutôt que des octets sans garantie. (2) Formatage : chaînes interpolées `$"..."` (D83), plutôt qu'un `format("{}", a)` connu du compilateur. (3) `println` panique si l'écriture échoue. (4) `for` sur un itérateur dans ce jalon (D84). (5) API portable, pas seulement POSIX. (6) Jalon nommé M5b, avant M6. Choisi en l'écrivant, à confirmer : `p.read()` et `p.write(v)` (D80), sans lesquels un conteneur ne s'écrit pas en Sverd ; le littéral reste un `*u8` devant C (D82) ; `for` cherche `next` comme un appel et non par le concept, parce qu'un type qui emprunte ne satisfait aucun concept (D29) ; `Unit` pour un `Result` sans valeur, `void` n'étant pas un argument de type.
60. **Un seul ordre d'évaluation pour l'affectation, et core dump** : **tranché le 2026-12-15**. (1) `a[i()] = f()` évaluait `f()` d'abord, `a[i()] += f()` et une affectation de tableaux le membre gauche d'abord (et l'interpréteur des constantes la valeur d'abord dans tous les cas) : il faut un seul ordre. Retenu, celui de D39 : la valeur, puis le membre gauche, partout. (2) Un panic ne laisse pas de core dump ; `-fcore-dump` en demande un. L'auteur a confirmé le sens (la valeur d'abord) : D39 est DÉCIDÉ. Confirmé aussi : le bras `_` de `match R` reste obligatoire, même quand les littéraux couvrent les rangs 1 à 7.
58. **Fin du §3.6** : **tranché le 2026-12-14**, quatre questions posées à l'auteur. (1) `sum`, `product`, `minval`, `maxval` sous les noms de Fortran (D73), plutôt que `sum` et `product` seuls ou rien. (2) Instruction `where` : le masque est un tableau ou une vue de `bool` déjà nommé (D75), plutôt qu'une expression quelconque évaluée dans un temporaire caché, ou pas de `where`. (3) Fonctions élément par élément de l'utilisateur : par l'attribut `[[elemental]]` (D74), plutôt que toute fonction `[[pure]]`. (4) Éléments move-only dans une affectation de tableaux : jamais, une affectation de tableaux copie. Détails de D73 choisis en l'écrivant : la valeur pour aucun élément est le neutre (`0`, `1`, `+inf` ou le plus grand entier pour `minval`, l'inverse pour `maxval`), comme pour `reduce` ; éléments numériques du langage seulement, un paramètre de type étant « not supported yet ».
57. **Masques et réductions** : **tranché le 2026-12-14** (D72). Affectation masquée, parmi trois options : (A, retenue) le ternaire élément par élément, sans syntaxe nouvelle ; (B) A plus une instruction `where ... { } else { }`, à reprendre si un cas réel la demande ; (C) l'indexation par un masque (`x[m] = ...`), écartée. Réductions, parmi trois : (A, retenue) `any`, `all`, `count` ; (B) A plus `sum`, `product`, `minval`, `maxval`, à reprendre de même ; (C) rien. Détails choisis en l'écrivant : un `?:` n'est élément par élément que si sa condition contient un tableau (sinon c'est le choix ordinaire, fait une fois, y compris entre deux vues) ; les tableaux comparés ou dans une condition sont de tout type d'élément ; la boucle d'une réduction est à l'endroit de l'appel, qui est admis partout (d'abord faite devant l'instruction, avec les limites de place de `try` ; levées le même jour par une expression du HIR qui porte ses instructions).
56. **Expression de tableaux hors affectation** : **tranché le 2026-12-14** (D71), parmi trois options : (A) partout comme Fortran, avec un temporaire caché en argument d'appel ; (B, retenue) seulement là où le résultat a un nom, `let` et `return` ; (C) rien d'implicite (`like` puis une affectation). Les comparaisons élément par élément (`a < b`, tableau de `bool`) sont remises à un tour à part, avec l'affectation masquée et `any` / `all` / `count`. Détails choisis en l'écrivant : les opérandes tableaux ont le même rang mais chacun son type d'élément (le type du résultat est celui que l'expression donne par élément) ; un opérande tableau est nommé, pas le résultat d'un appel ; un opérateur que le programme définit sur des tableaux ou des vues garde son sens, et l'expression n'est alors pas élément par élément ; `%` est ajouté aux opérateurs élément par élément avec ceux sur les bits.
55. **Créer un `Array<T, R>` de rang paramètre** : **tranché le 2026-12-14** (D70), parmi trois options : (A, retenue) `Array::<T, R>::like(v)`, les extents d'un tableau ou d'une vue de même rang ; (B) `new` avec un tableau d'extents `[R]isize` et `v.extents()`, écartée comme l'indexation par `[R]isize` du point 53 ; (C) ne rien ajouter. Détails choisis en l'écrivant : l'élément de `v` est quelconque (`Array::<i32, R>::like(v)` pour un `View<f64, R>`), `like` existe aussi pour un rang connu, `v` est nommé (pas un tableau temporaire), les éléments sont ceux de `new`.
54. **`for x in v`** : **tranché le 2026-12-14** (D69). La boucle sur les éléments était dans l'option A du point 53 ; ses détails, proposés puis acceptés par l'auteur : (a) `x` est une copie de l'élément, immuable (on écrit par une affectation de tableaux) ; (b) ordre du stockage, premier indice le plus rapide ; (c) seulement sur un `Array` ou une `View`, pas sur `[N]T` ; (d) une seule variable, pas de forme `for x in v, y in w` ; (e) `break` y est refusé pour l'instant (« not supported yet » : il ne sortirait que d'une dimension), `continue` et `return` sont permis.
53. **`View<T, R>` générique sur le rang** : **tranché le 2026-12-14** (D68), parmi quatre options : (A, retenue) rang opaque, opérations en bloc seulement ; (B) A plus l'indexation par un tableau d'indices `[R]isize`, écartée pour l'instant (seule à risquer la vectorisation, à reprendre avec un cas réel) ; (C) surcharge par rang, écartée ; (D) `match` sur le rang, comme `select rank` de Fortran 2018, d'abord remis à plus tard, **fait le 2026-12-14** (D79, point 59). Sous-questions tranchées : `Array<T, R>` aussi, disposition fixée par la signature, rang hors de 1 à 7 refusé à l'instance.
52. **Concept à plusieurs paramètres** : **tranché le 2026-12-14** (D67), parmi trois options : (A, retenue) un type principal, les autres paramètres en entrée, comme `Mul<Rhs>` de Rust ; (B) paramètres symétriques, `where Mul<M, V>`, écartée (nouvelle forme de `where`, cohérence à inventer, types associés sans porteur) ; (C) s'en tenir aux opérateurs génériques et à la contrainte `fn(...)`, écartée. Sous-questions tranchées : pas de valeur par défaut (`Rhs = T`), une valeur peut être un argument (`Sized<T, N: isize>`), la satisfaction structurelle reste quand le concept n'a pas de type associé.
51. **Appel d'une exigence sur un type connu** (D66, le 2026-12-14, demandé par l'auteur comme levée de deux limites ; le plan disait que les fonctions d'un `impl` de concept « ne s'appellent qu'à travers le concept ») : **tranché le 2026-12-14** (D66 DÉCIDÉ), les cinq choix confirmés par l'auteur : (a) par le nom, seuls comptent les types qui satisfont le concept par un `impl` (une fonction libre témoin s'appelle déjà elle-même) ; (b) une fonction du programme de même nom et de même signature passe avant, sans ambiguïté ; (c) `X::nom(...)` ne regarde les concepts que si aucun `impl` de `X` n'a une fonction de ce nom ; (d) deux concepts qui donnent la même exigence au même type sont une ambiguïté à l'appel ; (e) le type est déduit des arguments dont le type ne dépend pas d'un type attendu (variable, champ, élément, derrière `&` ou `*`), de tous quand aucune fonction ne porte le nom.
50. **`Numeric` et `Zero` du prélude et les `const fn` génériques** (le 2026-12-14, conséquence de D65) : **tranché le 2026-12-14 : (c), des concepts jumeaux, `ConstZero` et `ConstNumeric`.** Question posée : leurs exigences (`operator+`, `operator*`, `zero`) ne sont pas déclarées `const fn`, donc `const fn twice<T>(x: T) -> T where T: Numeric { return x + x; }` est refusé, et il faut un concept à soi aux exigences `const fn`. Les déclarer `const fn` dans le prélude obligerait tout type du programme qui satisfait `Numeric` à avoir des opérateurs `const fn`, donc sans tas ni `unsafe`. (a) laisser ainsi *(état actuel)* ; (b) `const fn` dans `Numeric` et `Zero` ; (c) des concepts jumeaux dans le prélude (`ConstNumeric`).
49. **`const fn` générique** (D65) : **tranché le 2026-12-14 : l'exigence se déclare dans le concept.** `concept Add2<T> { const fn add(a: T, b: T) -> T; }` ; une `const fn` générique n'appelle que des exigences `const fn`, et le témoin d'une telle exigence est une `const fn` (ou un opérateur du langage), contrôlé à l'`impl` ou à la satisfaction structurelle. Une `const fn` peut témoigner d'une exigence ordinaire. Écarté : le contrôle à l'évaluation seulement, mis en œuvre d'abord le même jour. Les conditions de `where` qui appellent une `const fn` générique (`bytes::<T>() >= 8`) restent comme décrit en §3.10.
48. **Opérateur générique** (D64, le 2026-12-13) : **tranché le 2026-12-14 : oui aux quatre (D64 devient DÉCIDÉ).** Choix faits sans l'auteur : (a) un opérateur non générique qui convient passe avant tout générique, comme pour un appel ; (b) entre deux opérateurs génériques qui conviennent, c'est une ambiguïté : la règle « le plus contraint l'emporte » des appels (§3.7) n'est pas appliquée aux opérateurs ; (c) la clause `where` d'un opérateur générique n'a pas de contrainte `fn(...)` (refusé, « not supported yet ») ; depuis le 2026-12-14 elle peut porter des conditions sur des valeurs (`where N > 1`), calculées pour les opérandes comme à un appel, et un paramètre qui n'est dans le type d'aucun opérande est refusé à la déclaration ; (d) une exigence `operator` générique dans un concept reste refusée. Les ajouts du 2026-12-14 sont confirmés par l'auteur le même jour.
47. **Destructeur d'un struct générique** (D63, le 2026-12-13) : **tranché le 2026-12-14 : oui aux trois (D63 devient DÉCIDÉ).** Choix faits sans l'auteur : (a) il s'écrit en fonction libre générique, `fn drop<T>(x: &mut Box<T>)`, comme le destructeur d'un struct ordinaire, et non dans l'`impl<T> Box<T>` ; (b) il vaut pour toutes les instances : pas de destructeur d'une instance seule, donc pas de spécialisation ; (c) sa clause `where` ne demande rien que celle du struct ne demande (concepts et `Copy` ; un `fn(...)` y est refusé) ; depuis le 2026-12-14, une condition sur une valeur y est permise si c'est, aux noms des paramètres près, une condition du struct, et le corps du destructeur compte sur celles du struct même sans les redire. Les ajouts du 2026-12-14 sont confirmés par l'auteur le même jour.
46. **Receveur emprunté par `x.f(...)`** (D62, le 2026-12-13) : **tranché le 2026-12-14 : oui aux quatre (D62 devient DÉCIDÉ).** Choix fait sans l'auteur, alors que le plan disait `x.f(y)` « strictement équivalent » à `f(x, y)` : (a) le receveur seul est emprunté, et seulement quand c'est une place ; (b) l'appel par valeur passe d'abord : avec `fn take(c: C)` et `fn take(c: &C)`, `c.take()` déplace `c` ; (c) entre `&` et `&mut`, `&` est pris dès qu'une fonction qui convient le demande ; (d) rien ne change pour `f(x)`, ni pour un receveur qui est déjà une référence (`r.set(1)` avec `r: &V` reste refusé pour un `&mut V`).
45. **Satisfaction structurelle par une fonction générique** (D61, le 2026-12-13) : choix faits sans l'auteur, à confirmer : (a) une fonction générique compte pour une exigence quand sa signature est exactement celle demandée pour certains arguments, qui satisfont ses contraintes (`Copy`, concepts ; une fonction à condition sur une valeur ou à `where F: fn(...)` ne compte pas) ; (b) une fonction non générique de signature exacte passe avant ; deux fonctions génériques qui conviennent sont une ambiguïté, qu'un `impl` lève ; (c) dans un générique, `Pair<U>` satisfait le concept d'après les contraintes de `U`, et chaque instance cherche ses témoins quand elle est faite : elle peut alors prendre une fonction non générique plus précise que celle que la définition avait vue (le choix n'est pas figé à la définition, contrairement à la surcharge) ; (d) un `impl` générique du struct, s'il existe, décide seul.
44. **Exigence générique** (D60, le 2026-12-13) : **tranché le 2026-12-14 : oui, (e) compris (D60 devient DÉCIDÉ).** Choix faits sans l'auteur : (a) une exigence peut avoir ses propres paramètres de type et de valeur, sans `where` ni contrainte ; (b) elle est satisfaite par une fonction générique qui a autant de paramètres, des mêmes sortes, dans le même ordre, et la même signature au nom des paramètres près, sans contrainte elle non plus ; (c) cela vaut pour la satisfaction structurelle comme pour un `impl` ; (d) pas d'opérateur générique. Ajouté le 2026-12-14 : (e) la clause `where` d'une exigence contraint ses paramètres propres par des concepts ou `Copy` ; le témoin demande la même chose ou moins (comparaison sur la fermeture des concepts requis), un témoin qui demande plus est refusé dans un `impl` et ignoré structurellement.
43. **`impl<T> C<T> for T`** (D59, le 2026-12-13) : choix faits sans l'auteur, à confirmer : (a) pas de spécialisation : un tel `impl` est le seul de son concept, tout autre (d'un type, d'un struct générique, un second pour tout type) est refusé ; (b) il décide seul : un type dont la clause `where` ne tient pas ne satisfait pas le concept, même s'il a les fonctions (pas de repli sur la satisfaction structurelle) ; (c) il donne toutes les exigences, comme tout `impl` générique ; (d) il appartient au module du concept ; (e) sa clause ne peut pas demander son propre concept, et deux tels `impl` qui se demandent l'un l'autre ne sont satisfaits par aucun type ; (f) dans un générique, `U: Numeric` suffit pour appeler ce qui demande `U: C`, mais les fonctions de `C` elles-mêmes ne s'appellent que là où `U: C` est écrit.
42. **Début de `core`** (D57 et D58, le 2026-12-13, pour que les noyaux de `bench/kernels` compilent tels quels) : choix faits sans l'auteur, à confirmer : (a) `Numeric` exige `Copy`, `Zero`, `+` et `*`, avec `zero()` dans un concept `Zero` à part (le §3.9 montrait `zero()` dans `Numeric` même) ; pas de `-`, `/` ni `one()` ; (b) `Zero` a un `impl` pour les douze types numériques, pas pour `bool` ; (c) un programme peut redéclarer `Zero` ou `Numeric` (beaucoup de programmes existants le font) : son concept prend le nom dans son module, celui du prélude reste celui du prélude, alors que `Option`, `Result`, `Copy` et `Clone` ne se redéclarent pas ; (d) `p.offset(n)` a la sémantique `inbounds` de C (sortir de l'objet est indéfini), sans contrôle debug, et le nom `offset` sur un pointeur est pris par le langage ; pas encore de `add`, `sub`, différence de pointeurs ni comparaison d'ordre.
41. **`extern "fortran"`** (D55 et D56, morceau 1 de M6, le 2026-12-13) : choix faits sans l'auteur, à confirmer : (a) un paramètre `*u8` est toujours un `CHARACTER` avec longueur cachée (un tableau d'`INTEGER(1)` s'écrirait `*i8`) ; (b) seul un littéral chaîne y est admis tant qu'aucun type ne porte une longueur ; (c) un scalaire par valeur dans la déclaration est une erreur plutôt qu'un passage par référence implicite d'un temporaire ; (d) `-l`, `-L` et les objets nommés vont à l'éditeur de liens. Pour le morceau 2 (D56), j'ai pris les méthodes `as_ptr`, `as_mut_ptr` et `stride` plutôt qu'un paramètre `View` que le compilateur éclaterait dans la déclaration Fortran (les routines BLAS rangent dimensions et `lda` dans leur propre ordre) ; `as_ptr` ne demande pas `unsafe`. Reste à décider avec l'auteur : où vit `linalg` et comment il est livré. **Tranché le 2026-12-13 : oui aux choix (a) à (d) et aux méthodes de D56 ; pas encore de `linalg`.**
40. **Unroll-and-jam** (D54, mis en œuvre le 2026-12-13) : choix faits sans l'auteur, à confirmer, et sans mesure de temps (seul l'assembleur a été lu) : (a) allumé par défaut à `-O3`, comme gfortran ; (b) facteur 2 partout ; (c) seulement quand un élément écrit ne dépend pas de la boucle externe ; (d) l'analyse de dépendances de LLVM est réglée pour croire les indices dans leurs extents, ce qui restreint les indices admis à ceux dont le langage le garantit. **Tranché le 2026-12-13 : oui aux quatre.** La mesure de temps reste à faire.
39. **`sizeof` et `is_copy`** (D53, mis en œuvre le 2026-12-13) : le plan ne les montrait que dans un `where`. Choix faits sans l'auteur, à confirmer : (a) ce sont des expressions constantes ordinaires, utilisables partout (`sizeof(P)` dans un `malloc`) ; (b) `sizeof` et `is_copy` deviennent des noms que le parseur reconnaît devant `(` et `<`, une fonction du programme ne peut plus s'appeler ainsi ; (c) `sizeof` rend un `isize`, pas un `usize`, comme les extents ; (d) pas d'`alignof`, que le plan ne nomme pas. **Tranché le 2026-12-13 : oui aux quatre.**
38. **`impl` générique d'un concept** (D52) : **tranché le 2026-12-13 : oui aux trois choix.** Ils étaient : (a) Un `impl` générique vaut pour **toutes** les instances d'un struct (`impl<T> C<Pair<T>> for Pair<T>`) ; une forme partielle (`Duo<T, f64>`) est refusée pour l'instant, et un `impl` particulier (`impl C<Pair<f64>> for Pair<f64>`) à côté du générique est une erreur : pas de spécialisation. (b) Il donne lui-même chaque exigence du concept, rien n'étant cherché structurellement pour un type qui dépend d'un paramètre. (c) `where` sur un `impl` (de concept ou de struct) vaut pour chacune de ses fonctions ; seules les contraintes y sont admises, une condition sur une valeur s'écrit sur la fonction. Ajouté et confirmé le 2026-12-14 : le motif d'un `impl` générique peut aussi être un tableau ou un pointeur (`[N]T`, `[3]T`, `*T`, `*mut T`) ou en contenir (`Duo<T, [2]T>`), avec les mêmes règles de non-recouvrement.
37. **`where` sur un struct** (D51) : **tranché le 2026-12-13 : oui aux deux choix.** (a) Un générique qui nomme `Num<U>` doit énoncer `U: Numeric` lui-même, comme en Rust, plutôt que de le recevoir du type nommé : c'est ce que demande la vérification à la définition, au prix d'une répétition dans les signatures. (b) Les fonctions de l'`impl` du struct reçoivent sa clause sans la récrire, puisque `where` sur un `impl` n'existe pas : l'autre choix était de l'exiger sur chaque fonction.
36. **Réduction `min`/`max` flottante à côté d'une autre réduction** : **tranché le 2026-12-15 : (a), ne rien changer et attendre LLVM.** `reduce(+: s) reduce(min: lo) for` n'est pas vectorisé, alors que chaque réduction seule l'est, et `min` avec `max` aussi. Cause : LLVM 23 vectorise `llvm.minnum` sans `nnan` en sortant de la boucle vectorielle au premier NaN, ce qu'il ne sait faire que si toutes les réductions de la boucle sont de cette sorte. Mesuré en remplaçant l'intrinsèque dans l'IR : avec `llvm.minimum` (un NaN se propage au lieu d'être ignoré) la boucle à trois réductions est vectorisée, trois instructions par vecteur pour le minimum (`vminpd`, `vcmpunordpd`, fusion masquée) ; avec `nnan` (un NaN devient indéfini), une seule. (a) ne rien changer, et attendre LLVM ; (b) `llvm.minimum` dans la mise à jour d'un `reduce` seulement, ce que §3.11 permet (« résultat non spécifié en présence d'un NaN ») mais qui revient sur le point 7 ; (c) `nnan`. Les entiers ne sont pas concernés. Repère : sur `Basic_REDUCE_STRUCT` de RAJAPerf, gfortran fait ces minimums en une instruction par vecteur (`MIN` de Fortran ne dit rien d'un NaN) ; flang et clang restent scalaires comme `sverdc` (`bench/rajaperf/ASM.md`).
35. **`continue` dans un `parallel for`** (il faisait planter l'extraction de la région sous `-fthreads`) : **tranché le 2026-12-12 : refusé, comme `break`, dans un `parallel for` et dans un `reduce(...) for`** (D50).

---

## 14. Références utiles

- **LLVM** : *Kaleidoscope tutorial* (front-end minimal), *LLVM Language Reference* (attributs `noalias`, `memory`, `allockind`, `willreturn`, `mustprogress`, métadonnées de boucle `llvm.loop.*`, flags fast-math), `PassBuilder`, `TargetLibraryInfo` (bibliothèques vectorielles), `OpenMPIRBuilder`.
- **Clang** : `CodeGen/` (ABIInfo, TargetInfo), `Sema/` (surcharge, templates), `Frontend/` (`CompilerInstance`, pour `import c` et les thunks).
- **Fortran** : normes 2018 et 2023 (`DO CONCURRENT` et ses localités, affectation de tableaux, `PURE` et `ELEMENTAL`, aliasing des arguments muets, expressions conditionnelles) ; conventions BLAS/LAPACK (`lda`).
- **Flang** : FIR/HLFIR, gestion des descripteurs, conventions d'ABI Fortran.
- **MLIR** : dialectes `affine`, `linalg`, `scf`, `memref` ; tutoriel *Toy*.
- **Autres langages** : Swift (witness tables, ClangImporter), Rust (move, `noalias`, cohérence et règle de l'orphelin, MIR, historique des bugs LLVM), Zig (`@cImport`, `comptime`, overflow), C# (génériques avec contraintes `where`), C++20 (concepts, subsomption), Carbon (génériques vérifiés, conformité nominale), Go (génériques à contraintes structurelles), Hylo (sémantique de valeur mutable, projections), Chapel, Julia, Mojo, Futhark, SaC, OxCaml, Kokkos (views, layouts, `subview`).
- **Outils** : `lit`, `FileCheck`, `opt -pass-remarks`, Compiler Explorer pour inspecter l'IR de référence.

---

*Fin du document. Prochaines actions recommandées : exécuter M-1 (expérience oracle), puis démarrer M0.*
