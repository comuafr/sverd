# 10. Appeler C et Fortran

Le compilateur ne voit pas ce que fait une fonction étrangère : l'appel s'écrit dans un bloc `unsafe`. L'usage est d'écrire autour une fonction Sverd qui prend des vues, et de n'appeler qu'elle.

## Du C, par son header

Soit `signal.h` et `signal.c` :

<!-- file: signal.h -->
```c
typedef struct { double low, high; } range;
#define SIGNAL_MAX 16

double signal_energy(const double *x, long n);
range signal_range(const double *x, long n);
```

<!-- file: signal.c -->
```c
#include "signal.h"

double signal_energy(const double *x, long n) {
    double e = 0.0;
    for (long i = 0; i < n; i++) e += x[i] * x[i];
    return e;
}

range signal_range(const double *x, long n) {
    range r = { x[0], x[0] };
    for (long i = 1; i < n; i++) {
        if (x[i] < r.low) r.low = x[i];
        if (x[i] > r.high) r.high = x[i];
    }
    return r;
}
```

`import c` lit le header et rend ses fonctions, ses structs et ses constantes utilisables, sans les redéclarer :

<!-- run: cc -O2 -c signal.c -o signal.o -->
<!-- sverdc: -O2 signal.o -->
```sverd
import c "signal.h";

fn energy(x: View<f64, 1>) -> f64 {
    unsafe { return signal_energy(x.as_ptr(), x.len() as i64); }
}

fn bounds(x: View<f64, 1>) -> range {
    unsafe { return signal_range(x.as_ptr(), x.len() as i64); }
}

fn main() -> i32 {
    let mut x = Array::<f64, 1>::new(4);
    for i in 0..4 { x[i] = (i - 1) as f64; }
    let r = bounds(x);
    println($"{energy(x)} [{r.low}, {r.high}] {SIGNAL_MAX}");
    return 0;
}
```

```bash
cc -O2 -c signal.c -o signal.o
sverdc essai.sverd signal.o -o essai
```

```text
6 [-1, 2] 16
```

| C | Sverd |
|---|---|
| `int`, `long`, `size_t` | `i32`, `i64`, `usize` |
| `float`, `double` | `f32`, `f64` |
| `const double *`, `double *` | `*f64`, `*mut f64` |
| `struct`, `enum` | un struct, un enum |
| `double _Complex` | `complex<f64>` |

Une bibliothèque se donne à l'édition de liens comme à `cc` : `-lm`, `-lfftw3`, `-L` pour son dossier.

## Du Fortran

Soit `heat.f90`, une procédure hors de tout module :

<!-- file: heat.f90 -->
```fortran
subroutine heat_step(u, v, m, n, c)
    integer, intent(in) :: m, n
    double precision, intent(in) :: u(m, n), c
    double precision, intent(out) :: v(m, n)
    integer :: i, j
    v = u
    do j = 2, n - 1
        do i = 2, m - 1
            v(i, j) = u(i, j) + c * (u(i-1, j) + u(i+1, j) + u(i, j-1) + u(i, j+1) - 4 * u(i, j))
        end do
    end do
end subroutine
```

On la déclare, avec des références pour les scalaires et des pointeurs pour les tableaux. Les matrices ont la même disposition dans les deux langages :

<!-- needs: gfortran -->
<!-- run: gfortran -O2 -c heat.f90 -o heat.o -->
<!-- sverdc: -O2 heat.o -lgfortran -->
```sverd
extern "fortran" {
    fn heat_step(u: *f64, v: *mut f64, m: &i32, n: &i32, c: &f64);
}

fn step_heat(u: View<f64, 2>, v: View<mut f64, 2>, c: f64) {
    assert(u.stride(1) == u.extent(0) && v.stride(1) == v.extent(0));   // des matrices entières
    let m = u.extent(0) as i32;
    let n = u.extent(1) as i32;
    unsafe { heat_step(u.as_ptr(), v.as_mut_ptr(), &m, &n, &c); }
}

fn main() -> i32 {
    let mut u = Array::<f64, 2>::new(5, 4);
    let mut v = Array::<f64, 2>::new(5, 4);
    u[2, 1] = 8.0;
    step_heat(u, v, 0.125);
    println($"{v[2, 1]} {v[1, 1]} {v[2, 2]} {v[2, 0]}");
    return 0;
}
```

```bash
gfortran -O2 -c heat.f90 -o heat.o
sverdc essai.sverd heat.o -lgfortran -o essai
```

```text
4 1 1 0
```

- `a.stride(1)` est l'écart entre deux colonnes, le `lda` de BLAS. Le donner permet de passer aussi un bloc `a[1..3, ..]`.
- Un argument `CHARACTER` se déclare `*u8` et reçoit un texte écrit sur place (`"N"`) ; sa longueur est ajoutée toute seule.
- Les procédures d'un `module` Fortran ne s'appellent pas directement : les déclarer `bind(c)`, et utiliser `extern "C"`.

## Être appelé par C

`pub extern "C" fn` donne à une fonction le nom et la convention de C. Elle reçoit des pointeurs, dont elle fait des vues :

<!-- file: kernel.sverd -->
<!-- run: sverdc -O3 -c kernel.sverd -o kernel.o && cc -shared kernel.o -o libkernel.so -->
```sverd
fn scale_add(a: f64, x: View<f64, 1>, y: View<mut f64, 1>) { y = y + a * x; }

pub extern "C" fn my_axpy(n: isize, a: f64, x: *f64, y: *mut f64) {
    unsafe {
        scale_add(a, View::<f64, 1>::from_raw(x, n), View::<mut f64, 1>::from_raw(y, n));
    }
}
```

```bash
sverdc -O3 -c kernel.sverd -o kernel.o
cc main.c kernel.o -o main      # void my_axpy(ptrdiff_t n, double a, const double *x, double *y);
```

## Être appelé par Python

Le même objet, mis dans une bibliothèque partagée, s'appelle avec `ctypes` et NumPy :

```bash
sverdc -O3 -march=native -c kernel.sverd -o kernel.o
cc -shared kernel.o -o libkernel.so
```

<!-- needs: numpy -->
<!-- file: use.py -->
<!-- run: "${SVERD_PYTHON:-python3}" use.py -->
```python
import ctypes
import numpy as np

lib = ctypes.CDLL("./libkernel.so")
vector = np.ctypeslib.ndpointer(dtype=np.float64, ndim=1, flags="C_CONTIGUOUS")
lib.my_axpy.argtypes = [ctypes.c_ssize_t, ctypes.c_double, vector, vector]
lib.my_axpy.restype = None

x = np.array([1.0, 2.0, 3.0])
y = np.ones(3)
lib.my_axpy(len(x), 2.0, x, y)
assert list(y) == [3.0, 5.0, 7.0]
```

Si la fonction Sverd crée des tableaux ou peut paniquer, ajouter le runtime à la commande `cc` : `libsverd_rt.a`, dans le dossier `lib/sverd` de l'installation. Pour une matrice, attention à l'ordre : NumPy range par lignes, sauf un tableau fait avec `order="F"`.

Chapitre suivant : [ce que le langage garantit](11-garanties.md). Ensuite : [venir de Fortran](venir-de-fortran.md), [venir de C++](venir-de-cpp.md), ou les [programmes d'exemple](../../examples/README.md).
