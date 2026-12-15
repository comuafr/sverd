# Transformée de Radon linéaire : la sismique

En prospection, un panneau sismique `d(t, x)` (temps, position de la trace) se décompose en événements linéaires `t = tau + p x`, où `p` est la lenteur. La transformée de Radon linéaire, ou tau-p, fait passer de l'un à l'autre :

- `L` (modèle vers données) : chaque point `(tau, p)` est étalé le long de sa droite ;
- `L'` (données vers modèle) : la sommation oblique, « slant stack », où chaque point `(tau, p)` ramasse les données le long de sa droite.

La droite ne tombe pas sur un échantillon : la valeur est partagée entre les deux qui l'encadrent, avec les mêmes poids dans les deux sens. `L'` est alors exactement la transposée de `L`, ce que vérifie le test du produit scalaire : `<L m, y> = <m, L' y>` pour un `y` quelconque. C'est le test qu'on demande à tout couple d'opérateurs avant de les mettre dans une inversion.

Panneau : 128 échantillons de 4 ms, 32 traces tous les 25 m, 41 lenteurs. Le modèle a trois événements (ondelettes de Ricker de 30 Hz).

## En Sverd

Les données sismiques sont en simple précision, les contrôles en double : les fonctions sont génériques sur le type des échantillons, par un concept déclaré dans le programme.

    concept Real<T> requires Numeric<T> {
        fn of(x: f64) -> T;
        fn value(x: T) -> f64;
    }

`forward<T>`, `adjoint<T>` et `dot<T>` sont écrits une fois et instanciés pour `f64` et `f32`. La géométrie (où la droite croise la trace) reste en `f64` dans les deux cas.

## Les références

C écrit les fonctions par une macro, C++ par des templates ; en Fortran elles sont écrites deux fois, pour `real64` et `real32`.

## Ce qui est comparé

- `data64`, `stack64`, `dots` à `1e-12` près ; `data32`, `stack32` à `1e-5` près.

Les trois références donnent exactement les nombres de Sverd. La référence Fortran est compilée avec `-fno-tree-vectorize` : sans cela gfortran vectorise les boucles qui appellent `exp` et `sin` avec les versions vectorielles de la bibliothèque (`libmvec`), qui n'arrondissent pas comme les versions scalaires, et le résultat s'écarte d'un dernier bit.

Le test du produit scalaire tient à tous les chiffres affichés en `f64`. En `f32` les deux produits ne coïncident qu'à `2e-4` près : les sommes se compensent presque (le résultat est cent fois plus petit que ses termes).
