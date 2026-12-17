#ifndef PSCM_LINALG_H
#define PSCM_LINALG_H

#include "embed/eval.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Install (plague linalg) on a fresh VM before running the user's program. */
int pscm_linalg_register(pscm_vm *vm, pscm_error *error);

#ifdef __cplusplus
}
#endif
#endif
