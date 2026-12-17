# 4. Structs, enums et erreurs

## Structs

```sverd
struct Particle { x: f64, v: f64, mass: f64 }

impl Particle {
    fn at(x: f64) -> Particle {
        return Particle { x: x, v: 0.0, mass: 1.0 };
    }
}

fn energy(p: &Particle) -> f64 { return 0.5 * p.mass * p.v * p.v; }

fn push(p: &mut Particle, force: f64, dt: f64) {
    p.v += force / p.mass * dt;
    p.x += p.v * dt;
}

fn main() -> i32 {
    let mut p = Particle::at(1.0);
    p.push(2.0, 0.5);               // la même chose que push(&mut p, 2.0, 0.5)
    println($"x = {p.x}, énergie {p.energy()}");
    return 0;
}
```

```text
x = 1.5, énergie 0.5
```

- Un struct n'a que des champs. Il n'y a ni classe ni héritage.
- `x.f(y)` est une autre écriture de `f(x, y)`, pour toute fonction. Le premier argument est passé par référence s'il le faut.
- Un bloc `impl` range des fonctions sous le nom du type : `Particle::at(1.0)`.

Les opérateurs se définissent comme des fonctions :

```sverd
struct Vec2 { x: f64, y: f64 }

fn operator+(a: Vec2, b: Vec2) -> Vec2 { return Vec2 { x: a.x + b.x, y: a.y + b.y }; }
fn operator*(k: f64, a: Vec2) -> Vec2 { return Vec2 { x: k * a.x, y: k * a.y }; }

fn main() -> i32 {
    let a = Vec2 { x: 1.0, y: 2.0 };
    let b = a + 0.5 * a;
    println($"({b.x}, {b.y})");
    return 0;
}
```

```text
(1.5, 3)
```

## Enums et `match`

Un enum est une valeur parmi plusieurs formes, chacune avec ce qu'elle porte. `match` les distingue, et le compilateur exige qu'on les traite toutes.

```sverd
enum Shape {
    Empty,
    Circle(f64),
    Rect(f64, f64),
}

fn area(s: Shape) -> f64 {
    match s {
        Shape::Empty => { return 0.0; }
        Shape::Circle(r) => { return 3.141592653589793 * r * r; }
        Shape::Rect(w, h) => { return w * h; }
    }
}

fn name(code: isize) -> str {
    match code {
        0 => { return "zéro"; }
        1 => { return "un"; }
        _ => { return "autre"; }
    }
}

fn main() -> i32 {
    println($"{area(Shape::Empty)} {area(Shape::Circle(1.0)):F3} {area(Shape::Rect(2.0, 3.0))}");
    println($"{name(1)} {name(7)}");
    return 0;
}
```

```text
0 3.142 6
un autre
```

Oublier une forme est une erreur :

<!-- refused -->
```sverd
enum Boundary { Periodic, Fixed(f64) }

fn value(b: Boundary) -> f64 {
    match b {
        Boundary::Fixed(v) => { return v; }
    }
}

fn main() -> i32 {
    return 0;
}
```

```text
essai.sverd:4:5: error: this match has no arm for 'Boundary::Periodic': add it, or a '_' arm
    match b {
    ^
```

`match` est une instruction, pas une valeur : `let x = match ...` ne s'écrit pas.

## Quand il n'y a pas de réponse : `Option`

`Option<T>` est `Option::Some(valeur)` ou `Option::None`. Il n'y a pas de pointeur nul, ni de valeur spéciale comme -1 à ne pas oublier.

```sverd
fn find(a: View<f64, 1>, wanted: f64) -> Option<isize> {
    for i in 0..a.len() {
        if a[i] == wanted { return Option::Some(i); }
    }
    return Option::None;
}

fn main() -> i32 {
    let mut a = Array::<f64, 1>::new(4);
    for i in 0..4 { a[i] = 0.5 * i as f64; }

    match find(a, 1.0) {
        Option::Some(i) => { println($"trouvé en {i}"); }
        Option::None => { println("absent"); }
    }
    println($"{unwrap_or(find(a, 9.0), -1)}");
    return 0;
}
```

```text
trouvé en 2
-1
```

## Quand une opération peut échouer : `Result` et `try`

Il n'y a pas d'exceptions. Une fonction qui peut échouer rend `Result::Ok(valeur)` ou `Result::Err(erreur)`. `try` prend la valeur, ou fait sortir la fonction avec l'erreur :

```sverd
enum ConfigError { NotANumber, Negative }

fn read_step(text: str) -> Result<f64, ConfigError> {
    let v = try ok_or(f64::parse(text), ConfigError::NotANumber);
    if v <= 0.0 { return Result::Err(ConfigError::Negative); }
    return Result::Ok(v);
}

fn steps(length: str, step_text: str) -> Result<isize, ConfigError> {
    let l = try read_step(length);          // sort d'ici si c'est une erreur
    let h = try read_step(step_text);
    return Result::Ok((l / h) as isize);
}

fn report(r: Result<isize, ConfigError>) {
    match r {
        Result::Ok(n) => { println($"{n} pas"); }
        Result::Err(e) => {
            match e {
                ConfigError::NotANumber => { println("pas un nombre"); }
                ConfigError::Negative => { println("doit être positif"); }
            }
        }
    }
}

fn main() -> i32 {
    report(steps("10.0", "0.25"));
    report(steps("10.0", "un quart"));
    report(steps("10.0", "-1"));
    return 0;
}
```

```text
40 pas
pas un nombre
doit être positif
```

## Quand le programme est faux : `panic`

Pour ce qui ne doit jamais arriver, `panic("...")` arrête tout avec un message et l'endroit. `assert(condition)` le fait quand la condition est fausse. `unwrap(x)` prend la valeur d'un `Option` ou d'un `Result`, et panique s'il n'y en a pas : commode dans un petit programme.

<!-- panics -->
```sverd
fn main() -> i32 {
    let n = unwrap(isize::parse("12"));
    println($"{n}");
    let m = unwrap(isize::parse("douze"));
    println($"{m}");
    return 0;
}
```

```text
12
essai.sverd:4:19: panic: unwrap of an Option that is None
```

La règle : `Result` pour ce qui dépend du monde extérieur (un fichier, une saisie), `panic` pour une faute du programme.

Chapitre suivant : [propriété et références](05-propriete.md).
