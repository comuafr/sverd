# Stencil générique

Une seule fonction applique un stencil carré à un tableau 2D :

    fn apply<T, R: isize>(src: View<T, 2>, dst: View<mut T, 2>, w: &[2 * R + 1][2 * R + 1]T) where T: Numeric

`T` est le type des éléments : tout type qui a un zéro, `+` et `*` (concept `Numeric` du prélude). `R` est le rayon, un paramètre de valeur : la taille du tableau de poids en est calculée, et dans chaque instance les boucles sur les poids ont des bornes constantes. Le compilateur fait une fonction par couple `(T, R)` utilisé.

Trois instances :

| Nom | `T` | `R` | Calcul |
|---|---|---|---|
| `jacobi` | `f64` | 1 | Équation de Laplace, bord gauche à 100, 200 pas de Jacobi sur 48 x 40 |
| `blur` | `f32` | 2 | Flou binomial 5 x 5, trois passes sur une image de 64 x 48 |
| `diffusion` | `Complex` | 1 | Diffusion à coefficient complexe `k = 0.1 + 0.05i`, 20 pas sur 40 x 40 |

`Complex` est un struct écrit en Sverd (`../common/cplx.sverd`, module `cplx`), avec ses opérateurs : il suffit de lui donner un zéro (`impl Zero<Complex> for Complex`) pour qu'il passe dans la fonction générique. Le type `complex<f64>` du plan n'est pas encore dans le compilateur.

## Les références

- C n'a pas de génériques : une macro écrit la fonction pour `double`, `float` et `double complex`.
- C++ : un template sur le type et sur le rayon, `std::complex<double>`.
- Fortran : trois sous-programmes réunis par une interface, `complex(real64)` ; le rayon est lu de la forme des poids.

Les quatre font les mêmes sommes dans le même ordre (les poids ligne par ligne, depuis zéro).

## Ce qui est comparé

`jacobi`, `diffusion_re`, `diffusion_im` à `1e-12` près, `blur` à `1e-5` près. Ici `jacobi` et `blur` sont identiques au bit près, et la diffusion à `2e-16` près : la multiplication de complexes de C et de C++ passe par une fonction de la bibliothèque qui n'arrondit pas tout à fait comme la formule directe.
