# Venir de Fortran

Sverd suit la sémantique de Fortran pour les tableaux : mêmes matrices par colonnes, mêmes expressions sur des tableaux entiers, même règle sur les arguments qui ne se recouvrent pas. Dans le doute, c'est Fortran qui a raison. Le reste ressemble à C ou à Rust.

## La même procédure dans les deux langages

<!-- needs: gfortran -->
<!-- file: smooth.f90 -->
<!-- run: gfortran -c smooth.f90 -->
```fortran
module smoothing
contains
    subroutine smooth(u, v, residual)
        double precision, intent(in) :: u(:, :)
        double precision, intent(inout) :: v(:, :)
        double precision, intent(out) :: residual
        integer :: i, j
        residual = 0.0d0
        do j = 2, size(u, 2) - 1
            do i = 2, size(u, 1) - 1
                v(i, j) = 0.25d0 * (u(i-1, j) + u(i+1, j) + u(i, j-1) + u(i, j+1))
                residual = max(residual, abs(v(i, j) - u(i, j)))
            end do
        end do
    end subroutine
end module
```

```sverd
fn smooth(u: View<f64, 2>, v: View<mut f64, 2>) -> f64 {
    let mut residual = 0.0;
    parallel reduce(max: residual) for j in 1..u.extent(1) - 1, i in 1..u.extent(0) - 1 {
        v[i, j] = 0.25 * (u[i - 1, j] + u[i + 1, j] + u[i, j - 1] + u[i, j + 1]);
        residual = max(residual, abs(v[i, j] - u[i, j]));
    }
    return residual;
}

fn main() -> i32 {
    let mut u = Array::<f64, 2>::new(6, 6);
    let mut v = Array::<f64, 2>::new(6, 6);
    u[0, ..] = 1.0;
    println($"{smooth(u, v)} {v[1, 1]}");
    return 0;
}
```

```text
0.25 0.25
```

## Correspondances

| Fortran | Sverd |
|---|---|
| `double precision`, `real(8)`, `real(4)` | `f64`, `f32` |
| `integer` | `isize` pour les indices, `i32` pour l'entier de Fortran |
| `complex(8)`, `conjg(z)`, `abs(z)` | `complex<f64>`, `conj(z)`, `modulus(z)` |
| `1.0d0` | `1.0` (déjà en double précision) |
| `parameter` | `const`, au niveau du fichier |
| `allocate(a(m, n))` | `let mut a = Array::<f64, 2>::new(m, n);` (mis à zéro) |
| `allocate(b, mold=a)` | `Array::<f64, 2>::like(a)` |
| `deallocate` | rien : à la fin du bloc |
| `intent(in) :: x(:)` | `x: View<f64, 1>` |
| `intent(inout) :: x(:)` | `x: View<mut f64, 1>` |
| `intent(inout) :: s` | `s: &mut f64`, et `f(&mut s)` à l'appel |
| `size(a, 1)`, `size(a)` | `a.extent(0)`, `a.len()` |
| `a(2:5)`, `a(:, j)` | `a[1..5]`, `a[.., j]` |
| `do i = 1, n` | `for i in 0..n` |
| `do i = n, 1, -1` | `for i in n - 1..=0 step -1` |
| `do concurrent`, `reduce(+:s)` | `parallel for`, `parallel reduce(+: s) for` |
| `exit`, `cycle` | `break`, `continue` |
| `merge(a, b, m)` | `m ? a : b` |
| `where (m) ... elsewhere ...` | `where m { ... } else { ... }` |
| `elemental` | `[[elemental]]` |
| `pure` | `[[pure]]` |
| `x**2`, `x**y` | `x * x`, `pow(x, y)` |
| `mod(i, n)`, `/=`, `.and.`, `.not.` | `i % n`, `!=`, `&&`, `!` |
| `sum`, `maxval`, `any`, `count` | les mêmes, sans `dim` ni `mask` : `sum(m ? a : 0.0)` |
| `matmul(a, b)` | `matmul(a, b)`, dans le module `linalg` |
| `type`, `call t%f(x)` | `struct`, `t.f(x)` |
| `interface` générique | plusieurs fonctions du même nom, ou un générique |
| `p => a(:, j)` | `p => a[.., j];`, où `p` est une vue `mut` |
| `select case` | `match` |
| `module`, `use`, `private` | `module`, `import` ; tout est privé sauf ce qui est `pub` |
| `write(*, '(F8.3)') x` | `println($"{x,8:F3}")` |

## Ce qui surprend

1. **Les indices commencent à 0, et la borne droite de `a..b` est exclue.** `a(2:n-1)` devient `a[1..n - 1]`. Il n'y a pas de bornes au choix, comme `a(0:n+1)`.
2. **Les arguments passent par valeur.** Une fonction ne modifie un scalaire de l'appelant que s'il est passé par `&mut`. Les vues, elles, désignent les éléments de l'appelant.
3. **Aucune conversion implicite.** `n * h` avec `n` entier s'écrit `n as f64 * h`, et même `f(2)` est refusé quand `f` prend un `f64` : écrire `f(2.0)`.
4. **`a = b` ne réalloue pas.** Les tailles doivent être les mêmes ; seul le résultat d'un appel, `a = f(n)`, remplace le tableau avec sa taille.
5. **Une section n'a pas de pas** : `a(1:n:2)` s'écrit avec une boucle. Une ligne `a[i, ..]` est une vue `Strided`, qu'une fonction sur `View<f64, 1>` refuse : il n'y a pas de copie cachée à l'appel.
6. **Pas de variables globales** : ni `common`, ni variables de module, ni `save`. On passe un struct par `&mut`. Les constantes, elles, sont au niveau du fichier.
7. **Pas d'arguments optionnels ni nommés** : deux fonctions du même nom, ou un struct d'options.
8. **L'arithmétique est stricte** : le compilateur ne réordonne pas une somme de lui-même, même à `-O3`. `reduce` ou `sum` le permet, là où on l'écrit. Seule exception, comme avec gfortran : `a * b + c` peut être calculé sans arrondi intermédiaire (`-ffp-contract=off` l'interdit).

## Garder son code Fortran

Rien n'oblige à tout réécrire : une procédure Fortran s'appelle depuis Sverd sur les mêmes matrices, sans copie ([chapitre 10](10-c-et-fortran.md)). BLAS et LAPACK sont dans `linalg` ([chapitre 8](08-bibliotheque.md)).
