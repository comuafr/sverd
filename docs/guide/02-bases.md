# 2. Les bases

## Variables et nombres

| Types | |
|---|---|
| `f64`, `f32` | nombres à virgule |
| `isize` | l'entier des indices et des tailles, 64 bits, signé |
| `i8` `i16` `i32` `i64`, `u8` `u16` `u32` `u64` `usize` | les autres entiers, signés et non signés |
| `bool` | `true`, `false` |
| `complex<f64>`, `complex<f32>` | nombres complexes |
| `str`, `String` | textes |

Le type se déduit de la valeur, ou s'écrit après le nom. Un entier sans autre indication est un `isize`, un nombre à virgule un `f64` ; un suffixe ou le contexte en décide autrement.

```sverd
const G: f64 = 9.81;            // une constante, connue à la compilation

fn main() -> i32 {
    let a = 3;                  // isize
    let b: i32 = 3;             // i32, par le type écrit
    let c = 3u8;                // u8, par le suffixe
    let x = 2.5;                // f64
    let y: f32 = 2.5;           // f32

    let total = a as f64 + b as f64 + c as f64;
    let half = 7 / 2;           // division entière : 3
    let rest = -7 % 3;          // du signe de -7 : -1
    let z = complex(1.0, 2.0) * complex(0.0, 1.0);

    println($"{total} {x + y as f64} {half} {rest}");
    println($"z = {z.re} + {z.im} i, module {modulus(z):F3}");
    println($"chute en 2 s : {G * 2.0 * 2.0 / 2.0} m");
    return 0;
}
```

```text
9 5 3 -1
z = -2 + 1 i, module 2.236
chute en 2 s : 19.62 m
```

Aucune conversion entre nombres n'est implicite : `as` la demande. `x as isize` coupe les décimales.

Les fonctions mathématiques sont toujours là : `sqrt`, `exp`, `log`, `log10`, `sin`, `cos`, `atan2`, `tanh`, `pow`, `abs`, `min`, `max`, `floor`, `round`, `hypot`, `fma`, `erf`... `atan2(y, x)` prend l'ordonnée d'abord, comme en C et en Fortran. Un programme qui déclare une fonction de même nom a la sienne.

## Conditions et boucles

```sverd
fn main() -> i32 {
    let mut evens = 0;
    for i in 0..10 {            // 0, 1, ..., 9
        if i % 2 == 1 { continue; }
        evens += 1;
    }

    let mut power = 1;
    while power < 1000 { power *= 2; }

    for k in 5..=1 step -2 {    // 5, 3, 1 : les bornes comprises, à rebours
        print($"{k} ");
    }

    let kind = power > 500 ? "grand" : "petit";
    println($"| {evens} {power} {kind}");

    // Deux indices, une seule boucle écrite : j est la boucle du dehors.
    for j in 0..2, i in 0..3 { print($"({i}, {j}) "); }
    println("");
    return 0;
}
```

```text
5 3 1 | 5 1024 grand
(0, 0) (1, 0) (2, 0) (0, 1) (1, 1) (2, 1) 
```

`a..b` s'arrête avant `b`, `a..=b` le comprend. Le compteur d'une boucle ne se modifie pas dans son corps. Les accolades sont obligatoires, les parenthèses autour de la condition inutiles.

## Fonctions

```sverd
fn area(width: f64, height: f64) -> f64 {
    return width * height;
}

// Le même nom, d'autres paramètres : c'est permis.
fn area(side: f64) -> f64 { return area(side, side); }

// Une fonction sans `->` ne rend rien.
fn show(label: str, value: f64) {
    println($"{label,-8}{value,8:F2}");
}

fn main() -> i32 {
    show("plan", area(2.0, 3.5));
    show("carré", area(1.5));
    return 0;
}
```

```text
plan        7.00
carré       2.25
```

Les arguments sont passés par valeur. Pour qu'une fonction modifie une variable de l'appelant, elle prend une *référence*, et l'appel le montre :

```sverd
fn advance(x: &mut f64, v: &f64, dt: f64) {
    *x += *v * dt;
}

fn main() -> i32 {
    let mut x = 1.0;
    let v = 3.0;
    advance(&mut x, &v, 0.5);
    println($"{x}");
    return 0;
}
```

```text
2.5
```

`&T` se lit, `&mut T` se lit et s'écrit, `*r` est ce que la référence désigne. Le [chapitre 5](05-propriete.md) dit ce qui est permis.

Une `const fn` peut aussi être calculée par le compilateur, pour une constante ou la taille d'un petit tableau :

```sverd
const fn factorial(n: isize) -> isize { return n <= 1 ? 1 : n * factorial(n - 1); }

const TERMS: isize = factorial(4);

fn main() -> i32 {
    let weights: [TERMS]f64 = [1.0; TERMS];
    println($"{TERMS} {weights[TERMS - 1]}");
    return 0;
}
```

```text
24 1
```

## Écrire des nombres

Dans une chaîne interpolée, après l'expression : `,largeur` puis `:format`. Une largeur négative cale à gauche.

```sverd
fn main() -> i32 {
    let x = 1234.56789;
    println($"[{x}] [{x:F2}] [{x:E3}] [{x,12:F1}] [{42,6}] [{42,-6}] [{255:X}]");
    println($"accolades : {{}}");
    return 0;
}
```

```text
[1234.56789] [1234.57] [1.235E+03] [      1234.6] [    42] [42    ] [FF]
accolades : {}
```

## Passer une fonction

Une fonction peut en recevoir une autre. Une *lambda* s'écrit sur place ; entre crochets, ce qu'elle prend autour d'elle.

```sverd
fn integrate<F>(f: F, a: f64, b: f64, n: isize) -> f64 where F: fn(f64) -> f64 {
    let h = (b - a) / n as f64;
    let mut s = 0.0;
    reduce(+: s) for i in 0..n {
        s += f(a + (i as f64 + 0.5) * h);
    }
    return s * h;
}

fn square(x: f64) -> f64 { return x * x; }

fn main() -> i32 {
    let k = 3.0;
    let by_name = integrate(square, 0.0, 1.0, 1000);
    let by_lambda = integrate([k](x: f64) -> f64 { return k * x * x; }, 0.0, 1.0, 1000);
    println($"{by_name:F4} {by_lambda:F4}");
    return 0;
}
```

```text
0.3333 1.0000
```

`[k]` copie `k`, `[&k]` le lit par référence, `[&mut k]` le modifie. `integrate` est compilée exprès pour chaque fonction qu'on lui donne : l'appel de `f` ne coûte rien de plus que son corps. Le `<F>` est un paramètre de type ([chapitre 6](06-generiques.md)).

Chapitre suivant : [les tableaux](03-tableaux.md).
