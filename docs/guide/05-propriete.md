# 5. Propriété et références

Sverd n'a pas de ramasse-miettes et ne demande pas de libérer la mémoire. Trois règles suffisent.

## Un tableau a un seul propriétaire

Un `Array`, une `List`, une `String` ou un fichier ouvert appartient à une variable. Quand elle disparaît, à la fin de son bloc, il est libéré. Le donner à une autre variable, ou à une fonction qui le prend par valeur, le *déplace* :

<!-- refused -->
```sverd
fn main() -> i32 {
    let a = Array::<f64, 1>::new(3);
    let b = a;                  // b est le nouveau propriétaire
    println($"{b.len()} {a.len()}");
    return 0;
}
```

```text
essai.sverd:4:26: error: use of 'a' after it was moved
    println($"{b.len()} {a.len()}");
                         ^
essai.sverd:3:13: note: moved here
    let b = a;                  // b est le nouveau propriétaire
            ^
```

Pour avoir deux tableaux, on le demande : `let b = clone(&a);`. Les nombres, les structs faits de nombres, les vues et les `[N]T` ne se déplacent pas : ils se copient.

Le plus souvent la question ne se pose pas, parce qu'une fonction prend une *vue* : le tableau reste à l'appelant.

| La fonction prend | Elle peut | L'appelant |
|---|---|---|
| `View<f64, 1>` | lire les éléments | garde son tableau |
| `View<mut f64, 1>` | lire et écrire les éléments | garde son tableau |
| `&S`, `&mut S` | lire, ou modifier, un struct | garde son struct |
| `Array<f64, 1>` | tout, et le garder | ne l'a plus |

## Un struct qui possède

Un struct qui contient un tableau le possède : il se déplace et se libère avec lui, sans rien écrire.

```sverd
struct Grid { nx: isize, ny: isize, data: Array<f64, 2> }

impl Grid {
    fn new(nx: isize, ny: isize) -> Grid {
        return Grid { nx: nx, ny: ny, data: Array::<f64, 2>::new(nx, ny) };
    }
}

fn fill(g: &mut Grid, v: f64) { g.data = v; }

fn mean(g: &Grid) -> f64 { return sum(g.data) / (g.nx * g.ny) as f64; }

fn main() -> i32 {
    let mut g = Grid::new(8, 4);
    g.fill(1.5);
    println($"{g.mean()}");
    return 0;
}                               // g disparaît ici, et sa mémoire avec lui
```

```text
1.5
```

Pour faire autre chose à la disparition d'une valeur, on écrit son destructeur, `fn drop(x: &mut T)`. Il est appelé partout où la valeur disparaît, y compris par un `return` ou un `try` :

```sverd
struct Timer { name: str }

fn drop(t: &mut Timer) { println($"fin de {t.name}"); }

fn work(stop: bool) {
    let a = Timer { name: "a" };
    let b = Timer { name: "b" };
    if stop { return; }
    println("travail");
}

fn main() -> i32 {
    work(false);
    work(true);
    return 0;
}
```

```text
travail
fin de b
fin de a
fin de b
fin de a
```

## Qui écrit est seul

Pendant un appel, ce qu'une fonction écrit par un de ses paramètres n'est visible par aucun autre. C'est la règle des arguments de Fortran. Elle permet au compilateur de garder des valeurs dans les registres et de vectoriser les boucles sans rien vérifier.

Quand l'appel la viole à coup sûr, il est refusé :

<!-- refused -->
```sverd
fn smooth(x: View<f64, 1>, y: View<mut f64, 1>) {
    for i in 1..x.len() - 1 { y[i] = (x[i - 1] + x[i] + x[i + 1]) / 3.0; }
}

fn main() -> i32 {
    let mut a = Array::<f64, 1>::new(10);
    smooth(a, a);
    return 0;
}
```

```text
essai.sverd:7:15: error: arguments 1 and 2 may overlap: both refer to 'a' and one of them is mutable
    smooth(a, a);
              ^
essai.sverd:7:12: note: if they cannot overlap, make the call in an 'unsafe' block
    smooth(a, a);
           ^
```

Deux parties distinctes d'un même tableau sont permises quand le compilateur voit qu'elles ne se touchent pas : `f(a[..k], a[k..])`, `f(m[.., 0], m[.., 1])`. Sinon, `split_at` coupe une vue en deux moitiés séparées :

```sverd
fn add(x: View<f64, 1>, y: View<mut f64, 1>) { y = y + x; }

fn main() -> i32 {
    let n = 6;
    let mut a = Array::<f64, 1>::new(n);
    for i in 0..n { a[i] = i as f64; }

    add(a[..3], a[3..]);
    let halves = a.split_at(3);
    add(halves.left, halves.right);
    println($"{a[3]} {a[4]} {a[5]}");
    return 0;
}
```

```text
3 6 9
```

Ce que le compilateur ne voit pas (deux vues faites dans `unsafe` ou venues de C sur la même mémoire) reste de la responsabilité du programme ; le [chapitre 11](11-garanties.md) fait la liste de ce qui est vérifié et de ce qui ne l'est pas. Avec les contrôles (`-O0` ou `-fchecks`), le programme le vérifie à l'exécution, à l'entrée de chaque fonction : deux paramètres qui se chevauchent alors que l'un est écrit arrêtent le programme. `-fno-check-alias` retire ce seul contrôle, `-fcheck-alias` le garde sans les autres.

## Une référence ne survit pas à ce qu'elle désigne

Une vue ou une référence sur une variable locale ne sort pas de la fonction :

<!-- refused -->
```sverd
fn ramp(n: isize) -> View<f64, 1> {
    let mut a = Array::<f64, 1>::new(n);
    for i in 0..n { a[i] = i as f64; }
    return a.view();            // a disparaît ici
}

fn main() -> i32 {
    return 0;
}
```

```text
essai.sverd:4:12: error: cannot return a view of the local variable 'a'
    return a.view();            // a disparaît ici
           ^
```

La bonne réponse est de rendre le tableau lui-même, `-> Array<f64, 1>` : il est déplacé, aucun élément n'est copié.

De même, une vue prise sur un tableau n'est plus utilisable quand le tableau a été remplacé :

<!-- refused -->
```sverd
fn main() -> i32 {
    let mut l = List::<f64>::new();
    l.push(1.0);
    let v = l.view();
    l.push(2.0);                // peut déplacer les éléments en mémoire
    println($"{v[0]}");
    return 0;
}
```

```text
essai.sverd:6:16: error: use of 'v' after 'l', which it refers to, was assigned
    println($"{v[0]}");
               ^
essai.sverd:5:5: note: assigned here
    l.push(2.0);                // peut déplacer les éléments en mémoire
    ^
```

Une fonction qui remplace ce qu'un paramètre possède le déclare : `[[replaces]]`. C'est ce que fait `push`.

```sverd
fn extended(old: View<f64, 1>, n: isize) -> Array<f64, 1> {
    let mut a = Array::<f64, 1>::new(n);
    a[..old.len()] = old;
    return a;
}

fn double_size([[replaces]] a: &mut Array<f64, 1>) {
    *a = extended(*a, 2 * a.len());
}

fn main() -> i32 {
    let mut a = Array::<f64, 1>::new(3);
    a[2] = 7.0;
    double_size(&mut a);
    println($"{a.len()} {a[2]} {a[5]}");
    return 0;
}
```

```text
6 7 0
```

Un tableau change de taille en recevant **le résultat d'un appel**, comme ici. Entre deux variables, `a = b` copie les éléments ([chapitre 3](03-tableaux.md)) et demande la même taille.

## `unsafe`

Un bloc `unsafe { ... }` permet ce que le compilateur ne peut pas vérifier : appeler du C ou du Fortran, suivre un pointeur `*T`, passer deux arguments qu'il croit superposés. Dans ce bloc, c'est le programme qui répond de la règle. Un calcul ordinaire n'en a pas besoin.

Chapitre suivant : [génériques et concepts](06-generiques.md).
