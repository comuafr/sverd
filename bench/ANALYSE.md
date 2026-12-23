# M-1 : lecture des résultats

Lecture de [RESULTS.md](RESULTS.md), mesuré le 2026-12-08 sur un VPS (Haswell virtualisé, AVX2 et FMA, sans AVX-512), LLVM 23.1.8. Les variantes 6 (Mojo) et 7 (Chapel) ne sont pas encore mesurées.

## Critères du plan

| Critère | Seuil | Mesure | Verdict |
|---------|-------|--------|---------|
| A, parité de (4) avec le meilleur de (2) et (3) | ≥ 95 % | 97 % (96 % face au Fortran fast-math) | atteint |
| B, (4) dépasse (1) de 30 % en cache | ≥ 3 kernels | 4 kernels | atteint |
| C, plafond (5) / (4) | > 2 avance l'étude MLIR | dgemm 2,5 à 2,7 ; stencil hors cache 2,1 | au-delà de 2 |
| D, positionnement face à Mojo et Chapel | aucun | non mesuré | à faire |

A et B sont atteints : selon la règle du plan, c'est un « go ». La décision reste à l'auteur.

## Ce que les mesures montrent

**Le gain vient de `reduce` et des closures, pas de `noalias`.** Les quatre kernels du critère B sont `norm` (×12,6), `dot` (×11,6), `expsum` (×4,3) et `integrate` (×3,3). Dans les quatre cas, le C++ idiomatique reste scalaire parce qu'il n'a pas le droit de réassocier la somme ; `integrate` paie en plus `std::function`. Hors cache, ces gains tombent à ×1,1 à ×1,6 pour `dot` et `norm` (la mémoire borne), et restent entiers pour `expsum` et `integrate`.

**`noalias` ne rapporte pas de temps sur ces kernels.** Sur `daxpy`, `stencil`, `dgemm` et `transpose`, (4) et (1) sont à égalité : clang vectorise (1) avec un test de chevauchement à l'exécution, dont le coût est invisible. L'effet mesurable est la taille du code, à peu près divisée par deux (`daxpy` 489 contre 249 octets, `dgemm` 725 contre 412, `stencil` 1874 contre 995). Le plan annonçait un gain nul sur les kernels bornés par la mémoire (§8, ligne 2) ; il est nul ici aussi en cache.

**Deux kernels où la vectorisation ne paie pas sur cette machine.**

- `nbody` : (2) et (4) vectorisent la boucle interne, sans gain. Sur Haswell, `vsqrtpd` et `vdivpd` en 256 bits ne vont pas plus vite que quatre opérations scalaires. À refaire sur un processeur récent avant de conclure.
- `spmv` en cache : (4) est 9 % plus lent que (1). La réduction autorise un `gather`, lent sur Haswell, pour des lignes de 8 non-zéros. Le modèle de coût de LLVM se trompe ici ; ce n'est pas propre à Sverd, (2) a le même défaut.

**Les écarts de (4) avec le meilleur concurrent** sont de trois sortes :

- `transpose` en cache (0,83) : flang émet un meilleur code scalaire ; personne ne vectorise.
- `dgemm` hors cache (0,85) : gfortran transforme le nid, les autres non.
- `stencil` en cache (0,90) : pour (4), le vectoriseur entrelace par 2 au lieu de 4. Les métadonnées `parallel_accesses` et `noalias` sont bien exploitées (aucun test de chevauchement), c'est le choix du facteur d'entrelacement qui diffère de celui de `omp simd`.

Aucun de ces écarts ne remet en cause le lowering de §7.

**Le plafond des nids de boucles dépasse 2.** Écrit à la main, `dgemm` avec tuilage, empaquetage et blocage en registres va 2,5 à 2,7 fois plus vite que (4) ; le stencil avec décalage temporel 2,1 fois plus vite hors cache (et 14 % plus lentement en cache, où il n'a rien à gagner). Polly obtient ×2 sur `dgemm` hors cache, mais ralentit le stencil d'un facteur 2,5. Le plafond réel de `dgemm` est plus haut encore : la version à la main n'atteint pas une BLAS optimisée.

## Conséquences pour le plan

1. **Critère C** : le rapport dépasse 2 sur les deux kernels. Le plan prévoit dans ce cas d'avancer l'étude MLIR (M7).
2. **Argumentaire** (§8) : sur ces mesures, l'ordre des gains est `reduce` d'abord, closures ensuite, `noalias` loin derrière et visible surtout en taille de code. Le tableau de §8 place déjà `reduce` en tête.
3. **Réductions `min` / `max`** (journal du plan, point 7) : l'[expérience dédiée](experiments/minmax/README.md) laissait deux options ; l'auteur a retenu `minnum`/`maxnum` le 2026-12-12.

## Limites

- Une seule machine, virtualisée, de génération ancienne. Les rapports entre variantes sont stables d'une passe à l'autre (écarts de 1 à 3 %), mais les conclusions sur `nbody` et `spmv` dépendent du processeur.
- Pas d'AVX-512 ni d'AArch64.
- La variante 4 est écrite à la main en forme SSA : elle suppose que l'IR réel de `sverdc`, après `mem2reg`, lui ressemblera. C'est ce que M4 vérifiera en rejouant cette suite.
- Critère D non mesuré.

## Point de départ de M4 : `sverdc` contre l'IR oracle (2026-12-11)

La variante S compile les fichiers `.sverd` avec `sverdc` tel qu'il est à la fin de M3b, sans `parallel for`, `reduce`, `[[pure]]` ni `-fveclib` (voir le README). Le critère 1 de M4 demande 90 % de la variante 4 en moyenne géométrique ; la mesure donne **66 %**.

| Groupe | Kernels | (S) / (4) |
|--------|---------|-----------|
| À parité | `daxpy`, `prefix`, `stencil`, `dgemm`, `spmv`, `nbody`, `transpose` | 0,95 à 1,08 |
| Réduction non vectorisée | `dot`, `norm` | 0,08 à 0,09 en cache, 0,61 à 0,85 hors cache |
| Réduction et maths vectorielles | `expsum` | 0,25 à 0,28 |
| Réduction à travers une closure | `integrate` | 0,65 à 0,68 |

- **Tout l'écart vient de `reduce`.** Les quatre kernels en retard sont exactement ceux du critère B de M-1 : sans permission de réassocier la somme, LLVM ne la vectorise pas, et (S) fait le temps de (1). `expsum` demande en plus `-fveclib` pour l'`exp` vectoriel.
- **Le reste est déjà à parité**, sans `parallel for` : `noalias`, les vues scalarisées et la forme des boucles suffisent sur ces kernels, comme M-1 le laissait prévoir. L'hypothèse de la variante 4 (l'IR réel ressemble à l'IR écrit à la main) tient pour eux.
- **`integrate`** fait déjà mieux que (1) (la closure est inlinée) ; il lui manque la vectorisation de la somme.
- Si les quatre kernels à réduction rejoignaient la parité, la moyenne dépasserait 90 %. `reduce` puis `-fveclib` sont donc les deux morceaux de M4 qui décident du critère 1 ; `parallel for` et `[[pure]]` ne se voient pas sur cette suite.
- Les sommes de contrôle de (S) sont celles de (1) au bit près sur ces quatre kernels : la somme est faite dans l'ordre du source.

### Après `reduce` (2026-12-11)

`reduce` est compilé par `sverdc` et la substitution correspondante est retirée de `SVERD_GAPS`. La mesure passe de 66 % à **87 %** de (4).

- `dot`, `norm`, `integrate` et `nbody` sont à 1,00 dans les deux tailles : la réduction vectorise comme dans l'IR oracle, y compris dans `dot<T>` instancié pour `f64` et à travers la closure d'`integrate`.
- Dix kernels sur onze sont entre 0,99 et 1,04.
- Il reste `expsum` (0,21 à 0,22) : la somme vectorise, mais `exp` reste un appel scalaire sans `-fveclib`. À parité sur `expsum`, la moyenne serait à 100 %.

### Après `-fveclib` (2026-12-11)

La variante S est compilée avec `-fveclib=libmvec`. La mesure passe de 87 % à **100 %** de (4) : le critère 1 de M4 (90 %) est atteint.

- `expsum` passe de 0,21 à 0,97 en cache et 0,99 hors cache : la boucle appelle le `exp` vectoriel de la libmvec (`_ZGVdN4v_exp`).
- Les onze kernels sont entre 0,96 et 1,02 dans les deux tailles. Les écarts de quelques pour cent changent de kernel d'une exécution à l'autre : c'est le bruit de la machine, pas une différence de code.
- `[[pure]]` et `parallel for`, compilés depuis tels que les kernels les écrivent, ne changent pas la mesure (100 %) : sur cette suite, le contrat d'aliasing suffit déjà au vectoriseur.

## Sverd contre Fortran (2026-12-11)

Lecture de la section « Sverd contre Fortran » de [RESULTS.md](RESULTS.md) : le code de `sverdc` (variante S, `-O3 -march=native -fveclib=libmvec`) contre les quatre variantes Fortran, sur les mêmes mesures que ci-dessus.

| Fortran | Règles flottantes | Fortran / Sverd, moyenne géométrique |
|---------|-------------------|--------------------------------------|
| (3f) flang `-O3` | IEEE, comme Sverd | 1,49 |
| (3g) gfortran `-O3` | IEEE, comme Sverd | 1,35 |
| (3f+) flang `-O3 -ffast-math -fveclib=libmvec` | fast-math global | 0,99 |
| (3g+) gfortran `-Ofast` | fast-math global | 1,21 |
| le meilleur de (3f) et (3g) par cas | IEEE | 1,26 |
| le meilleur des quatre par cas | mélangé | 0,96 |

Au-dessus de 1, Sverd est plus rapide.

- **À règles flottantes égales, Sverd est devant** : 26 % de mieux que le meilleur des deux Fortran IEEE. L'écart vient des réductions (`dot` ×7,8 et `norm` ×8,8 en cache, `integrate` ×1,5, `expsum` ×1,2 à ×4) : `reduce` les vectorise sans rien changer au reste du programme, ce qu'un Fortran IEEE ne peut pas faire. Hors de ces quatre kernels, les trois compilateurs sont à quelques pour cent les uns des autres.
- **Face à flang en fast-math, c'est la parité** (0,99) : (3f+) et (S) sortent du même LLVM avec les mêmes permissions sur les boucles qui comptent. Sverd obtient ce résultat en gardant IEEE partout ailleurs.
- **gfortran `-Ofast` reste derrière** (1,21), parce qu'il ne vectorise pas aussi bien `dot` et `norm` en cache (×3,3 et ×3,7) ni la closure d'`integrate`.
- **Où Fortran est devant** :
  - `transpose` en cache, flang : 0,84. Le Fortran écrit `b = transpose(a)`, que flang compile en une boucle deux fois plus courte (262 octets contre 582) ; Sverd et l'IR oracle déroulent la boucle interne. Hors cache l'écart disparaît (1,03).
  - `dgemm`, gfortran : 0,92 à 0,95 (0,87 en `-Ofast` hors cache). gfortran génère un autre code pour le nid (1031 octets contre 412).
  - `stencil` en cache, gfortran : 0,93 ; `spmv`, flang : 0,93 à 0,96, flang laissant la boucle scalaire là où LLVM vectorise un accès indirect sans gain.
- Ces quatre cas sont des différences de génération de code du nid ou de la boucle, pas de sémantique : l'IR oracle (variante 4) y fait le même temps que Sverd. Ils relèvent de ce que mesure le critère C (plafond des nids), pas de M4.
- Limite : les fichiers Fortran sont écrits comme un programmeur Fortran les écrirait (`transpose`, `dot_product`, sections de tableaux), pas comme une traduction ligne à ligne du Sverd.

## Seconde machine : AMD Zen 3 (AVX2)

Suite rejouée sur un Ryzen 5 PRO 5675U (résultats sur la branche `bench-avx512`, mal nommée : la machine s'arrête à AVX2).

- Le code de `sverdc` y fait aussi **100 %** de l'IR oracle, chaque kernel entre 0,99 et 1,01.
- Contre le meilleur Fortran IEEE : 1,33 ; fast-math compris : 0,94. Le critère A de M-1 y est de 95 % (IEEE) et 94 % (fast-math compris, sous le seuil de 95 %).
- gfortran y gagne sur `dgemm` (0,77 en cache, 0,83 hors cache). Cause établie par mesure : il applique *unroll-and-jam* à la boucle `k` (deux `k` par passe, une écriture de `c` pour deux multiplications-additions). Avec `-fno-loop-unroll-and-jam`, il retombe au temps de clang. LLVM a une passe équivalente, désactivée par défaut.
- gfortran y gagne aussi sur `daxpy` en cache (0,76). L'entrelacement par 4 de LLVM n'en est pas la cause (le retirer n'y change rien) ; l'écart, du même ordre que le bruit de la mesure faite, n'a pas été expliqué et disparaît hors cache.

## Rejeu du 2026-12-13 : machine de l'auteur (AVX2)

Suite rejouée par l'auteur sur sa machine, à vecteurs de 256 bits, après les tours 55 (threads des réductions, vectoriseur SLP à partir de `-O2`). Fichier brut : [results/results-2026-12-13-avx2.csv](results/results-2026-12-13-avx2.csv). Le modèle du processeur n'est pas dans le fichier ; `RESULTS.md` reste celui du VPS.

- **Sommes de contrôle** : identiques au dernier chiffre sur `daxpy`, `dgemm`, `prefix`, `stencil`, `transpose`. Sur les kernels à réduction (`dot`, `expsum`, `integrate`, `norm`) les variantes qui vectorisent la somme s'écartent de la variante 1 de 10⁻¹⁶ (1000 termes) à 9·10⁻¹⁴ (8 millions de termes) : l'ordre des additions. Sverd donne sur les 22 lignes la somme exacte de l'IR oracle (variante 4).
- **Sverd contre l'IR oracle** : moyenne géométrique 1,00, chaque kernel entre 0,95 et 1,03. Allumer SLP n'a rien déplacé ici.
- **Contre le C++** : 1,65 fois plus rapide que le C++ idiomatique (moyenne géométrique ; ×12 sur `dot` et `norm` en cache, ×4 sur `expsum`, ×3 sur `integrate`), à égalité avec le C++ expert (1,00).
- **Contre le meilleur Fortran IEEE** : 1,25 ; fast-math compris : 0,96. Sverd est à 95 % ou mieux du meilleur Fortran IEEE sur 18 lignes sur 22, fast-math compris sur 17.
- **Où Fortran est devant**, les mêmes cas que sur les deux autres machines, l'IR oracle y ayant le même retard que Sverd : `transpose` en cache (flang, 0,80), `dgemm` hors cache (gfortran, 0,89 : *unroll-and-jam*), `stencil` en cache (gfortran, 0,91), `spmv` en cache (flang, 0,91), `nbody` (flang, 0,95).
- **Plafonds** : le tuilage à la main reste 2,4 fois plus rapide sur `dgemm` et 2,1 fois sur `stencil` hors cache.
- Limite : une seule exécution, deux passes ; les écarts de moins de 5 % entre variantes ne sont pas significatifs.

## *Unroll-and-jam* sur `dgemm` (2026-12-13, assembleur seulement)

`sverdc -O3` applique maintenant *unroll-and-jam* à la boucle `k` de `dgemm` (D54). Lu dans l'assembleur produit pour `-march=skylake-avx512` (pas de mesure : la machine de développement ne s'y prête pas) : la boucle vectorielle traite deux `k` par passe, avec pour chaque vecteur de `c` une lecture (fondue dans le premier `vfmadd213pd`), un second `vfmadd231pd` et une écriture, là où il y avait une lecture et une écriture par `k`. C'est la forme que gfortran produit et qui expliquait son avance (0,77 en cache). Un reste scalaire et la boucle d'un seul `k` (compte impair) suivent. À mesurer sur une vraie machine : `bench/run.py`, variante S, avec et sans `-fno-unroll-and-jam`.

## Les passes de `sverdc`, avec et sans elles (cadrage A5, 2026-12-23)

Mesure de `passes.py` sur la machine de l'auteur (Ryzen 5 PRO 5675U, Zen 3), en mode mesure, cœur 3. Tableaux : [PASSES.md](PASSES.md). Résultats : `results/2026-12-23-zen3-passes.csv`, et `results/2026-12-23-zen3-passes-again.csv` pour les cellules reprises en 9 passes. Chaque passe n'est chronométrée que dans les programmes dont elle change l'assembleur, sur 68 : les noyaux d'ici, les exemples et les noyaux Sverd de RAJAPerf.

| Passe | Défaut | Code changé | Mesure | Proposition |
|---|---|---|---|---|
| unroll-and-jam (D54) | actif à `-O3` | 7 programmes | `dgemm` ×1,20 (grand) et ×1,58 (petit), gains au sens du protocole ; 6 exemples à égalité | maintien |
| fusion (D109) | actif à `-O3` | 5 programmes | égalité partout au sens du protocole ; aucune perte. Passe par passe, PRESSURE et HYDRO_2D gagnent 9 fois sur 9 (environ 6 %) | maintien |
| échange (D106) | actif à `-O3` | **aucun** | rien à mesurer | à trancher : un cas, ou le retrait du défaut |
| tuilage (D92) | éteint | 4 programmes | LTIMES et LTIMES_NOVIEW ×1,31, FLOYD_WARSHALL ×2,34 ; `dgemm` perd 6,5 % (grand) et 1 % (petit) | reste éteint |

**Une limite de la machine.** Même au calme et en mode mesure, elle passe d'un régime à un autre, environ 15 % plus rapide, en cours de séance et pour les deux versions à la fois (passes 6 à 9 de la reprise). Les noyaux de RAJAPerf, limités par la mémoire, y sont les plus sensibles. Un processeur portable dont la mémoire et le GPU partagent l'alimentation peut faire cela, ce qui n'est pas vérifié. Le critère du protocole (toutes les passes d'un côté battent toutes celles de l'autre) ne peut alors conclure qu'à l'égalité, même quand l'écart va toujours dans le même sens. La comparaison passe par passe (9 sur 9, un test du signe à p ≈ 0,004) n'est pas dans le protocole : elle est indiquée ici, pas retenue comme preuve. La machine louée d'A4 dira si l'écart tient.

**Le tuilage contre unroll-and-jam sur `dgemm`.** Les deux passes s'appliquent au même nid de boucles. Avec le tuilage, `dgemm` est plus lent qu'avec unroll-and-jam seul. La cause n'est pas encore lue dans l'assembleur ; une hypothèse est qu'aux tailles mesurées les tuiles n'apportent rien au cache et coûtent des tours de boucle. Les gains de RAJAPerf viennent de nids qu'unroll-and-jam ne touche pas.
