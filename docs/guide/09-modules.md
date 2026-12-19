# 9. Modules

Un fichier est un module. Ce que les autres peuvent utiliser est marqué `pub` ; le reste est privé.

Dans `geom.sverd` :

<!-- file: geom.sverd -->
```sverd
module geom;

pub const ORIGIN: f64 = 0.0;

pub struct Segment { pub a: f64, pub b: f64 }

impl Segment {
    pub fn new(a: f64, b: f64) -> Segment { return Segment { a: lower(a, b), b: max(a, b) }; }
}

pub fn length(s: &Segment) -> f64 { return s.b - s.a; }

fn lower(x: f64, y: f64) -> f64 { return min(x, y); }      // privé
```

Dans `essai.sverd`, à côté :

```sverd
import geom;

fn main() -> i32 {
    let s = geom::Segment::new(3.0, ORIGIN);
    println($"{s.length()} {geom::length(&s)} {s.a}");
    return 0;
}
```

```bash
sverdc essai.sverd -o essai
```

```text
3 3 0
```

- Un nom importé s'écrit seul, ou avec son module quand c'est plus clair ou qu'il y a deux candidats.
- Un champ sans `pub` n'est ni lu ni écrit hors du module : le struct se fabrique alors par une fonction du module.
- La bibliothèque de base a aussi un nom de module, `std` : `std::sum(a)` ou `std::List<i32>` la désignent même quand le programme a son propre `sum` ou son propre `List`.
- `sverdc` trouve les modules importés à côté du fichier, puis dans les dossiers donnés par `-I`. On ne lui donne que le fichier de `main`.

## Les gros programmes

Par défaut, tout est compilé ensemble, ce qui donne le meilleur code. Quand c'est trop long, `--build-dir` garde un objet par module et ne recompile que ce qui a changé :

```bash
sverdc --build-dir build essai.sverd -o essai
```

Changer le corps d'une fonction ne recompile que son module. Changer une signature recompile aussi ceux qui l'importent.

Chapitre suivant : [appeler C et Fortran](10-c-et-fortran.md).
