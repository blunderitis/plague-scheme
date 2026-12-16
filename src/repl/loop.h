#ifndef PSCM_REPL_LOOP_H
#define PSCM_REPL_LOOP_H
#include "embed/files.h"

/* Process setup for the file runner and standalone compiled programs. */
pscm_vm *pscm_cli_create(const char *const *argv, file_resolver_t *files, pscm_error *error);
pscm_status pscm_cli_run(pscm_vm *vm, const char *path, int interactive, pscm_error *error);
int pscm_cli_finish(pscm_vm *vm, file_resolver_t *files, pscm_status status, const pscm_error *error);
#endif
