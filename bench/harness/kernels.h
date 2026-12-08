/* C ABI shared by every variant of every kernel.
 * Sizes are signed 64-bit (Sverd `isize`). 2-D arrays are column-major:
 * element (i, j) of an n-by-m array is at index i + j*n. */
#ifndef SVERD_BENCH_KERNELS_H
#define SVERD_BENCH_KERNELS_H

#ifndef K_WEAK
#define K_WEAK
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* y += a*x */
void k_daxpy(long n, double a, const double *x, double *y) K_WEAK;
/* sum of x[i]*y[i] */
double k_dot(long n, const double *x, const double *y) K_WEAK;
/* sqrt(sum of x[i]^2) */
double k_norm(long n, const double *x) K_WEAK;
/* sum of exp(x[i]) */
double k_expsum(long n, const double *x) K_WEAK;
/* out[i] = x[0] + ... + x[i] */
void k_prefix(long n, const double *x, double *out) K_WEAK;
/* `sweeps` times: 5-point Jacobi sweep a -> b, then b -> a (interior only) */
void k_stencil(long nx, long ny, double *a, double *b, long sweeps) K_WEAK;
/* c += a*b, n-by-n, naive loop order j, k, i */
void k_dgemm(long n, const double *a, const double *b, double *c) K_WEAK;
/* y = A*x, A in CSR with 0-based 32-bit indices */
void k_spmv(long nrows, const int *rowptr, const int *col, const double *val,
            const double *x, double *y) K_WEAK;
/* softened gravitational accelerations, O(n^2) */
void k_nbody(long n, const double *x, const double *y, const double *z,
             const double *m, double *ax, double *ay, double *az) K_WEAK;
/* midpoint rule for f(x) = k*x*x on [a, b], f passed as a callback */
double k_integrate(double a, double b, long n, double k) K_WEAK;
/* b = transpose(a), n-by-n */
void k_transpose(long n, const double *a, double *b) K_WEAK;

#ifdef __cplusplus
}
#endif
#endif
