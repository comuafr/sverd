# Sverd

Langage HPC sur LLVM. Le dépôt ne contient pour l'instant que le plan : `docs/PLAN.md` (v0.3) est la source de vérité pour la spécification, l'architecture et la roadmap. Le lire avant toute implémentation.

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
