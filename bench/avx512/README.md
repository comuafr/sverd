# Mesures sur une machine AVX-512

Il faut Linux sur x86-64 (glibc) et un compilateur C++ (g++ ou clang++). Ni LLVM, ni droits d'administrateur ; rien n'est installé.

```bash
git clone --depth 1 -b bench-ftile https://github.com/comuafr/sverd.git
sverd/bench/avx512/run.sh
```

Le dépôt utilise SHA-256, qu'un git ancien (avant 2.29) ne sait pas cloner. Sans git :

```bash
curl -L https://github.com/comuafr/sverd/archive/refs/heads/bench-ftile.tar.gz | tar xz
sverd-bench-ftile/bench/avx512/run.sh
```

Compter environ 25 minutes, sur un seul cœur et avec 400 Mo de mémoire (`--quick` : environ 6 minutes) ; ces durées sont estimées. La machine doit être aussi calme que possible. À la fin, le script donne le nom d'**un fichier texte à renvoyer**, dans `bench/avx512/results/`. Il contient les temps et la description du processeur (modèle, caches, fréquence, charge), pas le nom de la machine ni de l'utilisateur.

## English

Linux on x86-64 (glibc) and a C++ compiler are all it needs: clone (or unpack) as above, run `run.sh`, and send back the text file it names at the end. About 25 minutes on one core; `--quick` takes about 6.

## Ce qui est mesuré

1. **Le produit de matrices**, de 200 à 4000 de côté, en 256 et en 512 bits :

   | Variante | Ce que c'est |
   |---|---|
   | `sverd` | `sverdc -O3`, sans tuilage |
   | `tile-<k>x<octets>` | `sverdc -O3 -ftile -ftile-size=<k>x<octets>` ; `64x2048` est la taille par défaut |
   | `clang`, `gfortran`, `flang` | la même boucle en C++ annoté et en Fortran, `-O3` |
   | `packed` | le plafond : tuilage, empaquetage et blocage en registres écrits à la main (`packed.cpp`) |

2. **Les onze noyaux de [`bench/`](../README.md)**, en cache et hors cache, compilés par `sverdc`, clang, gfortran et flang.

Ce que cela doit trancher (`docs/PLAN.md`, §13, point 69) : allumer ou non `-ftile` à `-O3`, les tailles de tuiles, l'intérêt de l'empaquetage ; et si le 512 bits, que LLVM évite sur les processeurs Intel, y gagne. Les threads ne sont pas mesurés : ils demandent `libomp`.

## Comment c'est fait

`sverdc` demande LLVM 23 : le code est donc compilé d'avance, et `asm/` contient l'assembleur que le script assemble et lie. `generate.py` le réécrit (sur la machine de développement, après un changement de `sverdc`) ; il contrôle que chaque fichier n'emploie que les instructions de sa famille et n'appelle que la bibliothèque C.

| Famille | `-march` | Tourne sur |
|---|---|---|
| `avx2` | `x86-64-v3` | une machine sans AVX-512, ou avec `BENCH_AVX2=1` |
| `avx512-256` | `x86-64-v4` | AVX-512, vecteurs de 256 bits (le choix de LLVM pour Intel) |
| `avx512-512` | `znver4` | AVX-512, vecteurs de 512 bits ; vérifié n'employer que le jeu `x86-64-v4` |

`run.sh --build-only` assemble et lie tout sans rien mesurer. Chaque programme donne une somme de contrôle, et le résumé signale tout écart entre deux variantes.
