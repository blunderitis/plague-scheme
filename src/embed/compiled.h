#ifndef PSCM_COMPILED_H
#define PSCM_COMPILED_H
#include "eval.h"
#ifdef __cplusplus
extern "C" {
#endif

// Entry point for generated programs that import evaluator-backed procedures.
typedef struct {
    const char *name;
    scm_val *slot;
} pscm_compiled_import;

typedef struct {
    const char *name;
    scm_val *value;
} pscm_compiled_slot;

typedef struct {
    size_t index;
    const char *key;
} pscm_compiled_key;

typedef struct {
    const char *name;
    const pscm_compiled_key *keys;
} pscm_compiled_syntax;

typedef struct {
    const char *declaration;
    const char *filename;
    const pscm_compiled_slot *slots;
    const pscm_compiled_syntax *syntax;
} pscm_compiled_library;

int pscm_run_compiled(char **argv, const pscm_compiled_import *imports, scm_val *const *roots,
                      const pscm_compiled_library *libraries, void (*program)(void));
int pscm_run_compiled_repl(char **argv, const pscm_compiled_import *imports, scm_val *const *roots,
                           const pscm_compiled_library *libraries, const pscm_compiled_slot *bindings,
                           void (*program)(void));

// With pscm --host the generated program supplies this entry point.
// init runs on the new VM before Scheme library or program initialization.
typedef int (*pscm_compiled_init)(pscm_vm *vm, void *context, pscm_error *error);
int pscm_compiled_main(char **argv, pscm_compiled_init init, void *context);

int pscm_run_compiled_host(char **argv, const pscm_compiled_import *imports, scm_val *const *roots,
                           const pscm_compiled_library *libraries, const pscm_compiled_slot *bindings,
                           void (*program)(void), pscm_compiled_init init, void *context);
#ifdef __cplusplus
}
#endif
#endif
