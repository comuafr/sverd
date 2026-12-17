# 3. Tableaux et vues

C'est le cœur du langage. Trois types :

| Type | Ce que c'est |
|---|---|
| `Array<f64, 2>` | un tableau à deux dimensions, qui possède sa mémoire |
| `View<f64, 2>` | une fenêtre sur les éléments d'un tableau, qu'on peut lire |
| `View<mut f64, 2>` | une fenêtre qu'on peut aussi écrire |

## Créer, lire, écrire

```sverd
fn main() -> i32 {
    let m = 3;
    let n = 4;
    let mut a = Array::<f64, 2>::new(m, n);     // m lignes, n colonnes, à zéro
    for j in 0..n, i in 0..m {
        a[i, j] = (10 * i + j) as f64;
    }
    println($"{a[2, 3]} {a.extent(0)} x {a.extent(1)} = {a.len()} éléments");

    let b = Array::<f64, 2>::like(a);           // de même taille
    println($"{b.extent(0)} x {b.extent(1)}, somme {sum(b)}");
    return 0;
}
```

```text
23 3 x 4 = 12 éléments
3 x 4, somme 0
```

Les indices commencent à 0. La mémoire est rendue toute seule, à la fin du bloc où le tableau est né.

**Le premier indice varie le plus vite en mémoire**, comme en Fortran et au contraire de C : `a[0, 0]`, `a[1, 0]`, `a[2, 0]`, puis `a[0, 1]`. La boucle du dedans porte donc sur le premier indice, ce que fait `for j in 0..n, i in 0..m`.

## Donner un tableau à une fonction

Une fonction prend une vue. Le tableau s'y convertit à l'appel, sans copie et sans signe particulier :

```sverd
fn fill(a: View<mut f64, 1>, v: f64) {
    for i in 0..a.len() { a[i] = v * i as f64; }
}

fn norm(a: View<f64, 1>) -> f64 {
    let mut s = 0.0;
    reduce(+: s) for x in a { s += x * x; }     // x : chaque élément
    return sqrt(s);
}

fn squares(n: isize) -> Array<f64, 1> {         // une fonction peut rendre un tableau
    let mut a = Array::<f64, 1>::new(n);
    for i in 0..n { a[i] = (i * i) as f64; }
    return a;
}

fn main() -> i32 {
    let mut a = Array::<f64, 1>::new(5);
    fill(a, 0.5);
    println($"{norm(a):F4}");
    let b = squares(4);
    println($"{b[3]}");
    return 0;
}
```

```text
2.7386
9
```

## Les sections

`a[1..3, ..]` est la vue d'une partie d'un tableau. `..` prend toute la dimension ; un indice seul la fait disparaître.

```sverd
fn show(v: View<f64, 1, Strided>) {
    for x in v { print($"{x,5}"); }
    println("");
}

fn main() -> i32 {
    let mut a = Array::<f64, 2>::new(3, 5);
    for j in 0..5, i in 0..3 { a[i, j] = (10 * i + j) as f64; }

    show(a[.., 1]);             // une colonne
    show(a[2, ..]);             // une ligne
    show(a[0, 1..4]);           // un morceau de ligne

    let block = a[1..3, 2..4];  // 2 x 2
    println($"{block[0, 0]} {block[1, 1]} {block.extent(0)} x {block.extent(1)}");

    a[.., 0] = -1.0;            // écrit dans le tableau
    show(a[.., 0]);
    return 0;
}
```

```text
    1   11   21
   20   21   22   23   24
    1    2    3
12 23 2 x 2
   -1   -1   -1
```

Les éléments d'une colonne se suivent en mémoire : c'est une `View<f64, 1>`. Ceux d'une ligne sont espacés : c'est une `View<f64, 1, Strided>`. Une fonction qui prend une `Strided` accepte les deux ; une fonction qui prend une `View<f64, 1>` est plus rapide, et le compilateur refuse de lui donner une ligne.

## Calculer sur des tableaux entiers

```sverd
fn main() -> i32 {
    let n = 5;
    let mut x = Array::<f64, 1>::new(n);
    let mut y = Array::<f64, 1>::new(n);
    for i in 0..n { x[i] = i as f64; }

    y = 1.0;                        // tous les éléments
    y = y + 2.0 * x;                // une seule boucle, aucun tableau intermédiaire
    let z = sqrt(y) - 1.0;          // un nouveau tableau
    println($"{y[4]} {z[4]}");

    println($"{sum(x * y)} {maxval(abs(z - 1.0)):F4} {count(y > 4.0)}");

    x[1..n] = x[0..n - 1];          // se recouvrent : le résultat est le bon
    println($"{x[0]} {x[1]} {x[2]} {x[3]} {x[4]}");
    return 0;
}
```

```text
9 2
70 1.0000 3
0 0 1 2 3
```

- Tout est élément par élément : `*` n'est pas le produit de matrices ([chapitre 8](08-bibliotheque.md)).
- Le membre de droite est calculé comme si tout était lu avant la première écriture.
- `sum`, `product`, `minval`, `maxval`, `any`, `all` et `count` réduisent un tableau ou une expression à une valeur.

Une fonction ordinaire ne reçoit pas une expression : il faut d'abord un tableau. Avec `[[fused]]` sur son paramètre, elle l'accepte, et chaque élément est calculé là où elle le lit :

```sverd
fn norm<R: isize>([[fused]] v: View<f64, R>) -> f64 {
    let mut s = 0.0;
    reduce(+: s) for x in v { s += x * x; }
    return sqrt(s);
}

fn main() -> i32 {
    let mut a = Array::<f64, 1>::new(4);
    let mut b = Array::<f64, 1>::new(4);
    a = 3.0;
    b = 1.0;
    println($"{norm(a)} {norm(a - b)}");    // pas de tableau pour a - b
    return 0;
}
```

```text
6 4
```

`sum` et les autres sont écrites ainsi dans la bibliothèque. Dans la fonction, un tel paramètre se parcourt, s'indexe et donne ses tailles ; il n'a pas de mémoire, donc ni section ni pointeur. Un seul `return`, à la fin.

**Attention à `a = b`** entre deux tableaux : les éléments sont copiés, et les tailles doivent être les mêmes. Après `a = b`, changer `b` ne change pas `a`.

## Choisir selon les éléments

```sverd
fn main() -> i32 {
    let mut x = Array::<f64, 1>::new(5);
    for i in 0..5 { x[i] = (i - 2) as f64; }            // -2 -1 0 1 2

    let mut r = Array::<f64, 1>::like(x);
    r = x > 0.0 ? sqrt(x) : 0.0;                        // sqrt n'est pas calculé pour x <= 0
    println($"{r[0]} {r[4]:F4} {any(x < -1.0)} {all(x < 2.0)}");

    let negative = x < 0.0;                             // un tableau de bool
    where negative { x = -x; r = 1.0; } else { r = 2.0; }
    println($"{x[0]} {r[0]} {r[4]}");
    return 0;
}
```

```text
0 1.4142 true false
2 1 2
```

Pour appliquer une de ses fonctions à chaque élément, on la déclare `[[elemental]]` :

```sverd
[[elemental]] fn clamp(x: f64, lo: f64, hi: f64) -> f64 { return min(max(x, lo), hi); }

fn main() -> i32 {
    let mut x = Array::<f64, 1>::new(4);
    for i in 0..4 { x[i] = i as f64; }
    x = clamp(x, 0.5, 2.5);
    println($"{x[0]} {x[1]} {x[2]} {x[3]}");
    return 0;
}
```

```text
0.5 1 2 2.5
```

## Un exemple complet : la chaleur dans une plaque

Chaque point prend la moyenne de ses quatre voisins ; un bord est chaud. Deux vues s'échangent leur rôle à chaque pas, sans rien copier :

```sverd
fn relax(old: View<f64, 2>, new: View<mut f64, 2>) {
    let m = old.extent(0);
    let n = old.extent(1);
    parallel for j in 1..n - 1, i in 1..m - 1 {
        new[i, j] = 0.25 * (old[i - 1, j] + old[i + 1, j] + old[i, j - 1] + old[i, j + 1]);
    }
}

fn main() -> i32 {
    let n = 32;
    let mut a = Array::<f64, 2>::new(n, n);
    a[0, ..] = 100.0;
    let mut b = clone(&a);          // une vraie copie

    let mut front = a.view_mut();
    let mut back = b.view_mut();
    for step_count in 0..2000 {
        relax(front, back);
        swap(&mut front, &mut back);
    }
    println($"au centre : {front[n / 2, n / 2]:F3}");
    return 0;
}
```

```text
au centre : 23.655
```

`parallel for` affirme que les tours de la boucle sont indépendants ([chapitre 7](07-boucles.md)). `clone(&a)` fait un second tableau ; `swap` échange les deux vues.

## Les petits tableaux

`[N]T` est un tableau dont la taille est connue à la compilation. Il vit sur la pile et se copie comme un nombre.

```sverd
fn main() -> i32 {
    let w = [0.25, 0.5, 0.25];          // [3]f64
    let mut t: [4]isize = [7; 4];       // quatre fois 7
    t[2] = 0;
    let u = t;                          // une copie
    println($"{w[1]} {u[2]} {u[3]}");
    return 0;
}
```

```text
0.5 0 7
```

Chapitre suivant : [structs, enums et erreurs](04-structs.md).
