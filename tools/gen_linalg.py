#!/usr/bin/env python3
"""Writes std/linalg.sverd: the four impls of `Blas` differ by the letter
of the routines and by the element type only."""
import re
import sys

TYPES = [  # letter, T, Real, complex?
    ("s", "f32", "f32", False),
    ("d", "f64", "f64", False),
    ("c", "complex<f32>", "f32", True),
    ("z", "complex<f64>", "f64", True),
]

HEAD = r'''// Linear algebra (plan §11, M6): BLAS and LAPACK behind arrays and views.
// Nothing is computed here: every function checks the extents, then calls
// the routine of the library the program is linked with (`-lopenblas`, or
// `-lblas -llapack`). A view is passed as it is, its stride as the `lda`
// (plan §3.15): a block `a[i0..i1, j0..j1]` costs no copy.
//
// `Blas` is what an element type has routines for: `f32`, `f64`,
// `complex<f32>`, `complex<f64>`. Its four impls differ by the letter of
// the routines only (`tools/gen_linalg.py` writes them).
//
// Extents that do not agree are a panic, as an index out of bounds is; what
// depends on the values (a singular matrix, no convergence) is a
// `LinalgError`.
module linalg;

/// `Trans::Adjoint` is the conjugate transpose, the transpose of reals.
pub enum Trans { None, Transpose, Adjoint }
/// The triangle of a symmetric, Hermitian or triangular matrix that is read.
pub enum Uplo { Upper, Lower }
/// Whether the diagonal of a triangular matrix is read or taken for ones.
pub enum Diag { NonUnit, Unit }
/// `op(A) X = alpha B` or `X op(A) = alpha B`.
pub enum Side { Left, Right }

/// Why a function of `linalg` gave no result.
pub enum LinalgErrorKind {
    /// The matrix is singular, or does not have full rank.
    Singular,
    /// The matrix is not positive definite.
    NotPositiveDefinite,
    /// The iteration did not converge.
    NoConvergence,
}
/// `info` is what LAPACK said: the index, from 1, of the pivot or of the
/// minor at fault, or how many values did not converge.
pub struct LinalgError { pub kind: LinalgErrorKind, pub info: i32 }

impl Format<LinalgError> for LinalgError {
    fn fmt(e: &LinalgError, [[replaces]] out: &mut String, spec: str) {
        match e.kind {
            LinalgErrorKind::Singular => { push_str(out, "the matrix is singular"); }
            LinalgErrorKind::NotPositiveDefinite => { push_str(out, "the matrix is not positive definite"); }
            LinalgErrorKind::NoConvergence => { push_str(out, "the iteration did not converge"); }
        }
    }
}

//===--------------------------------------------------------------------===//
// What every impl shares: the letters, the integers, the extents
//===--------------------------------------------------------------------===//

fn trans_letter(t: Trans) -> u8 {
    match t {
        Trans::None => { return 78u8; }
        Trans::Transpose => { return 84u8; }
        Trans::Adjoint => { return 67u8; }
    }
}
fn uplo_letter(u: Uplo) -> u8 { return u == Uplo::Upper ? 85u8 : 76u8; }
fn diag_letter(d: Diag) -> u8 { return d == Diag::Unit ? 85u8 : 78u8; }
fn side_letter(s: Side) -> u8 { return s == Side::Left ? 76u8 : 82u8; }

/// The integers of BLAS and LAPACK have 32 bits.
fn int(n: isize) -> i32 {
    if n > 2147483647 { panic("linalg: an extent does not fit the 32-bit integers of BLAS"); }
    return n as i32;
}
/// The `lda` of a matrix: its stride, at least 1 as the routines ask.
fn ld(stride: isize) -> i32 { return int(stride < 1 ? 1 : stride); }
fn least(a: isize, b: isize) -> isize { return a < b ? a : b; }
fn most(a: isize, b: isize) -> isize { return a < b ? b : a; }

/// The pivots of `lu`, as LAPACK reads them: rows from 1 to `n`. Anything
/// else would have it exchange rows that do not exist.
fn check_pivots(piv: View<i32, 1>, n: isize) {
    for i in 0..piv.len() {
        if piv[i] < 1i32 || piv[i] as isize > n { panic("linalg: lu_solve: a pivot is not a row of the matrix"); }
    }
}

fn ok() -> Result<Unit, LinalgError> { return Result::Ok(Unit { }); }
/// What a routine of LAPACK said: 0, or the index of what failed. A
/// negative number names an argument it refused, which the checks made
/// here leave no room for.
fn outcome(info: i32, kind: LinalgErrorKind) -> Result<Unit, LinalgError> {
    if info < 0i32 { panic("linalg: LAPACK refused an argument"); }
    if info > 0i32 { return Result::Err(LinalgError { kind: kind, info: info }); }
    return ok();
}

//===--------------------------------------------------------------------===//
// The concept
//===--------------------------------------------------------------------===//

/// An element type BLAS and LAPACK have routines for.
pub concept Blas<T> requires Copy<T> {
    /// `f32` or `f64`: the type of a norm, of an eigenvalue.
    type Real;

    /// The sum of `conj(x[i]) * y[i]`.
    /// - `x`: The vector that is conjugated.
    /// - `y`: The other, of the same length.
    fn dot(x: View<T, 1>, y: View<T, 1>) -> T;
    /// The sum of `x[i] * y[i]`, nothing conjugated.
    /// - `x`: A vector.
    /// - `y`: The other, of the same length.
    fn dotu(x: View<T, 1>, y: View<T, 1>) -> T;
    /// The Euclidean norm.
    /// - `x`: The vector.
    fn nrm2(x: View<T, 1>) -> T::Real;
    /// The sum of the absolute values (of both parts of a complex).
    /// - `x`: The vector.
    fn asum(x: View<T, 1>) -> T::Real;
    /// The index of the first element of largest absolute value; -1 for
    /// no element.
    /// - `x`: The vector.
    fn iamax(x: View<T, 1>) -> isize;
    /// `y = alpha * x + y`.
    /// - `alpha`: What `x` is multiplied by.
    /// - `x`: The vector that is added.
    /// - `y`: The vector that is changed, of the same length.
    fn axpy(alpha: T, x: View<T, 1>, y: View<mut T, 1>);
    /// `x = alpha * x`.
    /// - `alpha`: What `x` is multiplied by.
    /// - `x`: The vector that is changed.
    fn scal(alpha: T, x: View<mut T, 1>);

    /// `y = alpha * op(a) * x + beta * y`.
    /// - `t`: What `op` is: nothing, the transpose or the adjoint.
    /// - `alpha`: What the product is multiplied by.
    /// - `a`: The matrix.
    /// - `x`: A vector, as long as `op(a)` has columns.
    /// - `beta`: What `y` is multiplied by first.
    /// - `y`: The result, as long as `op(a)` has rows.
    fn gemv(t: Trans, alpha: T, a: View<T, 2>, x: View<T, 1>, beta: T, y: View<mut T, 1>);
    /// `a = alpha * x * transpose(y) + a`.
    /// - `alpha`: What the product is multiplied by.
    /// - `x`: The column, as long as `a` has rows.
    /// - `y`: The row, as long as `a` has columns.
    /// - `a`: The matrix that is changed.
    fn ger(alpha: T, x: View<T, 1>, y: View<T, 1>, a: View<mut T, 2>);
    /// `a = alpha * x * adjoint(y) + a`.
    /// - `alpha`: What the product is multiplied by.
    /// - `x`: The column, as long as `a` has rows.
    /// - `y`: The row, as long as `a` has columns; it is conjugated.
    /// - `a`: The matrix that is changed.
    fn gerc(alpha: T, x: View<T, 1>, y: View<T, 1>, a: View<mut T, 2>);
    /// Solves `op(a) * x = b` for a triangular `a`; `x` holds `b`, then
    /// the solution.
    /// - `u`: Which triangle of `a` is read.
    /// - `t`: What `op` is: nothing, the transpose or the adjoint.
    /// - `d`: Whether the diagonal of `a` is read or taken for ones.
    /// - `a`: The triangular matrix, square.
    /// - `x`: The right-hand side, then the solution.
    fn trsv(u: Uplo, t: Trans, d: Diag, a: View<T, 2>, x: View<mut T, 1>);

    /// `c = alpha * op(a) * op(b) + beta * c`.
    /// - `ta`: What `op(a)` is: `a`, its transpose or its adjoint.
    /// - `tb`: What `op(b)` is: `b`, its transpose or its adjoint.
    /// - `alpha`: What the product is multiplied by.
    /// - `a`: The left matrix.
    /// - `b`: The right matrix: `op(b)` has as many rows as `op(a)` has
    ///   columns.
    /// - `beta`: What `c` is multiplied by first.
    /// - `c`: The result: the rows of `op(a)`, the columns of `op(b)`.
    fn gemm(ta: Trans, tb: Trans, alpha: T, a: View<T, 2>, b: View<T, 2>, beta: T, c: View<mut T, 2>);
    /// Solves `op(a) * X = alpha * b`, or `X * op(a) = alpha * b`, for a
    /// triangular `a`; `b` holds the solution.
    /// - `s`: The side of `X` that `op(a)` is on.
    /// - `u`: Which triangle of `a` is read.
    /// - `t`: What `op` is: nothing, the transpose or the adjoint.
    /// - `d`: Whether the diagonal of `a` is read or taken for ones.
    /// - `alpha`: What `b` is multiplied by first.
    /// - `a`: The triangular matrix, square.
    /// - `b`: The right-hand sides, then the solution.
    fn trsm(s: Side, u: Uplo, t: Trans, d: Diag, alpha: T, a: View<T, 2>, b: View<mut T, 2>);

    /// `a = P * L * U` in place, with the rows exchanged in `piv` (one for
    /// each row or column, whichever are fewer). `Singular`: the
    /// factorization is there, but `U` has a zero on its diagonal.
    /// - `a`: The matrix, then `L` (its diagonal of ones left out) and `U`.
    /// - `piv`: The pivots, as long as the smaller extent of `a`.
    fn lu(a: View<mut T, 2>, piv: View<mut i32, 1>) -> Result<Unit, LinalgError>;
    /// Solves `op(A) * X = b` from the `lu` of `A`; `b` holds the solution.
    /// - `t`: What `op` is: nothing, the transpose or the adjoint.
    /// - `lu`: What `lu` left in the matrix, square.
    /// - `piv`: The pivots `lu` gave.
    /// - `b`: The right-hand sides, one per column, then the solution.
    fn lu_solve(t: Trans, lu: View<T, 2>, piv: View<i32, 1>, b: View<mut T, 2>);
    /// Solves `a * X = b`; `a` holds its factorization, `b` the solution.
    /// - `a`: The matrix, square; it is overwritten.
    /// - `b`: The right-hand sides, one per column, then the solution.
    fn solve(a: View<mut T, 2>, b: View<mut T, 2>) -> Result<Unit, LinalgError>;
    /// Solves `a * x = b` for one right-hand side.
    /// - `a`: The matrix, square; it is overwritten.
    /// - `b`: The right-hand side, then the solution.
    fn solve_vec(a: View<mut T, 2>, b: View<mut T, 1>) -> Result<Unit, LinalgError>;
    /// The inverse, in place.
    /// - `a`: The matrix, square, then its inverse.
    fn inverse(a: View<mut T, 2>) -> Result<Unit, LinalgError>;
    /// The Cholesky factor of a symmetric (Hermitian) positive definite
    /// matrix, in the triangle `u` of `a`; the other triangle is left.
    /// - `u`: The triangle that is read, and that gets the factor.
    /// - `a`: The matrix, square, then its factor.
    fn cholesky(u: Uplo, a: View<mut T, 2>) -> Result<Unit, LinalgError>;
    /// Solves `A * X = b` from the `cholesky` of `A`.
    /// - `u`: The triangle given to `cholesky`.
    /// - `l`: What `cholesky` left in the matrix.
    /// - `b`: The right-hand sides, one per column, then the solution.
    fn cholesky_solve(u: Uplo, l: View<T, 2>, b: View<mut T, 2>);
    /// The `X` that makes `a * X - b` smallest, for an `a` of full rank
    /// with more rows than columns; the one of smallest norm that solves
    /// `a * X = b` with fewer. `b` has as many rows as the larger extent of
    /// `a`, and holds `X` in its first rows. `a` is overwritten.
    /// - `a`: The matrix; it is overwritten.
    /// - `b`: The right-hand sides, one per column, then the solution in the
    ///   first rows.
    fn lstsq(a: View<mut T, 2>, b: View<mut T, 2>) -> Result<Unit, LinalgError>;
    /// The eigenvalues of a symmetric (Hermitian) matrix, ascending in
    /// `w`; with `vectors`, the eigenvectors in the columns of `a`, which
    /// is overwritten either way.
    /// - `u`: The triangle of `a` that is read.
    /// - `vectors`: Whether the eigenvectors are computed.
    /// - `a`: The matrix, square, then the eigenvectors.
    /// - `w`: The eigenvalues, as many as `a` has rows.
    fn eigh(u: Uplo, vectors: bool, a: View<mut T, 2>, w: View<mut T::Real, 1>) -> Result<Unit, LinalgError>;
    /// The singular values, descending in `s`. `a` is overwritten.
    /// - `a`: The matrix; it is overwritten.
    /// - `s`: The singular values, as many as the smaller extent of `a`.
    fn singular_values(a: View<mut T, 2>, s: View<mut T::Real, 1>) -> Result<Unit, LinalgError>;
    /// `a = u * diag(s) * vt`, with `k`, the smaller extent of `a`, values
    /// in `s`, columns in `u` and rows in `vt`. `a` is overwritten.
    /// - `a`: The matrix, `m` by `n`; it is overwritten.
    /// - `s`: The `k` singular values, descending.
    /// - `u`: The left vectors, `m` by `k`.
    /// - `vt`: The right vectors, conjugated, `k` by `n`.
    fn svd(a: View<mut T, 2>, s: View<mut T::Real, 1>, u: View<mut T, 2>, vt: View<mut T, 2>) -> Result<Unit, LinalgError>;
}

/// `a * b`, in a new matrix.
/// - `a`: The left matrix.
/// - `b`: The right one, with as many rows as `a` has columns.
pub fn matmul<T>(a: View<T, 2>, b: View<T, 2>) -> Array<T, 2> where T: Blas, T: Zero, T: One {
    let mut c = Array::<T, 2>::new(a.extent(0), b.extent(1));
    gemm(Trans::None, Trans::None, T::one(), a, b, T::zero(), c.view_mut());
    return c;
}
/// `a * x`, in a new vector.
/// - `a`: The matrix.
/// - `x`: The vector, as long as `a` has columns.
pub fn matvec<T>(a: View<T, 2>, x: View<T, 1>) -> Array<T, 1> where T: Blas, T: Zero, T: One {
    let mut y = Array::<T, 1>::new(a.extent(0));
    gemv(Trans::None, T::one(), a, x, T::zero(), y.view_mut());
    return y;
}
'''

# Routines without a character argument: `extern "fortran"`.
FORTRAN = r'''    fn {p}{dot}(n: &i32, x: *{T}, incx: &i32, y: *{T}, incy: &i32) -> {T};
    fn {p}{dotu}(n: &i32, x: *{T}, incx: &i32, y: *{T}, incy: &i32) -> {T};
    fn {nrm2}(n: &i32, x: *{T}, incx: &i32) -> {R};
    fn {asum}(n: &i32, x: *{T}, incx: &i32) -> {R};
    fn i{p}amax(n: &i32, x: *{T}, incx: &i32) -> i32;
    fn {p}axpy(n: &i32, alpha: &{T}, x: *{T}, incx: &i32, y: *mut {T}, incy: &i32);
    fn {p}scal(n: &i32, alpha: &{T}, x: *mut {T}, incx: &i32);
    fn {p}{ger}(m: &i32, n: &i32, alpha: &{T}, x: *{T}, incx: &i32, y: *{T}, incy: &i32, a: *mut {T}, lda: &i32);
    fn {p}{gerc}(m: &i32, n: &i32, alpha: &{T}, x: *{T}, incx: &i32, y: *{T}, incy: &i32, a: *mut {T}, lda: &i32);
    fn {p}getrf(m: &i32, n: &i32, a: *mut {T}, lda: &i32, ipiv: *mut i32, info: &mut i32);
    fn {p}gesv(n: &i32, nrhs: &i32, a: *mut {T}, lda: &i32, ipiv: *mut i32, b: *mut {T}, ldb: &i32, info: &mut i32);
    fn {p}getri(n: &i32, a: *mut {T}, lda: &i32, ipiv: *i32, work: *mut {T}, lwork: &i32, info: &mut i32);
'''
# Routines with character arguments: the symbol of Fortran declared for C,
# the letters by pointer and their lengths at the end, as gfortran and
# flang pass them. `extern "fortran"` only takes a literal for a letter.
C = r'''    fn {p}gemv_(trans: *u8, m: &i32, n: &i32, alpha: &{T}, a: *{T}, lda: &i32, x: *{T}, incx: &i32, beta: &{T}, y: *mut {T}, incy: &i32, l0: usize);
    fn {p}trsv_(uplo: *u8, trans: *u8, diag: *u8, n: &i32, a: *{T}, lda: &i32, x: *mut {T}, incx: &i32, l0: usize, l1: usize, l2: usize);
    fn {p}gemm_(ta: *u8, tb: *u8, m: &i32, n: &i32, k: &i32, alpha: &{T}, a: *{T}, lda: &i32, b: *{T}, ldb: &i32, beta: &{T}, c: *mut {T}, ldc: &i32, l0: usize, l1: usize);
    fn {p}trsm_(side: *u8, uplo: *u8, trans: *u8, diag: *u8, m: &i32, n: &i32, alpha: &{T}, a: *{T}, lda: &i32, b: *mut {T}, ldb: &i32, l0: usize, l1: usize, l2: usize, l3: usize);
    fn {p}getrs_(trans: *u8, n: &i32, nrhs: &i32, a: *{T}, lda: &i32, ipiv: *i32, b: *mut {T}, ldb: &i32, info: &mut i32, l0: usize);
    fn {p}potrf_(uplo: *u8, n: &i32, a: *mut {T}, lda: &i32, info: &mut i32, l0: usize);
    fn {p}potrs_(uplo: *u8, n: &i32, nrhs: &i32, a: *{T}, lda: &i32, b: *mut {T}, ldb: &i32, info: &mut i32, l0: usize);
    fn {p}gels_(trans: *u8, m: &i32, n: &i32, nrhs: &i32, a: *mut {T}, lda: &i32, b: *mut {T}, ldb: &i32, work: *mut {T}, lwork: &i32, info: &mut i32, l0: usize);
'''
C_REAL = r'''    fn {p}syev_(jobz: *u8, uplo: *u8, n: &i32, a: *mut {T}, lda: &i32, w: *mut {R}, work: *mut {T}, lwork: &i32, info: &mut i32, l0: usize, l1: usize);
    fn {p}gesvd_(jobu: *u8, jobvt: *u8, m: &i32, n: &i32, a: *mut {T}, lda: &i32, s: *mut {R}, u: *mut {T}, ldu: &i32, vt: *mut {T}, ldvt: &i32, work: *mut {T}, lwork: &i32, info: &mut i32, l0: usize, l1: usize);
'''
C_COMPLEX = r'''    fn {p}heev_(jobz: *u8, uplo: *u8, n: &i32, a: *mut {T}, lda: &i32, w: *mut {R}, work: *mut {T}, lwork: &i32, rwork: *mut {R}, info: &mut i32, l0: usize, l1: usize);
    fn {p}gesvd_(jobu: *u8, jobvt: *u8, m: &i32, n: &i32, a: *mut {T}, lda: &i32, s: *mut {R}, u: *mut {T}, ldu: &i32, vt: *mut {T}, ldvt: &i32, work: *mut {T}, lwork: &i32, rwork: *mut {R}, info: &mut i32, l0: usize, l1: usize);
'''

IMPL = r'''
impl Blas<{T}> for {T} {{
    type Real = {R};

    fn dot(x: View<{T}, 1>, y: View<{T}, 1>) -> {T} {{
        require(x.len() == y.len(), "linalg: dot: the vectors do not have the same length");
        let n = int(x.len());
        let one = 1i32;
        unsafe {{ return {p}{dot}(&n, x.as_ptr(), &one, y.as_ptr(), &one); }}
    }}
    fn dotu(x: View<{T}, 1>, y: View<{T}, 1>) -> {T} {{
        require(x.len() == y.len(), "linalg: dotu: the vectors do not have the same length");
        let n = int(x.len());
        let one = 1i32;
        unsafe {{ return {p}{dotu}(&n, x.as_ptr(), &one, y.as_ptr(), &one); }}
    }}
    fn nrm2(x: View<{T}, 1>) -> {R} {{
        let n = int(x.len());
        let one = 1i32;
        unsafe {{ return {nrm2}(&n, x.as_ptr(), &one); }}
    }}
    fn asum(x: View<{T}, 1>) -> {R} {{
        let n = int(x.len());
        let one = 1i32;
        unsafe {{ return {asum}(&n, x.as_ptr(), &one); }}
    }}
    fn iamax(x: View<{T}, 1>) -> isize {{
        let n = int(x.len());
        let one = 1i32;
        unsafe {{ return i{p}amax(&n, x.as_ptr(), &one) as isize - 1; }}
    }}
    fn axpy(alpha: {T}, x: View<{T}, 1>, y: View<mut {T}, 1>) {{
        require(x.len() == y.len(), "linalg: axpy: the vectors do not have the same length");
        let n = int(x.len());
        let one = 1i32;
        unsafe {{ {p}axpy(&n, &alpha, x.as_ptr(), &one, y.as_mut_ptr(), &one); }}
    }}
    fn scal(alpha: {T}, x: View<mut {T}, 1>) {{
        let n = int(x.len());
        let one = 1i32;
        unsafe {{ {p}scal(&n, &alpha, x.as_mut_ptr(), &one); }}
    }}

    fn gemv(t: Trans, alpha: {T}, a: View<{T}, 2>, x: View<{T}, 1>, beta: {T}, y: View<mut {T}, 1>) {{
        let plain = t == Trans::None;
        require(x.len() == a.extent(plain ? 1 : 0) && y.len() == a.extent(plain ? 0 : 1),
                "linalg: gemv: the vectors do not have the extents of the matrix");
        let tl = trans_letter(t);
        let m = int(a.extent(0));
        let n = int(a.extent(1));
        let lda = ld(a.stride(1));
        let one = 1i32;
        unsafe {{
            {p}gemv_(&tl as *u8, &m, &n, &alpha, a.as_ptr(), &lda, x.as_ptr(), &one, &beta, y.as_mut_ptr(), &one, 1usize);
        }}
    }}
    fn ger(alpha: {T}, x: View<{T}, 1>, y: View<{T}, 1>, a: View<mut {T}, 2>) {{
        require(x.len() == a.extent(0) && y.len() == a.extent(1),
                "linalg: ger: the vectors do not have the extents of the matrix");
        let m = int(a.extent(0));
        let n = int(a.extent(1));
        let lda = ld(a.stride(1));
        let one = 1i32;
        unsafe {{ {p}{ger}(&m, &n, &alpha, x.as_ptr(), &one, y.as_ptr(), &one, a.as_mut_ptr(), &lda); }}
    }}
    fn gerc(alpha: {T}, x: View<{T}, 1>, y: View<{T}, 1>, a: View<mut {T}, 2>) {{
        require(x.len() == a.extent(0) && y.len() == a.extent(1),
                "linalg: gerc: the vectors do not have the extents of the matrix");
        let m = int(a.extent(0));
        let n = int(a.extent(1));
        let lda = ld(a.stride(1));
        let one = 1i32;
        unsafe {{ {p}{gerc}(&m, &n, &alpha, x.as_ptr(), &one, y.as_ptr(), &one, a.as_mut_ptr(), &lda); }}
    }}
    fn trsv(u: Uplo, t: Trans, d: Diag, a: View<{T}, 2>, x: View<mut {T}, 1>) {{
        require(a.extent(0) == a.extent(1), "linalg: trsv: the matrix is not square");
        require(x.len() == a.extent(0), "linalg: trsv: the vector does not have the extent of the matrix");
        let ul = uplo_letter(u);
        let tl = trans_letter(t);
        let dl = diag_letter(d);
        let n = int(a.extent(0));
        let lda = ld(a.stride(1));
        let one = 1i32;
        unsafe {{
            {p}trsv_(&ul as *u8, &tl as *u8, &dl as *u8, &n, a.as_ptr(), &lda, x.as_mut_ptr(), &one, 1usize, 1usize, 1usize);
        }}
    }}

    fn gemm(ta: Trans, tb: Trans, alpha: {T}, a: View<{T}, 2>, b: View<{T}, 2>, beta: {T}, c: View<mut {T}, 2>) {{
        let pa = ta == Trans::None;
        let pb = tb == Trans::None;
        require(a.extent(pa ? 1 : 0) == b.extent(pb ? 0 : 1),
                "linalg: gemm: the columns of op(a) are not as many as the rows of op(b)");
        require(c.extent(0) == a.extent(pa ? 0 : 1) && c.extent(1) == b.extent(pb ? 1 : 0),
                "linalg: gemm: the result does not have the extents of the product");
        let tal = trans_letter(ta);
        let tbl = trans_letter(tb);
        let m = int(c.extent(0));
        let n = int(c.extent(1));
        let k = int(a.extent(pa ? 1 : 0));
        let lda = ld(a.stride(1));
        let ldb = ld(b.stride(1));
        let ldc = ld(c.stride(1));
        unsafe {{
            {p}gemm_(&tal as *u8, &tbl as *u8, &m, &n, &k, &alpha, a.as_ptr(), &lda, b.as_ptr(), &ldb, &beta,
                   c.as_mut_ptr(), &ldc, 1usize, 1usize);
        }}
    }}
    fn trsm(s: Side, u: Uplo, t: Trans, d: Diag, alpha: {T}, a: View<{T}, 2>, b: View<mut {T}, 2>) {{
        require(a.extent(0) == a.extent(1), "linalg: trsm: the matrix is not square");
        require(a.extent(0) == b.extent(s == Side::Left ? 0 : 1),
                "linalg: trsm: the right-hand side does not have the extent of the matrix");
        let sl = side_letter(s);
        let ul = uplo_letter(u);
        let tl = trans_letter(t);
        let dl = diag_letter(d);
        let m = int(b.extent(0));
        let n = int(b.extent(1));
        let lda = ld(a.stride(1));
        let ldb = ld(b.stride(1));
        unsafe {{
            {p}trsm_(&sl as *u8, &ul as *u8, &tl as *u8, &dl as *u8, &m, &n, &alpha, a.as_ptr(), &lda,
                   b.as_mut_ptr(), &ldb, 1usize, 1usize, 1usize, 1usize);
        }}
    }}

    fn lu(a: View<mut {T}, 2>, piv: View<mut i32, 1>) -> Result<Unit, LinalgError> {{
        require(piv.len() == least(a.extent(0), a.extent(1)),
                "linalg: lu: there is not one pivot for each row or column, whichever are fewer");
        let m = int(a.extent(0));
        let n = int(a.extent(1));
        let lda = ld(a.stride(1));
        let mut info = 0i32;
        unsafe {{ {p}getrf(&m, &n, a.as_mut_ptr(), &lda, piv.as_mut_ptr(), &mut info); }}
        return outcome(info, LinalgErrorKind::Singular);
    }}
    fn lu_solve(t: Trans, lu: View<{T}, 2>, piv: View<i32, 1>, b: View<mut {T}, 2>) {{
        require(lu.extent(0) == lu.extent(1), "linalg: lu_solve: the matrix is not square");
        require(piv.len() == lu.extent(0), "linalg: lu_solve: there is not one pivot for each row");
        require(b.extent(0) == lu.extent(0), "linalg: lu_solve: the right-hand side does not have the rows of the matrix");
        check_pivots(piv, lu.extent(0));
        let tl = trans_letter(t);
        let n = int(lu.extent(0));
        let nrhs = int(b.extent(1));
        let lda = ld(lu.stride(1));
        let ldb = ld(b.stride(1));
        let mut info = 0i32;
        unsafe {{
            {p}getrs_(&tl as *u8, &n, &nrhs, lu.as_ptr(), &lda, piv.as_ptr(), b.as_mut_ptr(), &ldb, &mut info, 1usize);
        }}
        if info != 0i32 {{ panic("linalg: LAPACK refused an argument"); }}
    }}
    fn solve(a: View<mut {T}, 2>, b: View<mut {T}, 2>) -> Result<Unit, LinalgError> {{
        require(a.extent(0) == a.extent(1), "linalg: solve: the matrix is not square");
        require(b.extent(0) == a.extent(0), "linalg: solve: the right-hand side does not have the rows of the matrix");
        let mut piv = Array::<i32, 1>::new(a.extent(0));
        let n = int(a.extent(0));
        let nrhs = int(b.extent(1));
        let lda = ld(a.stride(1));
        let ldb = ld(b.stride(1));
        let mut info = 0i32;
        unsafe {{ {p}gesv(&n, &nrhs, a.as_mut_ptr(), &lda, piv.as_mut_ptr(), b.as_mut_ptr(), &ldb, &mut info); }}
        return outcome(info, LinalgErrorKind::Singular);
    }}
    fn solve_vec(a: View<mut {T}, 2>, b: View<mut {T}, 1>) -> Result<Unit, LinalgError> {{
        require(a.extent(0) == a.extent(1), "linalg: solve_vec: the matrix is not square");
        require(b.len() == a.extent(0), "linalg: solve_vec: the right-hand side does not have the rows of the matrix");
        let mut piv = Array::<i32, 1>::new(a.extent(0));
        let n = int(a.extent(0));
        let nrhs = 1i32;
        let lda = ld(a.stride(1));
        let ldb = ld(b.len());
        let mut info = 0i32;
        unsafe {{ {p}gesv(&n, &nrhs, a.as_mut_ptr(), &lda, piv.as_mut_ptr(), b.as_mut_ptr(), &ldb, &mut info); }}
        return outcome(info, LinalgErrorKind::Singular);
    }}
    fn inverse(a: View<mut {T}, 2>) -> Result<Unit, LinalgError> {{
        require(a.extent(0) == a.extent(1), "linalg: inverse: the matrix is not square");
        let mut piv = Array::<i32, 1>::new(a.extent(0));
        let n = int(a.extent(0));
        let lda = ld(a.stride(1));
        let mut info = 0i32;
        unsafe {{ {p}getrf(&n, &n, a.as_mut_ptr(), &lda, piv.as_mut_ptr(), &mut info); }}
        try outcome(info, LinalgErrorKind::Singular);
        // LAPACK says how much room it wants, then works in it.
        let mut want = {zero};
        let query = -1i32;
        unsafe {{ {p}getri(&n, a.as_mut_ptr(), &lda, piv.as_ptr(), &mut want as *mut {T}, &query, &mut info); }}
        let lwork = int(most({size} as isize, a.extent(0)));
        let mut work = Array::<{T}, 1>::new(lwork as isize);
        unsafe {{ {p}getri(&n, a.as_mut_ptr(), &lda, piv.as_ptr(), work.as_mut_ptr(), &lwork, &mut info); }}
        return outcome(info, LinalgErrorKind::Singular);
    }}
    fn cholesky(u: Uplo, a: View<mut {T}, 2>) -> Result<Unit, LinalgError> {{
        require(a.extent(0) == a.extent(1), "linalg: cholesky: the matrix is not square");
        let ul = uplo_letter(u);
        let n = int(a.extent(0));
        let lda = ld(a.stride(1));
        let mut info = 0i32;
        unsafe {{ {p}potrf_(&ul as *u8, &n, a.as_mut_ptr(), &lda, &mut info, 1usize); }}
        return outcome(info, LinalgErrorKind::NotPositiveDefinite);
    }}
    fn cholesky_solve(u: Uplo, l: View<{T}, 2>, b: View<mut {T}, 2>) {{
        require(l.extent(0) == l.extent(1), "linalg: cholesky_solve: the matrix is not square");
        require(b.extent(0) == l.extent(0), "linalg: cholesky_solve: the right-hand side does not have the rows of the matrix");
        let ul = uplo_letter(u);
        let n = int(l.extent(0));
        let nrhs = int(b.extent(1));
        let lda = ld(l.stride(1));
        let ldb = ld(b.stride(1));
        let mut info = 0i32;
        unsafe {{ {p}potrs_(&ul as *u8, &n, &nrhs, l.as_ptr(), &lda, b.as_mut_ptr(), &ldb, &mut info, 1usize); }}
        if info != 0i32 {{ panic("linalg: LAPACK refused an argument"); }}
    }}
    fn lstsq(a: View<mut {T}, 2>, b: View<mut {T}, 2>) -> Result<Unit, LinalgError> {{
        require(b.extent(0) == most(a.extent(0), a.extent(1)),
                "linalg: lstsq: the right-hand side does not have as many rows as the larger extent of the matrix");
        let tl = 78u8;
        let m = int(a.extent(0));
        let n = int(a.extent(1));
        let nrhs = int(b.extent(1));
        let lda = ld(a.stride(1));
        let ldb = ld(b.stride(1));
        let mut info = 0i32;
        let mut want = {zero};
        let query = -1i32;
        unsafe {{
            {p}gels_(&tl as *u8, &m, &n, &nrhs, a.as_mut_ptr(), &lda, b.as_mut_ptr(), &ldb, &mut want as *mut {T}, &query,
                   &mut info, 1usize);
        }}
        let lwork = int(most({size} as isize, 1));
        let mut work = Array::<{T}, 1>::new(lwork as isize);
        unsafe {{
            {p}gels_(&tl as *u8, &m, &n, &nrhs, a.as_mut_ptr(), &lda, b.as_mut_ptr(), &ldb, work.as_mut_ptr(), &lwork,
                   &mut info, 1usize);
        }}
        return outcome(info, LinalgErrorKind::Singular);
    }}
    fn eigh(u: Uplo, vectors: bool, a: View<mut {T}, 2>, w: View<mut {R}, 1>) -> Result<Unit, LinalgError> {{
        require(a.extent(0) == a.extent(1), "linalg: eigh: the matrix is not square");
        require(w.len() == a.extent(0), "linalg: eigh: there is not one value for each row");
        let jl = vectors ? 86u8 : 78u8;
        let ul = uplo_letter(u);
        let n = int(a.extent(0));
        let lda = ld(a.stride(1));
        let mut info = 0i32;
        let mut want = {zero};
        let query = -1i32;
{eigh}
        return outcome(info, LinalgErrorKind::NoConvergence);
    }}
    fn singular_values(a: View<mut {T}, 2>, s: View<mut {R}, 1>) -> Result<Unit, LinalgError> {{
        require(s.len() == least(a.extent(0), a.extent(1)),
                "linalg: singular_values: there is not one value for each row or column, whichever are fewer");
        let jl = 78u8;
        let m = int(a.extent(0));
        let n = int(a.extent(1));
        let lda = ld(a.stride(1));
        let ldu = 1i32;
        let mut none = {zero};
        let mut info = 0i32;
        let mut want = {zero};
        let query = -1i32;
{svals}
        return outcome(info, LinalgErrorKind::NoConvergence);
    }}
    fn svd(a: View<mut {T}, 2>, s: View<mut {R}, 1>, u: View<mut {T}, 2>, vt: View<mut {T}, 2>) -> Result<Unit, LinalgError> {{
        let k = least(a.extent(0), a.extent(1));
        require(s.len() == k, "linalg: svd: there is not one value for each row or column, whichever are fewer");
        require(u.extent(0) == a.extent(0) && u.extent(1) == k, "linalg: svd: 'u' does not have the rows of the matrix and one column for each value");
        require(vt.extent(0) == k && vt.extent(1) == a.extent(1), "linalg: svd: 'vt' does not have one row for each value and the columns of the matrix");
        let jl = 83u8;
        let m = int(a.extent(0));
        let n = int(a.extent(1));
        let lda = ld(a.stride(1));
        let ldu = ld(u.stride(1));
        let ldvt = ld(vt.stride(1));
        let mut info = 0i32;
        let mut want = {zero};
        let query = -1i32;
{svd}
        return outcome(info, LinalgErrorKind::NoConvergence);
    }}
}}
'''

# OpenBLAS 0.3.26 has a wrong `zdotc` for the processors it takes for
# `ARMV8SVE` (a Neoverse-V3): the eigenvalues of a matrix come out wrong, and
# nothing says so. Its assembly writes registers it does not declare; 0.3.28
# has the correction, Ubuntu 24.04 does not. What can go through this routine checks it first.
CHECK = r'''
/// Stops the program when `{p}dotc` is wrong, as that of OpenBLAS 0.3.26
/// is on some ARM processors: the routines of LAPACK call it, and would
/// give a wrong result without a word.
fn check_{p}dotc() {{
    let x: [2]{T} = [complex(1.0{f}, 2.0{f}), complex(3.0{f}, 4.0{f})];
    let y: [2]{T} = [complex(5.0{f}, 6.0{f}), complex(7.0{f}, 8.0{f})];
    let n = 2i32;
    let one = 1i32;
    let mut d = complex(0.0{f}, 0.0{f});
    unsafe {{ d = {p}dotc(&n, &x[0] as *{T}, &one, &y[0] as *{T}, &one); }}
    if d.re != 70.0{f} || d.im != -8.0{f} {{
        panic("linalg: the BLAS library computes {p}dotc wrongly on this processor; with OpenBLAS on ARM, use version 0.3.28 or later, or set OPENBLAS_CORETYPE=NEOVERSEN1");
    }}
}}
'''
CHECKED = ["dot", "trsv", "lu", "lu_solve", "solve", "solve_vec", "inverse",
           "cholesky", "cholesky_solve", "lstsq", "eigh", "singular_values",
           "svd"]

def with_check(impl, p):
    for f in CHECKED:
        impl, n = re.subn(r"(\n    fn %s\(.*\{\n)" % f,
                          r"\1        check_%sdotc();\n" % p, impl)
        assert n == 1, f
    return impl

def two_calls(call, extra_decl=""):
    """A workspace query, then the call in the room asked for."""
    q = call.replace("LWORK", "&query").replace("WORK", "&mut want as *mut {T}")
    r = call.replace("LWORK", "&lwork").replace("WORK", "work.as_mut_ptr()")
    return (extra_decl +
            "        unsafe {{\n            " + q + "\n        }}\n"
            "        let lwork = int(most({size} as isize, 1));\n"
            "        let mut work = Array::<{T}, 1>::new(lwork as isize);\n"
            "        unsafe {{\n            " + r + "\n        }}")

def body(p, T, R, cx):
    rw = lambda n: "        let mut rwork = Array::<{R}, 1>::new(most(%s, 1));\n" % n
    if cx:
        eigh = two_calls("{p}heev_(&jl as *u8, &ul as *u8, &n, a.as_mut_ptr(), &lda, w.as_mut_ptr(), WORK, LWORK, rwork.as_mut_ptr(), &mut info, 1usize, 1usize);",
                         rw("3 * a.extent(0) - 2"))
        svals = two_calls("{p}gesvd_(&jl as *u8, &jl as *u8, &m, &n, a.as_mut_ptr(), &lda, s.as_mut_ptr(), &mut none as *mut {T}, &ldu, &mut none as *mut {T}, &ldu, WORK, LWORK, rwork.as_mut_ptr(), &mut info, 1usize, 1usize);",
                          rw("5 * least(a.extent(0), a.extent(1))"))
        svd = two_calls("{p}gesvd_(&jl as *u8, &jl as *u8, &m, &n, a.as_mut_ptr(), &lda, s.as_mut_ptr(), u.as_mut_ptr(), &ldu, vt.as_mut_ptr(), &ldvt, WORK, LWORK, rwork.as_mut_ptr(), &mut info, 1usize, 1usize);",
                        rw("5 * k"))
    else:
        eigh = two_calls("{p}syev_(&jl as *u8, &ul as *u8, &n, a.as_mut_ptr(), &lda, w.as_mut_ptr(), WORK, LWORK, &mut info, 1usize, 1usize);")
        svals = two_calls("{p}gesvd_(&jl as *u8, &jl as *u8, &m, &n, a.as_mut_ptr(), &lda, s.as_mut_ptr(), &mut none as *mut {T}, &ldu, &mut none as *mut {T}, &ldu, WORK, LWORK, &mut info, 1usize, 1usize);")
        svd = two_calls("{p}gesvd_(&jl as *u8, &jl as *u8, &m, &n, a.as_mut_ptr(), &lda, s.as_mut_ptr(), u.as_mut_ptr(), &ldu, vt.as_mut_ptr(), &ldvt, WORK, LWORK, &mut info, 1usize, 1usize);")
    return eigh, svals, svd

def names(p, T, R, cx):
    f = "f32" if R == "f32" else ""
    return dict(
        p=p, T=T, R=R,
        dot="dotc" if cx else "dot", dotu="dotu" if cx else "dot",
        nrm2={"s": "snrm2", "d": "dnrm2", "c": "scnrm2", "z": "dznrm2"}[p],
        asum={"s": "sasum", "d": "dasum", "c": "scasum", "z": "dzasum"}[p],
        ger="geru" if cx else "ger", gerc="gerc" if cx else "ger",
        zero=("complex(0.0%s, 0.0%s)" % (f, f)) if cx else "0.0" + f,
        size="want.re" if cx else "want",
    )

out = [HEAD]
out.append('''
//===--------------------------------------------------------------------===//
// The routines
//===--------------------------------------------------------------------===//

extern "fortran" {
''')
for p, T, R, cx in TYPES:
    lines = FORTRAN.format(**names(p, T, R, cx)).split("\n")
    seen = []
    for l in lines:  # for reals, dot and dotu, ger and gerc are one routine
        if l and l not in seen:
            seen.append(l)
    out.append("\n".join(seen) + "\n")
out.append('''}

// With a letter among their arguments: `extern "fortran"` only takes a
// literal for one, so these are declared as C sees them, the lengths of
// the letters after the arguments, as gfortran and flang pass them.
extern "C" {
''')
for p, T, R, cx in TYPES:
    out.append((C + (C_COMPLEX if cx else C_REAL)).format(**names(p, T, R, cx)))
out.append("}\n")
for p, T, R, cx in TYPES:
    n = names(p, T, R, cx)
    eigh, svals, svd = body(p, T, R, cx)
    n2 = dict(n)
    n2["eigh"] = eigh.format(**n)
    n2["svals"] = svals.format(**n)
    n2["svd"] = svd.format(**n)
    if cx:
        out.append(CHECK.format(f="f32" if R == "f32" else "", **n))
    impl = IMPL.format(**n2)
    out.append(with_check(impl, p) if cx else impl)
text = "".join(out)
# A check of extents: `panic` takes its text as it is written.
text = re.sub(r'require\((.*?),\s*("linalg:[^"]*")\);', r'if !(\1) { panic(\2); }', text, flags=re.S)
open(sys.argv[1], "w").write(text)
