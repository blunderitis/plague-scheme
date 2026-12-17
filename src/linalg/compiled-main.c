#include "embed/compiled.h"
#include "linalg.h"

static int install(pscm_vm *vm, void *context, pscm_error *error) {
    (void)context;
    return pscm_linalg_register(vm, error);
}

int main(int argc, char **argv) {
    (void)argc;
    return pscm_compiled_main(argv, install, NULL);
}
