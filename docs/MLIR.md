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
- Essai fait pour cette étude : un `dgemm` écrit à la main en `affine`, tuilé par `mlir-opt --affine-loop-tile` (tuiles de 32), abaissé par les passes standard puis optimisé par `opt -O3` pour znver4, sort **sans une instruction vectorielle**, y compris avec `noalias` ajouté à la main sur les pointeurs (« the cost-model indicates that vectorization is not beneficial »). La cause exacte n'a pas été cherchée ; l'essai montre seulement que le chemin ne donne rien de bon sans travail sur le lowering. Par comparaison, le même nid émis par `sverdc` est vectorisé. **Corrigé le 2026-12-21** (voir la dernière section) : la cause était l'essai, pas MLIR. Le module que donne `mlir-translate` n'a pas de `target triple`, et `-mcpu` est alors sans effet : le modèle de coût ne voyait aucun registre vectoriel.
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

## Suite (2026-12-21) : MLIR essayé de nouveau, et la fusion dans le HIR

L'auteur a installé `libmlir-23-dev` et `mlir-23-tools` (MLIR 23.1.8) sur la machine de développement, un Zen 3 (AVX2), et demandé un nouvel essai : ce qui manquerait pour intégrer MLIR, et si le chemin donne du code vectorisé. Les sources de l'essai ne sont pas dans le dépôt ; tout ce qui suit se lit à l'IR et à l'assembleur, rien n'a été chronométré.

- **Vectorisation** : avec `target triple` dans le module, le `dgemm` en `affine` abaissé par les passes standard est vectorisé (4 doubles, entrelacé par 4), même sans `noalias` (LLVM vérifie alors le non-recouvrement à l'exécution). Le premier essai s'était trompé de cause.
- **`noalias`** : `convert-func-to-llvm` ne le reporte pas d'un `memref` en argument (`{llvm.noalias}`) sur les pointeurs du descripteur. Une intégration écrirait elle-même la fonction LLVM et ses attributs, comme le fait CodeGen. `fastmath<contract>` passe.
- ***Unroll-and-jam*** : la passe `affine-loop-unroll-jam` ne vise que la boucle la plus extérieure, et ne change rien au `dgemm`, sans message. Appliquée à la boucle `k` par le dialecte `transform` (`transform.loop.unroll_and_jam`), elle donne la boucle interne de `sverdc` (D54) : deux FMA par lecture et écriture de `c`. Une intégration choisirait la boucle elle-même, comme `JamScan`.
- **Tuilage** : `affine-loop-tile` (64 × 64 × 256) garde la boucle interne vectorisée. Gain non mesuré.
- **Fusion** (`affine-loop-fusion`) : `t = a + b; c = t * d`, où le second nid lit `t` au même indice, est fusionné et `t` remplacé par un scalaire, mais avec des extents dynamiques (le cas de Sverd) seulement en mode `maximal`, qui court-circuite le modèle de coût. Deux nids dont le second lit un voisinage (`t[i - 1] + t[i] + t[i + 1]`) ne sont fusionnés dans aucun mode, même en tolérant dix fois plus de calcul. MLIR ne fait donc pas la fusion qui manquait au HIR, celle des stencils.
- **Coût** : `libMLIR.so` pèse 117 Mo (`libLLVM.so` 154 Mo) ; en statique, comme dans les archives publiées (`SVERD_STATIC_LLVM`), 439 bibliothèques et 431 Mo à lier ; `sverdc` fait 2,3 Mo. S'y ajoute le suivi de l'API C++, qui change d'une version à l'autre.

Conclusion : rien qui justifie MLIR aujourd'hui. Le cas que MLIR sait fusionner, deux nids qui touchent un élément au même indice, est fait dans le HIR (D109, `lib/HIR/Fuse.cpp`), allumé à `-O3` :

- deux nids parfaits consécutifs, de même profondeur et de mêmes pas, n'ayant entre eux que des déclarations de vues, d'extents et de tableaux neufs, dans le même bloc ou les blocs qui suivent ;
- tout élément écrit par l'un et touché par l'autre l'est par les deux aux mêmes indices, les variables des boucles une fois chacune au même rang, dans un tableau d'origine connue : un paramètre (D10) ou un `Array` fait dans la fonction, par des vues entières ; une section ou une vue d'autre origine laisse les nids à part ;
- les bornes qui ne s'écrivent pas pareil sont comparées à l'exécution, les deux nids d'origine tournant si elles diffèrent.

Vérifié : résultats identiques au bit près à `-O0`, à `-O3` avec et sans la fusion, et avec `-fthreads` (`test/exec/fuse.sverd`) ; à l'assembleur, le nid fusionné de `let t = a + b; c = t * d;` est vectorisé et prend `t` dans le registre où il vient d'être calculé.

Les stencils, que MLIR ne fusionne pas, l'ont été ensuite à la demande de l'auteur : le second nid lit les voisins de ce que le premier écrit (`t[i - 1] + t[i + 1]`, ou des sections `t[0..n-2]`, `t[2..n]`), il tourne `s` tours derrière lui, `s` étant le plus grand écart le long de la dimension de la boucle externe. Les tours du premier nid qui précèdent le premier du second, et ceux qui suivent le dernier, tournent seuls. À une boucle, la fusion se fait par blocs de 512 tours, le premier nid puis le second sur chaque bloc : tour par tour, `t[k + s]` serait relu `s` tours après avoir été écrit, et le vectoriseur ne prendrait que deux éléments à la fois ; par blocs, les deux boucles sont vectorisées comme avant la fusion. À deux boucles ou plus, seules les boucles externes sont fusionnées, une colonne d'avance (`test/exec/fuse-stencil.sverd`). Reste : l'écriture de `t`, que plus rien ne relit ; plus de deux nids. MLIR reste l'argument du GPU (M8).
