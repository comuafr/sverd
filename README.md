# Sverd

Sverd est un langage compilé (AOT), fortement typé, à syntaxe de la famille C, pour le calcul haute performance sur LLVM. Il reprend la sémantique de Fortran (pas d'alias par défaut, tableaux N-dim en colonnes, boucles concurrentes) dans un langage doté de génériques vérifiés à la définition, de RAII et sans GC.

- Extension des sources : `.sverd`
- Compilateur : `sverdc` (C++, style LLVM, CMake)

## État

Conception uniquement : aucun code n'est encore écrit. Le document de référence est [docs/PLAN.md](docs/PLAN.md) (v0.3) : spécification, grammaire, architecture du compilateur et roadmap.

Prochaines étapes, dans l'ordre du plan :

1. **M-1**, expérience « oracle » : chiffrer le gain attendu sur une dizaine de kernels avant d'écrire le compilateur (décision go/no-go).
2. **M0**, noyau du compilateur : lexer, parser, sema de base, HIR minimal, CodeGen.
