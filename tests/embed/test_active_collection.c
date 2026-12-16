#include "embed/eval.h"
#include <string.h>

typedef struct {
    pscm_vm *vm;
    size_t previous, peak, drops;
} sample_t;

static scm_val sample(void *data, size_t argc, const scm_val *argv) {
    (void)argc; (void)argv;
    sample_t *s = data;
    size_t bytes = pscm_vm_memory(s->vm).heap_bytes;
    if (s->peak < bytes) s->peak = bytes;
    if (bytes < s->previous) s->drops++;
    s->previous = bytes;
    return SCM_VOID;
}

static scm_val reenter(void *data, size_t argc, const scm_val *argv) {
    (void)argc; (void)argv;
    pscm_vm *vm = data;
    scm_val temporary = scm_cons(scm_from_fixnum(37), SCM_NIL);
    pscm_error error;
    if (pscm_vm_set_gc_interval(vm, 0)) pscm_fail("changed collection interval in a callback");
    if (pscm_eval(vm, "nested", "(list (make-string 8192) (vector 2 3))", NULL, &error) != PSCM_OK)
        pscm_fail(error.message);
    return scm_car(temporary);
}

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s (%s)\n", \
    __LINE__, #expr, error.message); return 1; } } while (0)

int main(void) {
    pscm_error error = {0};
    pscm_vm *vm = pscm_vm_create(NULL, &error);
    CHECK(vm);
    sample_t s = {.vm = vm};
    CHECK(pscm_register(vm, "sample", 0, 0, sample, &s, &error));
    CHECK(pscm_register(vm, "reenter", 0, 0, reenter, vm, &error));
    pscm_vm_set_budget(vm, 4000000);
    scm_val result;
    const char *work =
        "(let loop ((i 0)) (if (= i 50000) 7"
        " (begin (make-string 4096 #\\x) (sample) (loop (+ i 1)))))";
    CHECK(pscm_eval(vm, "manual", work, NULL, &error) == PSCM_ERROR);
    CHECK(strstr(error.message, "session memory limit"));
    CHECK(pscm_vm_collect(vm));
    pscm_memory_stats baseline = pscm_vm_memory(vm);
    s = (sample_t){.vm = vm};
    CHECK(pscm_vm_set_gc_interval(vm, 1024 * 1024));
    CHECK(pscm_eval(vm, "automatic", work, &result, &error) == PSCM_OK);
    CHECK(result == scm_from_fixnum(7) && s.drops > 100 && s.peak < baseline.heap_bytes + 2 * 1024 * 1024);
    printf("50,000 discarded 4 KiB strings: sampled peak %zu bytes, %zu heap decreases\n", s.peak, s.drops);
    CHECK(pscm_vm_collect(vm) && pscm_vm_memory(vm).heap_bytes == baseline.heap_bytes);
    CHECK(!pscm_vm_memory(vm).source_forms);

    /* Both single-expression procedures fit the bytecode subset. Keep an
       allocated operand live across a collection in a later operand. */
    s = (sample_t){.vm = vm};
    CHECK(pscm_eval(vm, "call-operands",
                    "(let ((step (lambda (n bytes ignored) (+ n (string-length bytes)))))"
                    " (let loop ((n 0)) (if (= n 20480000) n"
                    "  (loop (step n (make-string 4096) (sample))))))", &result, &error) == PSCM_OK);
    CHECK(result == scm_from_fixnum(20480000) && s.drops > 10 &&
          s.peak < baseline.heap_bytes + 2 * 1024 * 1024);
    CHECK(pscm_vm_collect(vm) && pscm_vm_memory(vm).heap_bytes == baseline.heap_bytes);
    CHECK(pscm_vm_memory(vm).source_forms == baseline.source_forms);

    /* Keep more closures than the weak symbol table can hold. The unused
       alternatives must never intern their names or pin them through code. */
    pscm_handle *choices[1100];
    scm_val choose = SCM_TRUE;
    for (size_t i = 0; i < sizeof(choices) / sizeof(*choices); ++i) {
        char source[80];
        snprintf(source, sizeof(source), "(lambda (b) (if b 42 'unused%zu))", i);
        CHECK(pscm_eval(vm, "choice", source, &result, &error) == PSCM_OK);
        choices[i] = pscm_retain(vm, result);
        CHECK(choices[i] && pscm_call(vm, result, 1, &choose, &result, &error));
        CHECK(result == scm_from_fixnum(42));
    }
    CHECK(pscm_vm_collect(vm));
    choose = SCM_FALSE;
    CHECK(pscm_call(vm, pscm_value(choices[0]), 1, &choose, &result, &error));
    CHECK(scm_is_symbol(result) && !strcmp(((scm_symbol_t *)scm_to_ptr(result))->name, "unused0"));
    for (size_t i = 0; i < sizeof(choices) / sizeof(*choices); ++i) pscm_release(choices[i]);
    CHECK(pscm_vm_collect(vm) && pscm_vm_memory(vm).heap_bytes == baseline.heap_bytes);
    CHECK(pscm_vm_memory(vm).source_forms == baseline.source_forms);

    CHECK(pscm_vm_set_gc_interval(vm, 1));
    CHECK(pscm_eval(vm, "callbacks", "(reenter)", &result, &error) == PSCM_OK);
    CHECK(result == scm_from_fixnum(37));
    scm_val proc;
    CHECK(pscm_eval(vm, "procedure", "(lambda (x) (make-string 8192) (reenter) (car x))",
                    &proc, &error) == PSCM_OK);
    pscm_handle *saved = pscm_retain(vm, proc);
    CHECK(saved && pscm_eval(vm, "argument", "(list 42)", &result, &error) == PSCM_OK);
    CHECK(pscm_call(vm, pscm_value(saved), 1, &result, &result, &error));
    CHECK(result == scm_from_fixnum(42));
    pscm_release(saved);
    CHECK(pscm_vm_set_gc_interval(vm, 0));
    CHECK(pscm_vm_collect(vm) && pscm_vm_memory(vm).heap_bytes == baseline.heap_bytes);
    pscm_vm_destroy(vm);
    return 0;
}
