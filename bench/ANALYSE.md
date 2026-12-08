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
3. **Réductions `min` / `max`** (§13.7) : l'[expérience dédiée](experiments/minmax/README.md) laisse deux options, à trancher par l'auteur.

## Limites

- Une seule machine, virtualisée, de génération ancienne. Les rapports entre variantes sont stables d'une passe à l'autre (écarts de 1 à 3 %), mais les conclusions sur `nbody` et `spmv` dépendent du processeur.
- Pas d'AVX-512 ni d'AArch64.
- La variante 4 est écrite à la main en forme SSA : elle suppose que l'IR réel de `sverdc`, après `mem2reg`, lui ressemblera. C'est ce que M4 vérifiera en rejouant cette suite.
- Critère D non mesuré.
