# Venir de C++

La syntaxe est familière, la destruction automatique aussi. Trois choses changent vraiment : les tableaux à plusieurs dimensions sont dans le langage, le déplacement est la règle, et il n'y a ni classes, ni exceptions, ni préprocesseur.

## La même fonction dans les deux langages

<!-- file: axpy.cpp -->
<!-- run: c++ -std=c++17 -c axpy.cpp -->
```cpp
#include <cstddef>
#include <stdexcept>
#include <vector>

template <typename T>
std::vector<T> axpy(T a, const std::vector<T> &x, const std::vector<T> &y) {
    if (x.size() != y.size()) throw std::invalid_argument("sizes");
    std::vector<T> r(x.size());
    for (std::size_t i = 0; i < x.size(); ++i) r[i] = a * x[i] + y[i];
    return r;
}

template std::vector<double> axpy(double, const std::vector<double> &, const std::vector<double> &);
```

```sverd
enum SizeError { Different(isize, isize) }

fn axpy<T>(a: T, x: View<T, 1>, y: View<T, 1>) -> Result<Array<T, 1>, SizeError> where T: Numeric {
    if x.len() != y.len() { return Result::Err(SizeError::Different(x.len(), y.len())); }
    let r = a * x + y;
    return Result::Ok(r);
}

fn main() -> i32 {
    let mut x = Array::<f64, 1>::new(3);
    let mut y = Array::<f64, 1>::new(3);
    x = 2.0;
    y = 1.0;
    let r = unwrap(axpy(3.0, x, y));
    println($"{r[0]}");
    match axpy(3.0, x, y[..2]) {
        Result::Ok(_) => { }
        Result::Err(e) => {
            match e { SizeError::Different(m, n) => { println($"{m} et {n}"); } }
        }
    }
    return 0;
}
```

```text
7
3 et 2
```

## Correspondances

| C++ | Sverd |
|---|---|
| `auto x = ...;` | `let mut x = ...;` |
| `const auto x = ...;` | `let x = ...;` |
| `double`, `float`, `int`, `std::ptrdiff_t` | `f64`, `f32`, `i32`, `isize` |
| `std::vector<double>` de taille fixe | `Array<f64, 1>` |
| `std::vector<T>` qui grandit | `List<T>` |
| `std::array<double, 4>` | `[4]f64` |
| `std::span<const double>`, `std::span<double>` | `View<f64, 1>`, `View<mut f64, 1>` |
| `std::mdspan` | `View<f64, 2>` |
| `std::string`, `std::string_view` | `String`, `str` |
| `const T &`, `T &` | `&T`, `&mut T` (et `&x`, `&mut x` à l'appel) |
| `std::move(x)` | `x` : le déplacement est le cas normal |
| copie d'un `vector` | `clone(&x)` |
| destructeur `~T()` | `fn drop(x: &mut T)` |
| méthode `x.f(y)` | une fonction `f(x: &T, y: U)`, appelée `x.f(y)` |
| constructeur | une fonction d'un bloc `impl` : `Grid::new(8, 4)` |
| classe abstraite, `virtual` | un enum et `match`, ou un générique avec un concept |
| `template <typename T>` | `fn f<T>(...)` |
| `concept`, `requires` | `concept`, `where T: ...` |
| `constexpr` | `const`, `const fn` |
| `[k, &s](double x) { ... }` | `[k, &s](x: f64) -> f64 { ... }` (`&mut s` pour écrire) |
| `std::optional`, `std::expected` | `Option`, `Result` |
| `std::variant`, `std::visit` | un enum, `match` |
| `throw`, `catch` | `Result::Err(...)`, `try`, `match` |
| `assert` | `assert` |
| `static_cast<double>(n)` | `n as f64` |
| `switch` | `match`, sans `break` |
| `#pragma omp parallel for reduction(+:s)` | `parallel reduce(+: s) for`, avec `-fthreads` |
| `std::cout << std::format(...)` | `println($"...")` |
| `#include`, espaces de noms | `import`, `module` |

## Ce qui surprend

1. **`let b = a;` déplace** un tableau, une liste ou un struct qui en contient ; `a` n'est plus utilisable, et le compilateur le dit. Rien n'est exécuté : pas de constructeur de déplacement, pas d'objet « vidé ».
2. **Mais `a = b` entre deux tableaux déjà créés copie les éléments**, comme en Fortran, et demande la même taille.
3. **Les matrices sont rangées par colonnes.** `a[i, j]` et `a[i + 1, j]` sont voisins : la boucle du dedans porte sur `i`. `a[i][j]` n'existe pas.
4. **Deux arguments ne se recouvrent pas** quand l'un est écrit : tout se passe comme si chaque pointeur était `__restrict`. Une fonction qui accepte le contraire le dit par `[[may_alias]]` sur le paramètre.
5. **Aucune conversion implicite**, ni entre nombres, ni vers `bool`, ni par un constructeur. `f(2)` est refusé quand `f` prend un `f64`.
6. **Les tailles et les indices sont signés** (`isize`) : `n - 1` avec `n = 0` vaut -1, et `for i in 0..n - 1` ne fait aucun tour.
7. **Un générique est vérifié là où il est écrit**, d'après ses contraintes. Pas de longue erreur au fond d'un appel, mais il faut écrire la contrainte (`where T: Numeric`) pour avoir `+`.
8. **Pas de `i++`**, de valeurs par défaut des paramètres, de variables globales, de macros, ni de références dans un struct (une vue, oui).
9. **Un pointeur `*T` ne s'indexe pas.** Il sert à parler à C ; on en fait une vue avec `View::<f64, 1>::from_raw(p, n)`.
10. **Une expression sur des tableaux** fait une seule boucle, sans la bibliothèque de templates : `y = a * x + sin(z);`.

Pour réutiliser du C++, lui donner une interface `extern "C"` : `import c` lit son header ([chapitre 10](10-c-et-fortran.md)).
