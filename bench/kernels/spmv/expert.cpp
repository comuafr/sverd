extern "C" void k_spmv(long nrows, const int *__restrict rowptr,
                       const int *__restrict col, const double *__restrict val,
                       const double *__restrict x, double *__restrict y) {
  for (long i = 0; i < nrows; ++i) {
    const long lo = rowptr[i], hi = rowptr[i + 1];
    double s = 0.0;
#pragma omp simd reduction(+ : s)
    for (long k = lo; k < hi; ++k)
      s += val[k] * x[col[k]];
    y[i] = s;
  }
}
