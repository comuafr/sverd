// Block comments, which nest (docs/PLAN.md, §3.1): the one token of Sverd
// that a regular expression cannot describe.
#include "tree_sitter/parser.h"

void *tree_sitter_sverd_external_scanner_create(void) { return 0; }
void tree_sitter_sverd_external_scanner_destroy(void *P) { (void)P; }
unsigned tree_sitter_sverd_external_scanner_serialize(void *P, char *Buffer) {
  (void)P;
  (void)Buffer;
  return 0;
}
void tree_sitter_sverd_external_scanner_deserialize(void *P,
                                                    const char *Buffer,
                                                    unsigned Length) {
  (void)P;
  (void)Buffer;
  (void)Length;
}

bool tree_sitter_sverd_external_scanner_scan(void *P, TSLexer *L,
                                             const bool *Valid) {
  (void)P;
  if (!Valid[0])
    return false;
  while (L->lookahead == ' ' || (L->lookahead >= '\t' && L->lookahead <= '\r'))
    L->advance(L, true);
  if (L->lookahead != '/')
    return false;
  L->advance(L, false);
  if (L->lookahead != '*')
    return false;
  L->advance(L, false);
  for (unsigned Depth = 1; Depth != 0;) {
    if (L->eof(L))
      return false;
    int32_t C = L->lookahead;
    L->advance(L, false);
    if (C == '/' && L->lookahead == '*') {
      ++Depth;
      L->advance(L, false);
    } else if (C == '*' && L->lookahead == '/') {
      --Depth;
      L->advance(L, false);
    }
  }
  L->result_symbol = 0;
  return true;
}
