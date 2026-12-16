#include "embed/compiled.h"

static scm_val tick(void *context, size_t count, const scm_val *args) {
    (void)count;
    if (!scm_is_fixnum(args[0]) || scm_to_fixnum(args[0]) != 2)
        pscm_fail("expected two");
    int *counter = context;
    *counter += 2;
    return scm_from_fixnum(*counter);
}

static int install(pscm_vm *vm, void *context, pscm_error *error) {
    return pscm_register(vm, "tick!", 1, 1, tick, context, error);
}

static int invalid(pscm_vm *vm, void *context, pscm_error *error) {
    return pscm_register(vm, "", 1, 1, tick, context, error);
}

int main(int argc, char **argv) {
    (void)argc;
    int counter = 40;
    if (pscm_compiled_main(argv, invalid, &counter) == 0) return 1;
    return pscm_compiled_main(argv, install, &counter) || counter != 42;
}
