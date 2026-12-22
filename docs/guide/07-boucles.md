# 7. Boucles et parallélisme

## `reduce` : accumuler

L'ordre des additions change l'arrondi d'une somme, donc le compilateur respecte celui d'une boucle `for` ordinaire, et ne peut pas en calculer plusieurs à la fois. `reduce` dit que l'ordre n'importe pas pour les variables nommées :

```sverd
fn main() -> i32 {
    let n = 1000;
    let mut x = Array::<f64, 1>::new(n);
    for i in 0..n { x[i] = sin(0.01 * i as f64); }

    let mut s = 0.0;
    let mut lo = x[0];
    let mut hi = x[0];
    reduce(+: s) reduce(min: lo) reduce(max: hi) for i in 0..n {
        s += x[i];
        lo = min(lo, x[i]);
        hi = max(hi, x[i]);
    }
    println($"{s:F6} {lo:F4} {hi:F4}");
    println($"{sum(x):F6} {minval(x):F4} {maxval(x):F4}");
    return 0;
}
```

```text
184.177631 -1.0000 1.0000
184.177631 -1.0000 1.0000
```

Les opérations sont `+ * min max & | ^ && ||`. Pour un cas simple, `sum`, `minval` et les autres font la même chose.

## `parallel for` : des tours indépendants

`parallel for` affirme que les tours de la boucle peuvent se faire dans n'importe quel ordre, ou en même temps. C'est le `do concurrent` de Fortran.

```sverd
fn blur(a: View<f64, 2>, b: View<mut f64, 2>) {
    parallel for j in 1..a.extent(1) - 1, i in 1..a.extent(0) - 1 {
        let cross = a[i - 1, j] + a[i + 1, j] + a[i, j - 1] + a[i, j + 1];
        b[i, j] = 0.5 * a[i, j] + 0.125 * cross;
    }
}

fn energy(a: View<f64, 2>) -> f64 {
    let mut e = 0.0;
    parallel reduce(+: e) for j in 0..a.extent(1), i in 0..a.extent(0) {
        e += a[i, j] * a[i, j];
    }
    return e;
}

fn main() -> i32 {
    let n = 64;
    let mut a = Array::<f64, 2>::new(n, n);
    let mut b = Array::<f64, 2>::new(n, n);
    a[n / 2, n / 2] = 8.0;
    blur(a, b);
    println($"{energy(a)} {energy(b)}");
    return 0;
}
```

```text
64 20
```

Le compilateur contrôle une partie de l'affirmation : une variable du dehors ne peut pas être modifiée, sauf dans un `reduce`.

<!-- refused -->
```sverd
fn main() -> i32 {
    let mut count_big = 0;
    parallel for i in 0..100 {
        if i > 50 { count_big += 1; }
    }
    return 0;
}
```

```text
essai.sverd:4:21: error: cannot write to 'count_big' in a 'parallel for': it is declared outside the loop, whose iterations may run in any order
        if i > 50 { count_big += 1; }
                    ^
```

Il ne contrôle pas que deux tours n'écrivent pas le même élément, comme dans `y[index[i]] += x[i]`, ni qu'un tour ne lit pas ce qu'un autre écrit, comme dans `a[i + 1] = a[i] + 1.0` : c'est au programme de ne pas écrire `parallel` dans ces cas ([chapitre 11](11-garanties.md)). `break`, `return` et `try` sont interdits dans ces boucles ; `if` suffit à sauter un tour.

## Les threads

Sans option, `parallel for` sert à vectoriser, sur un seul cœur. Avec `-fthreads`, la première boucle est aussi partagée entre les cœurs ; quand elle est trop courte pour eux (trois canaux d'une image), les boucles suivantes du nid se partagent avec elle, sauf la plus interne. Le source est le même :

```bash
sverdc -O3 -march=native -fthreads essai.sverd -o essai
OMP_NUM_THREADS=8 ./essai
```

Une boucle trop petite pour que cela vaille la peine reste sur un seul cœur.

<!-- sverdc: -O2 -fthreads -->
```sverd
import random;

// Chaque tour a sa propre suite de nombres au hasard : le résultat ne dépend
// pas du nombre de threads.
fn main() -> i32 {
    let blocks = 64;
    let per_block = 10000;
    let seed = random::Rng::seeded(42u64);
    let mut hits = 0;
    parallel reduce(+: hits) for b in 0..blocks {
        let mut r = seed.stream(b);
        let mut h = 0;
        for k in 0..per_block {
            let x = r.uniform();
            let y = r.uniform();
            if x * x + y * y < 1.0 { h += 1; }
        }
        hits += h;
    }
    println($"pi ~ {4.0 * hits as f64 / (blocks * per_block) as f64:F3}");
    return 0;
}
```

```text
pi ~ 3.142
```

## Écrire une boucle rapide

1. **Le premier indice au-dedans** : `for j in 0..n, i in 0..m { a[i, j] ... }`. Dans l'autre sens, chaque accès saute en mémoire. Pour un `parallel for` sans `reduce`, `-O3` remet lui-même les boucles dans cet ordre, puisque l'ordre des tours y est libre ; une boucle ordinaire reste comme elle est écrite.
2. **Prendre des `View<f64, 1>` ou `View<f64, 2>`**, pas des `Strided`, quand les données se suivent.
3. **`parallel for` ou `reduce`** dès que c'est vrai.
4. **Écrire une seule expression de tableaux** plutôt que plusieurs : `y = a * x + b` est une boucle, sans tableau intermédiaire. Écrites à la suite, `let t = a * x; y = t + b;` deviennent aussi une seule boucle à `-O3`, mais `t` reste un tableau, créé et rempli. De même un stencil qui lit les voisins de ce qui vient d'être calculé, `e[1..n-1] = t[0..n-2] + t[2..n];` : il est fait par blocs, juste derrière le calcul de `t`.
5. **Garder ses tableaux** d'un pas de temps à l'autre et échanger des vues avec `swap`, plutôt que d'en créer à chaque tour.
6. Compiler avec **`-O3 -march=native`**. Sans `-march`, le programme marche sur toute machine mais n'utilise pas les instructions récentes de la sienne.

Les options qui disent ce que fait le compilateur : `-Wtemporary` signale une affectation qui a besoin d'un tableau caché, `-Warray-copy` un `a = b` qui copie un tableau entier, `-S` écrit l'assembleur.

`-fveclib=libmvec` vectorise aussi les boucles qui appellent `exp`, `log`, `sin` ou `cos` (avec la glibc, sur x86-64) ; les autres fonctions, comme `tanh` ou `erf`, y sont appelées élément par élément. Le dernier chiffre du résultat peut changer.

Une fonction `[[pure]]` promet de ne rien modifier, et le compilateur le vérifie ; ses appels peuvent alors être sortis d'une boucle ou fusionnés.

Chapitre suivant : [la bibliothèque](08-bibliotheque.md).
