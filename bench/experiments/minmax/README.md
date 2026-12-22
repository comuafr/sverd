# Réductions `min` / `max` flottantes : choix du lowering

Le plan (§3.11 ; journal, point 7) demande de choisir en M-1 le lowering de `reduce(max: m)` et `reduce(min: m)` sur des flottants, pour que la réduction vectorise.

`minmax.ll` contient dix lowerings candidats de la même boucle. `./check.py` passe chacun dans `opt -O3` sur quatre cibles et dit si la réduction est vectorisée.

## Résultat (LLVM 23.1.8)

| lowering | x86-64 AVX2 | x86-64 AVX-512 | AArch64 NEON | AArch64 SVE |
|---|---|---|---|---|
| `fcmp ogt` + `select` | non | non | non | non |
| `fcmp nnan ogt` + `select nnan` | non | non | non | non |
| `fcmp nnan nsz ogt` + `select nnan nsz` | oui | oui | oui | oui |
| `llvm.maxnum` | oui | oui | oui | oui |
| `llvm.maxnum` `nnan` | oui | oui | oui | oui |
| `llvm.maxnum` `nnan nsz` | oui | oui | oui | oui |
| `llvm.maximum` | oui | oui | oui | oui |
| `llvm.maximum` `nnan nsz` | oui | oui | oui | oui |
| `llvm.maximumnum` | oui | oui | oui | oui |
| `llvm.maximumnum` `nsz` | oui | oui | oui | oui |

Tous les intrinsics vectorisent ; la comparaison suivie d'un `select` ne vectorise qu'avec `nnan nsz`. La différence est dans le code émis. Sur AVX2, par vecteur de 4 doubles :

- `llvm.maxnum` avec `nnan nsz` : une instruction (`vmaxpd`) ;
- `llvm.maxnum` ou `llvm.maximumnum` avec `nsz` seul : trois instructions (`vmaxpd`, `vcmpunordpd`, `vblendvpd`) ;
- `llvm.maximum` sans drapeau : quatre instructions.

## Deux options

1. **`call nnan nsz double @llvm.maxnum.f64`** (et `minnum`) : le code le plus court. Mais `nnan` fait d'un NaN en entrée une valeur *poison* : c'est plus fort que le « résultat non spécifié » écrit en §3.11, et il faudrait alors écrire « comportement indéfini » dans la spécification.
2. **`call nsz double @llvm.maxnum.f64`** : le résultat reste une valeur définie quand un NaN est présent (les NaN sont ignorés), ce qui correspond au texte actuel de §3.11, au prix de deux instructions de plus par vecteur.

Le choix entre les deux est une décision de spécification, pas une mesure : l'auteur a retenu `minnum`/`maxnum` le 2026-12-12 (journal du plan, point 7).
