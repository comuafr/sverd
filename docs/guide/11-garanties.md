# 11. Ce que le langage garantit

Un programme sans `unsafe` peut se tromper de trois façons. Le compilateur refuse certaines erreurs. D'autres sont contrôlées pendant l'exécution, quand le programme est compilé avec les contrôles (`-O0`, ou `-fchecks` à tout niveau). Les dernières ne sont contrôlées nulle part : c'est au programme de les éviter. Une erreur qu'aucun contrôle n'arrête a un **comportement indéfini** : le programme peut écrire un résultat faux, s'arrêter, ou sembler marcher. La faute ne se voit souvent qu'à `-O2`, parce que l'optimiseur a supposé qu'elle n'arrivait pas.

Ce chapitre dit dans quelle catégorie tombe chaque erreur. La règle pratique est celle du [chapitre 1](01-premiers-pas.md) : écrire et essayer avec `-O0`, calculer avec `-O3`.

## Ce que le compilateur refuse

Ces erreurs n'arrivent jamais dans un programme compilé :

- lire une valeur déplacée ou une variable sans valeur ;
- garder une référence ou une vue plus longtemps que ce qu'elle désigne : la rendre d'une fonction qui possède le tableau, ou s'en servir après que le tableau a été remplacé ou a grandi ;
- passer à une fonction deux arguments qui se chevauchent quand l'un est écrit, même quand les vues passent par un struct ;
- écrire, dans un `parallel for`, une variable déclarée hors de la boucle ;
- envoyer une référence ou une vue à un autre thread par un `Channel` ;
- convertir un entier en enum.

Le compilateur suit chaque vue jusqu'au tableau d'où elle vient, même rangée dans un struct :

<!-- refused -->
```sverd
struct Out { lo: View<mut f64, 1> }

fn shift(w: Out, x: View<f64, 1>) {
    for i in 0..x.len() { w.lo[i] = x[i] + 1.0; }
}

fn main() -> i32 {
    let mut a = Array::<f64, 1>::new(64);
    let w = Out { lo: a[1..64] };
    shift(w, a[0..63]);
    return 0;
}
```

```text
essai.sverd:10:15: error: arguments 1 and 2 may overlap: both refer to 'a' and one of them is mutable
    shift(w, a[0..63]);
              ^
essai.sverd:10:11: note: if they cannot overlap, make the call in an 'unsafe' block
    shift(w, a[0..63]);
          ^
```

## Ce que les contrôles arrêtent

Avec les contrôles, ces erreurs arrêtent le programme sur un panic qui dit où et pourquoi. Sans eux (`-O1` à `-O3` sans `-fchecks`), elles ont un comportement indéfini, comme en Fortran :

| Erreur | Exemple |
|---|---|
| indice hors du tableau | `a[n]` |
| section ou coupe hors du tableau | `a[0..n + 1]`, `a.split_at(n + 1)` |
| débordement d'un entier signé | `n + 1` quand `n` est le plus grand `i32` |
| division entière par zéro, ou du plus petit entier par -1 | `x / 0`, `-2147483648 / -1` en `i32` |
| décalage d'au moins la largeur du type, ou négatif | `1 << 32` sur un `i32` |
| flottant converti en un entier qui ne le contient pas, ou NaN | `1e20 as i32` |
| deux paramètres d'une fonction qui se chevauchent alors que l'un est écrit | vues venues de C ou d'`unsafe` |

Les entiers non signés ne débordent pas : leur calcul se fait modulo 2ⁿ.

<!-- panics -->
```sverd
fn grows(n: i32) -> bool { return n + 1 > n; }

fn main() -> i32 {
    println($"{grows(2147483647)}");
    return 0;
}
```

```text
essai.sverd:1:37: panic: integer overflow
```

Compilé à `-O2`, ce programme écrit `true` : l'optimiseur a remplacé `n + 1 > n` par `true`, ce qui est juste pour tout `n` qui ne déborde pas.

## Ce qui est toujours contrôlé

La bibliothèque contrôle ce qu'elle reçoit, quelles que soient les options. Les panics suivants arrivent aussi à `-O3` :

- une taille négative passée à `Array::new` ;
- une taille en octets qui déborde ;
- une coupe d'un `str` au milieu d'un caractère ;
- `unwrap` d'un `None` ou d'un `Err`.

## Ce qui n'est contrôlé nulle part

- **Les tours d'un `parallel for` doivent être indépendants.** Deux tours ne doivent pas écrire le même élément, comme dans `y[index[i]] += x[i]`. Un tour ne doit pas non plus lire ce qu'un autre écrit, comme dans `a[i + 1] = a[i] + 1.0`. Le compilateur croit le programme sur parole : il vectorise et partage les tours entre les threads sans vérifier. Sur un tableau de 1 000 zéros, cette seconde boucle laisse 999 dans le dernier élément à `-O0`, et 4 à `-O2`. Dans le doute, une boucle `for` ordinaire est toujours juste.
- **La pile n'est pas illimitée.** Une récursion trop profonde arrête le programme (`Segmentation fault`). Un tableau local `[N]T` est sur la pile, et le compilateur avertit au-delà de 1 Mio ; un `Array` est sur le tas et n'a pas cette limite.
- **`minval` et `maxval` d'un tableau vide**, pour un type du programme qui n'a pas de plus grande valeur : panic avec les contrôles, comportement indéfini sans. Pour les nombres du langage, `minval` rend le plus grand nombre du type (l'infini pour un flottant) et `maxval` le plus petit.

## Un défaut connu

Une fonction peut faire d'un struct le détenteur d'une vue sur lui-même. `setv` ci-dessous est accepté, alors que le même code écrit dans `main` serait refusé :

```text
struct H { arr: Array<f64, 1>, v: View<f64, 1> }
fn setv(h: &mut H) { h.v => h.arr.view(); }
```

Après `setv(&mut h)`, remplacer `h.arr` libère le bloc que `h.v` lit encore : la vue lit alors la mémoire d'un autre tableau. C'est un défaut du compilateur, pas du langage, et il sera corrigé. D'ici là, il ne faut pas ranger dans un struct une vue sur un autre champ du même struct.

## Ce qui sort du langage

`unsafe`, `View::from_raw`, les pointeurs bruts et le code C ou Fortran appelé sont hors de ces garanties. Dans un bloc `unsafe`, c'est le programme qui promet ce que le compilateur ne peut pas vérifier : qu'un pointeur désigne bien les éléments annoncés, et que deux vues passées à une fonction ne se chevauchent pas. Le contrôle des paramètres qui se chevauchent arrête encore, avec les contrôles, deux vues qui se chevauchent passées à une fonction Sverd.
