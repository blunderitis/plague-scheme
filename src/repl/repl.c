#include "loop.h"
#ifdef PSCM_ENABLE_LINALG
#include "linalg/linalg.h"
#endif
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    int first = 1;
    unsigned long steps = 0;
    int has_budget = first < argc && !strcmp(argv[first], "--steps");
    if (has_budget) {
        char *end = NULL;
        errno = 0;
        if (++first < argc && argv[first][0] >= '0' && argv[first][0] <= '9')
            steps = strtoul(argv[first], &end, 10);
        if (!end || *end || errno == ERANGE || steps > UINT_MAX) {
            fputs("--steps requires an unsigned integer\n", stderr);
            return 1;
        }
        first++;
    }
    if (first < argc && !strcmp(argv[first], "--editor")) {
        if (first + 1 != argc) return 1;
        const char *args[] = {argv[0], NULL};
        return pscm_editor(args, steps);
    }
    int prompt = first == argc || !strcmp(argv[first], "--repl");
    if (prompt && first < argc) first++;
    const char *terminal_argv[] = {argv[0], NULL};
    const char *const *script_argv = argc > first ? (const char *const *)(argv + first) : terminal_argv;
    pscm_error error;
    file_resolver_t files = {0};
    pscm_vm *vm = pscm_cli_create(script_argv, &files, &error);
    if (!vm) return 1;
#ifdef PSCM_ENABLE_LINALG
    if (!pscm_linalg_register(vm, &error))
        return pscm_cli_finish(vm, &files, PSCM_ERROR, &error);
#endif
    if (has_budget) pscm_vm_set_budget(vm, (unsigned)steps);
    pscm_status status = pscm_cli_run(vm, argv[first], prompt, &error);
    return pscm_cli_finish(vm, &files, status, &error);
}
