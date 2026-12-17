#include "linalg/linalg.h"
#include <string.h>

int main(void) {
    pscm_error error = {0};
    pscm_vm *vm = pscm_vm_create(NULL, &error);
    pscm_handle *retained = NULL;
    int passed = 0;
    scm_val proc, value;
    if (!vm || !pscm_linalg_register(vm, &error)) goto done;
    if (pscm_eval(vm, "init.scm",
            "(import (scheme base) (plague linalg))"
            "(let ((a (matrix 1 1 '#(2))) (b (matrix 1 1 '#(7))))"
            "  (lambda () (= (matrix-ref (matrix-solve a b) 0 0) 3.5)))",
            &proc, &error) != PSCM_OK) goto done;
    retained = pscm_retain(vm, proc);
    if (!retained || !pscm_vm_collect(vm)) goto done;
    if (pscm_eval(vm, "singular.scm",
            "(matrix-solve (matrix 1 1 '#(0)) (matrix 1 1 '#(1)))",
            NULL, &error) != PSCM_ERROR || !strstr(error.message, "singular coefficient matrix")) goto done;
    if (!pscm_vm_collect(vm)) goto done;
    passed = pscm_call(vm, pscm_value(retained), 0, NULL, &value, &error) && value == SCM_TRUE;
done:
    if (!passed) fprintf(stderr, "matrix recovery failed: %s\n", error.message);
    if (retained) pscm_release(retained);
    pscm_vm_destroy(vm);
    return passed ? 0 : 1;
}
