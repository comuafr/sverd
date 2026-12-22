# 1. Premiers pas

## Installer

Sur Linux, avec un compilateur C (`gcc` ou `clang`), télécharger l'archive de sa machine depuis les [versions publiées](https://github.com/comuafr/sverd/releases), puis :

```bash
mkdir -p ~/.local && tar -xf sverd-*-linux-$(uname -m).tar.xz -C ~/.local --strip-components=1
sverdc --version
```

`~/.local/bin` doit être dans le `PATH`. Pour les couleurs, les erreurs à la frappe et l'autocomplétion dans Vim, VS Code et d'autres, voir [`editors/README.md`](https://github.com/comuafr/sverd/blob/main/editors/README.md).

## Un premier programme

Dans un fichier `essai.sverd` :

```sverd
fn main() -> i32 {
    let name = "Sverd";
    println($"Bonjour, {name} !");
    return 0;
}
```

```bash
sverdc essai.sverd -o essai
./essai
```

```text
Bonjour, Sverd !
```

Un programme commence par `main`, qui rend un `i32` : 0 quand tout va bien. `let` nomme une valeur. `$"..."` est une chaîne *interpolée* : ce qui est entre accolades est calculé puis écrit. `println` est toujours là, sans rien importer.

## Un programme qui calcule

L'intégrale de 4 / (1 + x²) entre 0 et 1 vaut pi. On la calcule par la méthode des rectangles :

```sverd
fn main() -> i32 {
    let n = 1000000;
    let h = 1.0 / n as f64;
    let mut s = 0.0;
    reduce(+: s) for i in 0..n {
        let x = (i as f64 + 0.5) * h;
        s += 4.0 / (1.0 + x * x);
    }
    println($"pi = {s * h:F6}");
    return 0;
}
```

```text
pi = 3.141593
```

Ce qu'il faut y voir :

- `let mut` nomme une variable qui change ; sans `mut`, elle ne change pas.
- `i as f64` : une conversion entre nombres s'écrit toujours. `i * h` serait une erreur.
- `reduce(+: s) for` est une boucle qui additionne dans `s`. Le dire permet au compilateur de calculer plusieurs termes à la fois. Une boucle `for` ordinaire donnerait le même nombre, à l'arrondi près, plus lentement ([chapitre 7](07-boucles.md)).
- `{s * h:F6}` écrit six chiffres après la virgule.

## Les options à connaître

| Commande | Effet |
|---|---|
| `sverdc p.sverd -o p` | compile et lie, optimisé (`-O2`) |
| `sverdc -O0 p.sverd -o p` | avec les contrôles : bornes des tableaux, débordements, divisions par zéro, paramètres qui se chevauchent |
| `sverdc -O3 -march=native p.sverd -o p` | au plus rapide, pour cette machine seulement |
| `sverdc -O2 -fchecks p.sverd -o p` | optimisé, en gardant les contrôles |
| `sverdc -fthreads p.sverd -o p` | partage les `parallel for` entre les cœurs |
| `sverdc -g p.sverd -o p` | avec les lignes du source pour un débogueur |

La bonne habitude : écrire et essayer avec `-O0`, calculer avec `-O3 -march=native`.

## Quand le programme a une erreur

Le compilateur dit où et pourquoi :

<!-- refused -->
```sverd
fn main() -> i32 {
    let n = 10;
    let x = n * 0.5;
    n = 11;
    return 0;
}
```

```text
essai.sverd:3:15: error: operands of '*' have different types 'isize' and 'f64'
    let x = n * 0.5;
              ^
essai.sverd:4:5: error: cannot assign to 'n', which is not declared 'mut'
    n = 11;
    ^
essai.sverd:2:9: note: declared here
    let n = 10;
        ^
```

Et avec les contrôles de `-O0`, une erreur qui ne se voit qu'à l'exécution arrête le programme à l'endroit fautif, au lieu de le laisser continuer avec un faux résultat :

<!-- panics -->
```sverd
fn main() -> i32 {
    let mut a = Array::<f64, 1>::new(10);
    for i in 0..11 {
        a[i] = i as f64;
    }
    return 0;
}
```

```text
essai.sverd:4:11: panic: index 10 is out of bounds for extent 10
```

C'est un *panic*. Sans les contrôles (`-O2`, `-O3`), ce programme écrirait en dehors du tableau, comme en C ou en Fortran : d'où l'intérêt d'essayer d'abord avec `-O0`.

Chapitre suivant : [les bases](02-bases.md).
