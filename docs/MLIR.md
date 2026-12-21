# Étude M7 : tuilage, échange et fusion des nids de boucles

Étude demandée par le plan (§9, M7 ; §13, point 14). Elle propose, elle ne tranche pas : le choix est à l'auteur. Aucun temps n'a été mesuré pour elle (la machine de développement ne s'y prête pas) ; les chiffres cités sont ceux de M-1 (`bench/ANALYSE.md`).

## Ce qu'il y a à gagner

Critère C de M-1 : écrit à la main, `dgemm` avec tuilage, empaquetage et blocage en registres va 2,5 à 2,7 fois plus vite que l'IR oracle ; le stencil avec décalage temporel 2,1 fois plus vite hors cache. Depuis, l'*unroll-and-jam* (D54) a pris la part du blocage en registres. Restent le tuilage (cache), l'échange, la fusion, et pour le stencil le décalage temporel.

## Trois voies

**A. Transformer dans le HIR.** Une passe de Sverd sur les nids de `hir::ForStmt`, avant CodeGen.
- La légalité est souvent déjà acquise sans analyse de dépendances : un `parallel for` affirme que ses itérations s'exécutent dans n'importe quel ordre (D20), donc tuiler ou échanger son nid est légal par définition ; de même le nid d'une affectation de tableaux (§3.6), dont `planArrayAssign` a déjà choisi le parcours. Pour un `for` ordinaire, `JamScan` (D54) fait déjà l'analyse d'un cas restreint.
- CodeGen reste seul à émettre : `noalias`, TBAA, groupes d'accès, contrôles debug, informations de debug et threads sont conservés tels quels.
- Pas de dépendance nouvelle. Coût : la passe et son modèle de coût (tailles de tuiles, quand tuiler).
- Limite : pas de fusion générale ni de décalage temporel, qui demandent une vraie analyse de dépendances.

**B. Passer par MLIR** (dialecte `affine`, ou `linalg` pour les expressions de tableaux), pour les nids affines seulement, puis redescendre en LLVM IR.
- Apporte l'analyse de dépendances, le tuilage, l'échange, la fusion ; le décalage temporel n'y est pas fourni tout fait.
- Coût : `libMLIR` à lier (paquets `libmlir-23-dev`, `mlir-23-tools`, absents de la machine et de la CI aujourd'hui), un second lowering du HIR pour un sous-ensemble du langage, et tout ce que CodeGen attache à l'IR à reconstruire de l'autre côté (non-recouvrement, contrôles debug, threads, debug).
- Essai fait pour cette étude : un `dgemm` écrit à la main en `affine`, tuilé par `mlir-opt --affine-loop-tile` (tuiles de 32), abaissé par les passes standard puis optimisé par `opt -O3` pour znver4, sort **sans une instruction vectorielle**, y compris avec `noalias` ajouté à la main sur les pointeurs (« the cost-model indicates that vectorization is not beneficial »). La cause exacte n'a pas été cherchée ; l'essai montre seulement que le chemin ne donne rien de bon sans travail sur le lowering. Par comparaison, le même nid émis par `sverdc` est vectorisé.
- Les `memref` sont en ordre ligne ; les tableaux de Sverd sont en ordre colonne (D-Fortran) : les indices sont à renverser à la frontière.

**C. Polly**, dans le pipeline LLVM. Mesuré en M-1 : ×2 sur `dgemm` hors cache, mais le stencil ralenti d'un facteur 2,5. Pas de contrôle sur ses choix. Écarté.

## Proposition

1. Voie A d'abord : tuilage et échange des nids parfaits d'un `parallel for` et d'une affectation de tableaux, à `-O3`, avec une option pour l'éteindre, comme D54. Vérification en lisant l'assembleur et l'IR ; les temps sur une vraie machine, par l'auteur ou la CI.
2. Garder B pour le jour où la fusion ou le décalage temporel du stencil sont voulus, et ne l'ouvrir qu'avec un essai qui donne du code vectorisé.

## À trancher par l'auteur

- A, B, ou rien pour l'instant.
- Si A : tuilage décidé par le compilateur seul (modèle de coût, extents souvent inconnus à la compilation), ou aussi demandé par le programme (un attribut sur la boucle, à la manière de `reduce`).

## Suite (2026-12-15) : la voie A est commencée

L'auteur ayant dit de continuer M7, la voie A est commencée derrière `-ftile` (D92, `lib/HIR/Tile.cpp`), éteinte par défaut.

- Ce qui est tuilé : un nid parfait d'au moins trois boucles (sous la boucle partagée d'un `parallel for` avec `-fthreads`), à pas 1, aux bornes calculables avant le nid, dont le corps ne fait que calculer sur des éléments sans contrôle debug, et qui lit un bloc d'au moins deux dimensions dont aucun indice n'est la variable de la première boucle. Les boucles de ce bloc sont coupées : 64 itérations, et pour la plus interne 2048 octets d'éléments.
- Légalité : deux itérations ne changent d'ordre que si elles sont dans deux tuiles d'une boucle tuilée `t` et diffèrent par une boucle `f` avant elle. Elles touchent le même élément écrit seulement si elles ont les mêmes valeurs de la clé du tableau (les variables qui indicent tous ses accès, avec le même décalage). Donc : aucun tableau écrit n'a `t` et `f` toutes deux hors de sa clé. Un produit de matrices passe (`c[i, j]`, clé `i` et `j`) ; `c[i, j] = c[i - 1, j] + ...` est refusé (pas de clé en `i`).
- Vérifié : résultats identiques au bit près avec et sans l'option (`test/exec/tile.sverd`), boucle interne toujours vectorisée (FMA sur `zmm` pour znver4).
- *Unroll-and-jam* (D54) dans les tuiles : avec une tuile bornée par `min(tuile + 256, fin)`, LLVM refusait de fondre deux passes de la boucle autour, parce que son analyse de dépendances ne sait pas que deux tuiles n'ont aucun élément en commun quand leur longueur n'est pas une constante (vérifié : avec une longueur constante il le fait). La boucle la plus interne a donc des tuiles de longueur fixe, et un second nid, sur le même corps, fait ce qui reste après la dernière tuile entière. À l'assembleur (znver4), les deux nids ont alors les deux passes fondues, comme le nid non tuilé. Une boucle interne à borne inclusive garde la forme à `min`, sans fusion.
- Non mesuré : le gain hors cache, les tailles de tuiles. Pas d'empaquetage : les colonnes du bloc de `a` restent à leur place.

## Suite (2026-12-21) : l'échange

L'échange des boucles d'un `parallel for` est fait (D106, `lib/HIR/Interchange.cpp`), allumé à `-O3`. Dans un nid parfait sans `reduce`, chaque variable va avec la dimension qu'elle indice le plus souvent, et les boucles sont triées de la dernière dimension, dehors, à la première, dedans. La légalité vient de D20, sans analyse de dépendances. Vérifié : même résultat au bit près à `-O0`, à `-O3` avec et sans l'échange, et avec `-fthreads` (`test/exec/interchange.sverd`) ; à l'IR, `c[i, j] = a[i, j] + b[i, j]` écrit dans l'ordre de C n'a plus de version de la boucle choisie sur le pas des colonnes (`test/codegen/interchange.sverd`). L'échange passe avant le tuilage, qui voit donc le nid dans le bon ordre.

