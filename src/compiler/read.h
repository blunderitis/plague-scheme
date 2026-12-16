#ifndef PSCM_READ_H
#define PSCM_READ_H

#include "parser.h"
#include "runtime/types.h"

enum { SOURCE_LIMIT = 64 * 1024 };

int pscm_source_too_long(const char *source);
scm_val scm_datum_value(ast_node_t *node);

#endif
