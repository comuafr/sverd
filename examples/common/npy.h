/* Écrit un tableau au format .npy de NumPy (version 1.0), pour les
 * références C et C++ des exemples. Les éléments sont donnés dans l'ordre
 * de Fortran (premier indice le plus rapide), celui de Sverd. */
#ifndef SVERD_EXAMPLES_NPY_H
#define SVERD_EXAMPLES_NPY_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* descr : "<f8", "<f4", "<u8"... ; shape : rank extents ; size : octets
 * d'un élément. Arrête le programme si le fichier ne s'écrit pas. */
static void npy_write(const char *path, const char *descr, int rank,
                      const long *shape, size_t size, const void *data) {
  char dict[256], dims[128] = "";
  size_t count = 1;
  for (int d = 0; d < rank; ++d) {
    char one[32];
    snprintf(one, sizeof one, d + 1 < rank || rank == 1 ? "%ld, " : "%ld",
             shape[d]);
    strcat(dims, one);
    count *= (size_t)shape[d];
  }
  int n = snprintf(dict, sizeof dict,
                   "{'descr': '%s', 'fortran_order': True, 'shape': (%s), }",
                   descr, dims);
  while ((10 + n + 1) % 64 != 0)
    dict[n++] = ' ';
  dict[n++] = '\n';
  unsigned char head[10] = {0x93, 'N', 'U', 'M', 'P', 'Y', 1, 0,
                            (unsigned char)(n % 256), (unsigned char)(n / 256)};
  FILE *f = fopen(path, "wb");
  if (!f || fwrite(head, 1, 10, f) != 10 || fwrite(dict, 1, (size_t)n, f) != (size_t)n ||
      fwrite(data, size, count, f) != count || fclose(f) != 0) {
    fprintf(stderr, "cannot write %s\n", path);
    exit(1);
  }
}

/* "<prefix>_<name>.npy" dans buf. */
static const char *npy_name(char *buf, size_t n, const char *prefix,
                            const char *name) {
  snprintf(buf, n, "%s_%s.npy", prefix, name);
  return buf;
}

#endif
