# Exemples

Des programmes complets en Sverd, chacun avec la même chose écrite en C, en C++ et en Fortran. Les quatre versions écrivent leurs résultats dans des fichiers `.npy`, et un script les compare : l'exemple n'est juste que si les trois références sont d'accord avec lui.

| Répertoire | Programme |
|---|---|
| `montecarlo` | Prix d'une option asiatique par simulation de trajectoires |
| `stencil-generic` | Un stencil générique sur le type et le rayon, instancié en `f64`, `f32` et complexes |
| `schrodinger2d` | Équation de Schrödinger 2D : un stencil sur des complexes, paquet d'onde et deux fentes |
| `wave3d` | Onde acoustique 3D : stencil à 25 points, vitesse variable, bords absorbants |
| `radon-ct` | Transformée de Radon du scanner : sinogramme d'un fantôme et rétroprojection filtrée |
| `radon-seismic` | Transformée de Radon linéaire (tau-p) d'un panneau sismique, son adjointe, test du produit scalaire |

## Lancer

```bash
lit-23 -v examples                      # tous les exemples
lit-23 -v examples/montecarlo           # un seul
test/sanitize.py -I examples/common examples/*/main.sverd   # sous ASan et UBSan
```

Il faut `gfortran` et NumPy ; sans eux les exemples sont `UNSUPPORTED`. `SVERD_PYTHON=<python>` donne un Python qui a NumPy quand celui qui lance lit ne l'a pas.

## Forme d'un exemple

- `main.sverd` : le programme, et en tête les lignes `RUN` qui construisent et comparent tout.
- `ref.c`, `ref.cpp`, `ref.f90` : les références, écrites comme on les écrirait dans chaque langage, avec les mêmes opérations dans le même ordre.
- `README.md` : le problème, les formules, ce qui est comparé.

Chaque programme prend un préfixe en premier argument et écrit `<préfixe>_<nom>.npy` dans le répertoire courant. `common/npy.h` et `common/npy.f90` écrivent le format pour les références ; Sverd a `write_npy` dans sa bibliothèque.

`common/compare.py` lit `sverd_<nom>.npy` et les trois autres : mêmes formes, mêmes types, entiers identiques, flottants à `max|ref - sverd| <= rtol * max|sverd|`. Les références sont compilées avec `-ffp-contract=off` (pas de FMA) pour que les arrondis soient les mêmes ; la tolérance couvre ce qui reste, l'ordre d'une somme qu'un compilateur vectorise.

Sur les six exemples, les références sont identiques à Sverd au bit près, ou à `1e-14` près là où une somme est réordonnée (`reduce`) ou un complexe multiplié par la bibliothèque de C.

Les tailles sont petites : ce sont des tests, pas des mesures de performance.
