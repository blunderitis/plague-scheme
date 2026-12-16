#include "compiled.h"
#include "internal.h"
#include "repl/loop.h"
#include <string.h>
#include <limits.h>

typedef struct {
    pscm_vm *vm;
    const pscm_compiled_import *imports;
    const pscm_compiled_library *libraries;
    const pscm_compiled_slot *bindings;
    form_t *source;
    const char *filename;
    void (*run)(void);
} compiled_program;

static scm_val run(void *context, size_t argc, const scm_val *argv) {
    (void)argc;
    (void)argv;
    compiled_program *program = context;
    program->source = pscm_own_form(program->vm, NULL, program->filename);
    if (!program->source) scm_runtime_error("out of memory");
    program->vm->current_form = program->source;
    for (const pscm_compiled_library *lib = program->libraries; lib && lib->declaration; lib++)
        pscm_register_compiled_library(program->vm, lib);
    pscm_error error;
    for (const pscm_compiled_import *i = program->imports; i->name; i++) {
        if (!strcmp(i->name, "%parameterize")) *i->slot = pscm_parameterize_procedure(program->vm);
        else if (!strcmp(i->name, "%run-control")) *i->slot = pscm_compiled_entry(program->vm);
        else if (!pscm_lookup(program->vm, i->name, i->slot, &error)) pscm_fail(error.message);
    }
    program->run();
    for (const pscm_compiled_slot *b = program->bindings; b && b->name; b++)
        pscm_define(program->vm->global, b->name, SCM_VOID)->compiled_slot = b->value;
    return SCM_VOID;
}

int pscm_run_compiled(char **argv, const pscm_compiled_import *imports, scm_val *const *roots,
                      const pscm_compiled_library *libraries, void (*program)(void)) {
    return pscm_run_compiled_repl(argv, imports, roots, libraries, NULL, program);
}

int pscm_run_compiled_repl(char **argv, const pscm_compiled_import *imports, scm_val *const *roots,
                           const pscm_compiled_library *libraries, const pscm_compiled_slot *bindings,
                           void (*program)(void)) {
    return pscm_run_compiled_host(argv, imports, roots, libraries, bindings, program, NULL, NULL);
}

int pscm_run_compiled_host(char **argv, const pscm_compiled_import *imports, scm_val *const *roots,
                           const pscm_compiled_library *libraries, const pscm_compiled_slot *bindings,
                           void (*program)(void), pscm_compiled_init init, void *host_context) {
    pscm_error error;
    file_resolver_t files = {0};
    pscm_vm *vm = pscm_cli_create((const char *const *)argv, &files, &error);
    if (!vm) return 1;
    if (init && !init(vm, host_context, &error))
        return pscm_cli_finish(vm, &files, PSCM_ERROR, &error);
    pscm_vm_set_budget(vm, UINT_MAX);
    vm->compiled_roots = roots;
    compiled_program context = {vm, imports, libraries, bindings, NULL, argv[0], program};
    pscm_status status = PSCM_OK;
    if (!pscm_with_vm(vm, run, &context, 0, NULL, NULL, &error))
        status = error.status;
    else if (bindings)
        status = pscm_cli_run(vm, NULL, 1, &error);
    if (context.source) pscm_release_form(vm, context.source);
    return pscm_cli_finish(vm, &files, status, &error);
}
