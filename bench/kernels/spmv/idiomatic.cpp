extern "C" void k_spmv(long nrows, const int *rowptr, const int *col,
                       const double *val, const double *x, double *y) {
  for (long i = 0; i < nrows; ++i) {
    double s = 0.0;
    for (int k = rowptr[i]; k < rowptr[i + 1]; ++k)
      s += val[k] * x[col[k]];
    y[i] = s;
  }
}
