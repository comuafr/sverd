# 8. La bibliothèque

Les textes, les listes, `Option`, `Result`, les complexes et les fonctions mathématiques sont là sans rien importer. Le reste est dans des modules : `import io;`, `import random;`...

Dans un éditeur relié au serveur de langage, chaque fonction montre sa documentation. Ce chapitre donne l'essentiel.

## Listes et textes

Un `Array` a une taille fixée à sa création ; une `List<T>` grandit. `str` est un texte qu'on lit, `String` un texte qu'on possède et qu'on construit.

```sverd
fn main() -> i32 {
    let mut l = List::<f64>::new();
    for word in "3.5, 1.25, x, 4".split(",") {
        match f64::parse(word.trim()) {
            Option::Some(v) => { l.push(v); }
            Option::None => { println($"ignoré : {word.trim()}"); }
        }
    }
    println($"{l.len()} nombres, somme {sum(l.view())}");
    for x in l.iter() { print($"{*x} "); }
    println("");

    let mut s = String::new();
    s.push_str("a");
    for i in 0..3 { s.push_str($"-{i}"); }
    println(&s);
    println($"{s.len()} {s.contains("-2")} {s == "a-0-1-2"}");
    return 0;
}
```

```text
ignoré : x
3 nombres, somme 8.75
3.5 1.25 4 
a-0-1-2
7 true true
```

## Collections

Sans `import`, comme `List` : une table (`Map`), un ensemble (`Set`), une file à deux bouts (`Deque`), une file de priorité (`Heap`) et un ensemble de bits (`BitSet`).

```sverd
struct Job { cost: f64, id: i32 }
fn operator<(a: Job, b: Job) -> bool { return a.cost < b.cost; }

fn main() -> i32 {
    // Compter les mots : `at` rend la valeur de la clé, créée à 0 au besoin.
    let mut words = Map::<String, isize>::new();
    for w in "le chat et le chien et le rat".split(" ") {
        *words.at(String::from(w), 0) += 1;
    }
    for i in 0..words.len() { print($"{words.key_at(i)}={words.value_at(i)} "); }
    println($"| {words.contains("chat")} {*unwrap(words.get("le"))}");

    let mut seen = Set::<isize>::new();
    println($"{seen.insert(3)} {seen.insert(3)} {seen.contains(&3)}");

    let mut queue = Deque::<String>::new();
    queue.push_back(String::from("b"));
    queue.push_front(String::from("a"));
    println($"{unwrap(queue.pop_front())} {queue.len()}");

    // Le plus petit d'abord.
    let mut jobs = Heap::<Job>::new();
    jobs.push(Job { cost: 3.0, id: 1 });
    jobs.push(Job { cost: 1.0, id: 2 });
    println($"{unwrap(jobs.pop()).id}");

    let mut sieve = BitSet::new(100);
    for i in 0..100 step 7 { sieve.insert(i); }
    println($"{sieve.ones()} {sieve.contains(49)}");
    return 0;
}
```

```text
le=3 chat=1 et=2 chien=1 rat=1 | true 3
true false true
a 1
2
15 true
```

- Une clé est un entier, un `bool` ou une `String` ; un type à toi le devient par `impl Key<P> for P` avec `hash` et `same`.
- `m.insert(k, v)`, `m.get(&k)`, `m.remove(&k)`, `m.contains(&k)` ; `for k in m.keys()` et `for v in m.values()` les parcourent.
- Si ton programme a son propre `Map`, celui de la bibliothèque reste `std::Map`.

## `io` : fichiers

```sverd
import io;

fn save(path: str, x: View<f64, 1>) -> Result<Unit, IoError> {
    let mut w = try File::create(path);
    for i in 0..x.len() { try w.write_line($"{i} {x[i]:F3}"); }
    return w.close();
}

fn load(path: str) -> Result<f64, IoError> {
    let mut total = 0.0;
    for line in try File::read_lines(path) {
        let text = try line;
        for word in text.as_str().split_whitespace() {
            total += unwrap_or(f64::parse(word), 0.0);
        }
    }
    return Result::Ok(total);
}

fn main() -> i32 {
    let mut x = Array::<f64, 1>::new(3);
    for i in 0..3 { x[i] = 0.5 * i as f64; }

    match save("mesures.txt", x) {
        Result::Ok(_) => { }
        Result::Err(e) => { println($"écriture : {e}"); return 1; }
    }
    println($"{unwrap(load("mesures.txt"))}");

    match load("absent.txt") {
        Result::Ok(_) => { }
        Result::Err(e) => { println($"lecture : {e}"); }
    }
    return 0;
}
```

```text
4.5
lecture : No such file or directory (os error 2)
```

`File::read_all_text`, `File::read_all_lines`, `File::write_all_text` lisent ou écrivent un fichier entier. `args()` rend les arguments de la ligne de commande.

Pour échanger des tableaux avec Python, le format de NumPy :

```sverd
import io;

fn main() -> i32 {
    let mut a = Array::<f64, 2>::new(2, 3);
    for j in 0..3, i in 0..2 { a[i, j] = (i + 10 * j) as f64; }

    unwrap(write_npy("a.npy", a.view()));       // en Python : numpy.load("a.npy")
    let b = unwrap(read_npy::<f64, 2>("a.npy"));
    println($"{b.extent(0)} x {b.extent(1)}, {all(a == b)}");
    return 0;
}
```

```text
2 x 3, true
```

## Lire un flux

Un *flux* est ce qu'on lit au fur et à mesure : un fichier trop grand pour la mémoire, l'entrée standard, une connexion. Une lecture attend qu'il y ait quelque chose ; il n'y a pas d'`async`. `io::ahead` lit d'avance pendant que le programme calcule :

```sverd
import io;
import io::raw;

// La somme des nombres d'un fichier, un par ligne, quelle que soit sa taille.
fn total(path: str) -> Result<f64, IoError> {
    let f = try raw::open(path, raw::READ);
    let source = try io::ahead(f, 4);           // au plus 4 blocs de 64 Kio d'avance
    let mut sum = 0.0;
    for line in io::lines(io::reader(source)) {
        let text = try line;
        sum += unwrap_or(f64::parse(text.as_str()), 0.0);
    }
    return Result::Ok(sum);
}

fn main() -> i32 {
    unwrap(File::write_all_text("grand.txt", "1.5\n2\n4.5\n"));
    println($"{unwrap(total("grand.txt"))}");
    return 0;
}
```

```text
8
```

- `io::reader(source)` lit par lignes (`read_line`, `io::lines`) ou par tableaux (`read_array`) ; `io::memory(octets)` est une source en mémoire.
- Un type du programme est une source dès qu'il a `fn read(s: &mut T, buf: View<mut u8, 1>) -> Result<isize, IoError>`, qui rend 0 à la fin.
- `io::merge(sources)` lit plusieurs sources à la fois : `for a in try io::merge(liste)` donne `Arrival::Bytes(i, octets)`, `Arrival::End(i)` ou `Arrival::Failed(i, erreur)`, dans l'ordre où cela arrive.
- Sortir de la boucle avant la fin arrête la lecture, même si elle attendait.

La sortie d'une commande est aussi une source. C'est ainsi qu'on lit du `https` (`curl`), une autre machine (`ssh`) ou un fichier compressé (`zstd -dc`) :

```sverd
import io;
import process;

fn run() -> Result<Unit, IoError> {
    let numbers = try process::output(command("seq").arg("1").arg("5"));
    let mut sum = 0.0;
    for line in io::lines(io::reader(numbers)) {
        let text = try line;
        sum += unwrap_or(f64::parse(text.as_str()), 0.0);
    }
    println($"{sum}");

    let failing = command("sh").arg("-c").arg("echo 1; exit 3");
    for line in io::lines(io::reader(try process::output(failing))) {
        println(try line);
    }
    return Result::Ok(Unit { });
}

fn main() -> i32 {
    match run() {
        Result::Ok(_) => { }
        Result::Err(e) => { println($"erreur : {e}"); }
    }
    return 0;
}
```

```text
15
1
erreur : the command failed
```

Une commande qui échoue en route donne une erreur à la fin de sa sortie : on ne prend pas un début de données pour le tout. `process::input(commande)` est l'inverse, un puits que l'on écrit ; `process::run(commande)` attend la fin et rend le statut.

`net` ouvre une connexion TCP, qui se lit et s'écrit comme le reste. Ici les deux bouts sont dans le même programme :

```sverd
import io;
import net;

fn run() -> Result<Unit, IoError> {
    let here = try net::listen("localhost", 0);             // 0 : un port libre
    let client = try net::connect("localhost", net::port(&here), 2000);
    let server = try net::accept(&here, 2000);              // attendre 2 s au plus

    let mut w = io::writer(server);
    let mut x = Array::<f64, 1>::new(1000);
    x = 0.5;
    try io::write_array(&mut w, x.view());
    try io::close(w);

    let mut y = Array::<f64, 1>::new(1000);
    let mut r = io::reader(client);
    try io::read_array(&mut r, y.view_mut());
    println($"{sum(y)}");
    return Result::Ok(Unit { });
}

fn main() -> i32 {
    match run() {
        Result::Ok(_) => { return 0; }
        Result::Err(e) => { println($"erreur : {e}"); return 1; }
    }
}
```

```text
500
```

Une attente plus longue que la limite est une erreur (`IoErrorKind::TimedOut`). Il n'y a pas de chiffrement : pour du `https`, passer par `curl`.

## `sqlite` : une base de données

Le programme se lie avec la bibliothèque : `sverdc essai.sverd -lsqlite3` (paquet `libsqlite3-dev`).

<!-- needs: sqlite -->
```sverd
import db;
import sqlite;

fn run() -> Result<Unit, DbError> {
    let c = try sqlite::open(":memory:");                   // ou le chemin d'un fichier
    try sqlite::execute(&c, "create table mesure(station text, t real, x real)");
    for i in 0..1000 {
        let station = i % 2 == 0 ? "nord" : "sud";
        try sqlite::execute(&c, "insert into mesure values (?, ?, ?)",
                            db::args().text(station).real(i as f64).real(0.5 * i as f64));
    }

    // Ligne par ligne.
    let mut q = try sqlite::query(&c, "select station, count(*), max(x) from mesure group by station order by station");
    for row in &mut q {
        let r = try row;
        println($"{unwrap(r.text(0))} {unwrap(r.integer(1))} {unwrap(r.real(2))}");
    }

    // Par blocs, dans un tableau : une ligne de la requête par ligne du tableau.
    let mut block = Array::<f64, 2>::new(256, 2);
    let mut big = try sqlite::query(&c, "select t, x from mesure where station = ?", db::args().text("nord"));
    let mut total = 0.0;
    while true {
        let n = try sqlite::fetch(&mut big, block.view_mut());
        total += sum(block[0..n, 1]);
        if n < block.extent(0) { break; }
    }
    println($"{total}");
    return Result::Ok(Unit { });
}

fn main() -> i32 {
    match run() {
        Result::Ok(_) => { return 0; }
        Result::Err(e) => { println($"erreur : {e}"); return 1; }
    }
}
```

```text
nord 500 499
sud 500 499.5
124750
```

Les arguments ne sont jamais relus comme du SQL : il n'y a pas d'injection possible par eux. Un `NULL` donne `Option::None` dans une ligne, un NaN dans un tableau. `sqlite::execute_rows(&c, "insert into t values (?, ?)", a)` écrit un tableau entier, tout ou rien.

Le module `postgres` a les mêmes fonctions pour un serveur PostgreSQL (`-lpq`, paquet `libpq-dev`) : `postgres::connect("host=localhost dbname=mesures")`, et des arguments `$1`, `$2` au lieu de `?`. Une connexion sert une requête à la fois.

## `random` : nombres au hasard

```sverd
import random;
import stats;

fn main() -> i32 {
    let mut r = random::Rng::seeded(42u64);     // la même graine, la même suite
    let u = r.uniform();                        // dans [0, 1[
    let die = r.below(6) + 1;                   // de 1 à 6
    println($"{u >= 0.0 && u < 1.0} {die >= 1 && die <= 6}");

    let mut x = Array::<f64, 1>::new(100000);
    random::fill_normal(&mut r, x);             // loi normale, moyenne 0, écart type 1
    println($"{abs(stats::mean(x)) < 0.02} {abs(stats::std_dev(x) - 1.0) < 0.02}");
    return 0;
}
```

```text
true true
true true
```

`r.stream(k)` donne la k-ième suite indépendante : une par tour d'un `parallel for` ([chapitre 7](07-boucles.md)).

## `sort` et `stats`

```sverd
import sort;
import stats;

fn main() -> i32 {
    let mut a = Array::<f64, 1>::new(5);
    let values = [3.0, 1.0, 5.0, 2.0, 4.0];
    for i in 0..5 { a[i] = values[i]; }

    let order = sort::argsort(a);               // les indices, du plus petit au plus grand
    println($"{order[0]} {order[4]}");
    sort::sort(a);
    println($"{a[0]} {a[4]}, 3 est en {sort::search(a, 3.0)}");
    sort::sort_by(a, [](x: f64, y: f64) -> bool { return x > y; });
    println($"{a[0]} {a[4]}");

    println($"{stats::mean(a)} {stats::median(a)} {stats::variance(a)}");
    let h = stats::histogram(a, 0.0, 6.0, 3);
    println($"{h[0]} {h[1]} {h[2]}");
    return 0;
}
```

```text
1 2
1 5, 3 est en 2
5 1
3 3 2.5
1 2 2
```

`stats` a aussi `quantile`, `covariance` et `correlation`.

## `fft` : transformée de Fourier

```sverd
import fft;

fn main() -> i32 {
    let n = 60;                                 // toute longueur convient
    let mut x = Array::<f64, 1>::new(n);
    for i in 0..n { x[i] = cos(2.0 * 3.141592653589793 * (5 * i) as f64 / n as f64); }

    let y = fft::rfft(x);                       // n / 2 + 1 complexes
    let mut best = 0;
    for k in 0..y.len() { if modulus(y[k]) > modulus(y[best]) { best = k; } }
    println($"{y.len()} fréquences, la plus forte : {best}, module {modulus(y[best]):F3}");

    let back = fft::irfft(y, n);
    println($"{maxval(abs(back - x)) < 1.0e-12}");

    // Pour beaucoup de transformées de même longueur : un plan, préparé une fois.
    let p = fft::Plan::<f64>::new(8);
    let mut z = Array::<complex<f64>, 1>::new(8);
    let mut w = Array::<complex<f64>, 1>::new(8);
    z = complex(1.0, 0.0);
    fft::forward(&p, z, w);
    println($"{w[0].re} {modulus(w[1])}");
    return 0;
}
```

```text
31 fréquences, la plus forte : 5, module 30.000
true
8 0
```

`fft` et `ifft` prennent des complexes, `fft2` et `ifft2` des matrices. L'inverse divise par `n`, comme NumPy.

## `linalg` : algèbre linéaire

Produits de matrices, systèmes, moindres carrés, valeurs propres et valeurs singulières, par BLAS et LAPACK. Il faut OpenBLAS (`libopenblas-dev` sur Debian et Ubuntu) et le dire à l'édition de liens :

```bash
sverdc -O2 essai.sverd -lopenblas -o essai
```

<!-- needs: cblas -->
<!-- sverdc: -O2 -lopenblas -->
```sverd
import linalg;

fn main() -> i32 {
    let mut a = Array::<f64, 2>::new(2, 2);
    a[0, 0] = 2.0; a[0, 1] = 1.0;
    a[1, 0] = 1.0; a[1, 1] = 3.0;
    let mut b = Array::<f64, 2>::new(2, 1);
    b[0, 0] = 5.0;
    b[1, 0] = 10.0;

    let mut lu = clone(&a);                     // solve travaille sur place :
    let mut x = clone(&b);                      // on garde a et b
    unwrap(solve(lu, x));                       // a * x = b
    println($"x = ({x[0, 0]:F3}, {x[1, 0]:F3})");

    let c = matmul(a, x);                       // de nouveau b
    println($"{c[0, 0]:F3} {c[1, 0]:F3}");
    return 0;
}
```

```text
x = (1.000, 3.000)
5.000 10.000
```

Comme LAPACK, `solve(a, b)` range la solution dans `b` et détruit `a`. De même pour `lstsq` (moindres carrés), `cholesky`, `inverse`, `eigh` (valeurs propres d'une matrice symétrique) et `svd`.

Le fichier [`std/linalg.sverd`](https://github.com/comuafr/sverd/blob/main/std/linalg.sverd) liste le reste, avec la documentation de chaque fonction.

Chapitre suivant : [modules](09-modules.md).
