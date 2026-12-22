# Guide de Sverd

Sverd est un langage compilé pour le calcul scientifique : les tableaux de Fortran, la syntaxe et l'outillage d'un langage récent, et la vitesse de C. Ce guide apprend à s'en servir. Il suppose qu'on sait déjà programmer.

1. [Premiers pas](01-premiers-pas.md) : installer, compiler, lire une erreur
2. [Les bases](02-bases.md) : nombres, boucles, fonctions, écrire à l'écran
3. [Tableaux et vues](03-tableaux.md) : **le chapitre à lire avant tout autre**
4. [Structs, enums et erreurs](04-structs.md) : `match`, `Option`, `Result`, `try`
5. [Propriété et références](05-propriete.md) : qui possède la mémoire, qui peut écrire
6. [Génériques et concepts](06-generiques.md) : une fonction pour plusieurs types
7. [Boucles et parallélisme](07-boucles.md) : `reduce`, `parallel for`, threads, vitesse
8. [La bibliothèque](08-bibliotheque.md) : listes, textes, fichiers, hasard, tri, statistiques, Fourier, algèbre linéaire
9. [Modules](09-modules.md) : un programme en plusieurs fichiers
10. [Appeler C et Fortran](10-c-et-fortran.md), et être appelé par C et Python
11. [Ce que le langage garantit](11-garanties.md) : ce qui est refusé, contrôlé, ou laissé au programme

Pour qui a déjà ses habitudes : [venir de Fortran](venir-de-fortran.md), [venir de C++](venir-de-cpp.md).

Chaque programme du guide est compilé et exécuté par les tests, et ce qu'il écrit est comparé à ce que montre la page (`test/guide.py`). Des programmes complets sont dans [`examples/`](../../examples/README.md), et la spécification dans [`docs/PLAN.md`](https://github.com/comuafr/sverd/blob/main/docs/PLAN.md).
