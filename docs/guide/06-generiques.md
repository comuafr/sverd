# 6. Génériques et concepts

## Une fonction pour plusieurs types

`<T>` après le nom d'une fonction déclare un paramètre de type ; `where` dit ce qu'on attend de lui :

```sverd
fn dot<T>(x: View<T, 1>, y: View<T, 1>) -> T where T: Numeric {
    let mut s = T::zero();
    for i in 0..x.len() { s = s + x[i] * y[i]; }
    return s;
}

fn main() -> i32 {
    let mut a = Array::<f64, 1>::new(3);
    let mut b = Array::<i32, 1>::new(3);
    a = 1.5;
    b = 2;
    println($"{dot(a, a)} {dot(b, b)}");
    return 0;
}
```

```text
6.75 12
```

`T` est trouvé d'après les arguments. Une version de la fonction est compilée pour chaque type utilisé, aussi rapide que si elle avait été écrite pour lui.

Les contraintes du langage :

| Contrainte | Ce qu'elle donne |
|---|---|
| `T: Copy` | la valeur se copie |
| `T: Numeric` | `+`, `*`, `T::zero()`, et la copie |
| `T: Ordered` | `<`, et la copie |
| `T: Float` | `f32` ou `f64` : `+ - * /`, `T::float_from(x)` pour une constante, et la copie |
| `F: fn(f64) -> f64` | `F` s'appelle comme une fonction |

Le corps n'utilise que ce que les contraintes promettent. L'erreur est donc dans la fonction générique, jamais au fond d'un appel :

<!-- refused -->
```sverd
fn largest<T>(a: T, b: T) -> T where T: Numeric {
    if a < b { return b; }
    return a;
}

fn main() -> i32 {
    return 0;
}
```

```text
essai.sverd:2:10: error: operator '<' does not apply to 'T': none of its concepts requires it
    if a < b { return b; }
         ^
```

Il fallait `T: Ordered`.

## Des tailles en paramètre

Un paramètre peut être un entier, connu à la compilation : la taille d'un petit tableau, ou le nombre de dimensions d'une vue.

```sverd
struct Vec<T, N: isize> where T: Numeric, N > 0 { data: [N]T }

fn operator+<T, N: isize>(a: Vec<T, N>, b: Vec<T, N>) -> Vec<T, N> where T: Numeric, N > 0 {
    let mut r = a;
    for i in 0..N { r.data[i] = a.data[i] + b.data[i]; }
    return r;
}

// Pour un tableau de n'importe quel nombre de dimensions.
fn rms<R: isize>(a: View<f64, R>) -> f64 { return sqrt(sum(a * a) / a.len() as f64); }

fn main() -> i32 {
    let u = Vec { data: [1.0, 2.0, 3.0] };
    let v = u + u;
    println($"{v.data[2]}");

    let mut m = Array::<f64, 2>::new(4, 4);
    let mut c = Array::<f64, 3>::new(2, 2, 2);
    m = 3.0;
    c = 2.0;
    println($"{rms(m)} {rms(c)}");
    return 0;
}
```

```text
6
3 2
```

Quand le nombre de dimensions est un paramètre, les tailles d'un nouveau tableau se donnent ensemble, dans un `[R]isize` ; `extents(v)` rend celles d'un tableau ou d'une vue :

```sverd
// Un tableau de zéros aux tailles de `v`, plus une bordure de `w` éléments.
fn padded_size<R: isize>(v: View<f64, R>, w: isize) -> Array<f64, R> {
    let mut e = extents(v);
    for d in 0..R { e[d] += 2 * w; }
    return Array::<f64, R>::new(e);
}

fn main() -> i32 {
    let a = Array::<f64, 2>::new(3, 5);
    let b = padded_size(a, 1);
    println($"{b.extent(0)} x {b.extent(1)}");
    return 0;
}
```

```text
5 x 7
```

## Écrire un concept

Un *concept* est une liste de fonctions qu'un type doit avoir. Un type qui les a le satisfait, sans le déclarer :

```sverd
concept Field<F> {
    fn at(f: &F, x: f64, y: f64) -> f64;
}

struct Uniform { value: f64 }
fn at(f: &Uniform, x: f64, y: f64) -> f64 { return f.value; }

struct Vortex { strength: f64 }
fn at(f: &Vortex, x: f64, y: f64) -> f64 { return f.strength / (x * x + y * y + 1.0); }

fn average<F>(f: &F, n: isize) -> f64 where F: Field {
    let h = 1.0 / n as f64;
    let mut s = 0.0;
    for j in 0..n, i in 0..n { s += f.at(i as f64 * h, j as f64 * h); }
    return s / (n * n) as f64;
}

fn main() -> i32 {
    println($"{average(&Uniform { value: 2.0 }, 10)}");
    println($"{average(&Vortex { strength: 1.0 }, 10):F4}");
    return 0;
}
```

```text
2
0.6747
```

Quand les fonctions n'ont pas le bon nom, ou qu'il faut une fonction attachée au type comme `T::zero()`, un bloc `impl Concept<Type> for Type` les donne. Avec lui, ses propres nombres entrent dans les fonctions génériques, `sum` comprise :

```sverd
// Un nombre et sa dérivée : la différentiation automatique.
struct Dual { v: f64, d: f64 }

fn operator+(a: Dual, b: Dual) -> Dual { return Dual { v: a.v + b.v, d: a.d + b.d }; }
fn operator*(a: Dual, b: Dual) -> Dual { return Dual { v: a.v * b.v, d: a.d * b.v + a.v * b.d }; }
impl Zero<Dual> for Dual { fn zero() -> Dual { return Dual { v: 0.0, d: 0.0 }; } }

// 3x² + x
fn poly<T>(x: T, three: T) -> T where T: Numeric { return three * x * x + x; }

fn main() -> i32 {
    let y = poly(Dual { v: 2.0, d: 1.0 }, Dual { v: 3.0, d: 0.0 });
    println($"f(2) = {y.v}, f'(2) = {y.d}, {poly(2.0, 3.0)}");

    let mut a = Array::<Dual, 1>::new(3);
    a = Dual { v: 1.0, d: 2.0 };
    println($"{sum(a).d}");
    return 0;
}
```

```text
f(2) = 14, f'(2) = 13, 14
6
```

Pour écrire une valeur à soi dans une chaîne interpolée, c'est le même mécanisme avec le concept `Format` :

```sverd
struct Point { x: f64, y: f64 }

impl Format<Point> for Point {
    fn fmt(p: &Point, [[replaces]] out: &mut String, spec: str) {
        out.push_str($"({p.x}, {p.y})");
    }
}

fn main() -> i32 {
    let p = Point { x: 1.5, y: -2.0 };
    println($"en {p}");
    return 0;
}
```

```text
en (1.5, -2)
```

Chapitre suivant : [boucles et parallélisme](07-boucles.md).
