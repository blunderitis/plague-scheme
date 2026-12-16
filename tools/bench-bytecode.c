/* Linux benchmark. See docs/BYTECODE-PROTOTYPE.md for link options. */
#define _POSIX_C_SOURCE 200809L
#include "embed/eval.h"
#include "runtime/session.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { SAMPLES = 20000, WARMUP = 1000 };
static uint64_t latency[SAMPLES], pauses[SAMPLES], allocated;
static size_t collections;

static uint64_t now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

/* The session allocator requests a zero-filled block including its header.
   Account for linked calloc calls; the measurement loop itself allocates none. */
void *__real_calloc(size_t count, size_t size);
void *__wrap_calloc(size_t count, size_t size) {
    allocated += count * size;
    return __real_calloc(count, size);
}

void __real_scm_runtime_collect(scm_runtime_session_t *, scm_trace_fn, void *);
void __wrap_scm_runtime_collect(scm_runtime_session_t *session, scm_trace_fn roots, void *ctx) {
    uint64_t start = now();
    __real_scm_runtime_collect(session, roots, ctx);
    if (collections == SAMPLES) abort();
    pauses[collections++] = now() - start;
}

static int order(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static int measure(const char *name, const char *expr, int arena) {
    pscm_error error = {0};
    pscm_vm *vm = pscm_vm_create(NULL, &error);
    pscm_handle *procedure = NULL;
    int ok = 0;
    scm_val proc, value;
    pscm_handle *symbols[4] = {0};
    if (!vm || !pscm_vm_collect(vm)) goto done;
    pscm_memory_stats baseline = pscm_vm_memory(vm);
    if (!pscm_vm_set_gc_interval(vm, 256 * 1024) ||
        pscm_eval(vm, "callback", expr, &proc, &error) != PSCM_OK ||
        !(procedure = pscm_retain(vm, proc))) goto done;
    const char *names[] = {"'attack", "'chase", "'wander", "'idle"};
    for (int i = 0; i < 4; ++i)
        if (pscm_eval(vm, "expected", names[i], &value, &error) != PSCM_OK ||
            !(symbols[i] = pscm_retain(vm, value))) goto done;
    size_t peak = 0;
    for (int i = -WARMUP; i < SAMPLES; ++i) {
        if (!i) { collections = 0; allocated = 0; }
        int d = (i + WARMUP) % 20, wandering = (i % 2 == 0), expired = (i % 3 == 0);
        scm_val args[] = {scm_from_fixnum(d), wandering ? SCM_TRUE : SCM_FALSE, expired ? SCM_TRUE : SCM_FALSE};
        uint64_t start = now();
        if (!pscm_call(vm, pscm_value(procedure), arena ? 3 : 0, args, &value, &error)) goto done;
        uint64_t elapsed = now() - start;
        if (value != (arena ? pscm_value(symbols[d < 1.5 ? 0 : d < 15 ? 1 : (wandering != expired) ? 2 : 3]) : SCM_TRUE))
            goto done;
        if (i >= 0) {
            latency[i] = elapsed;
            size_t bytes = pscm_vm_memory(vm).heap_bytes;
            if (peak < bytes) peak = bytes;
        }
    }
    uint64_t total = allocated;
    qsort(latency, SAMPLES, sizeof(*latency), order);
    qsort(pauses, collections, sizeof(*pauses), order);
    printf("%s: median=%llu ns p99=%llu ns calloc=%llu B/call peak=%zu B gc=%zu gc_p99=%llu ns\n",
           name, (unsigned long long)latency[SAMPLES/2], (unsigned long long)latency[SAMPLES*99/100],
           (unsigned long long)(total/SAMPLES), peak, collections,
           (unsigned long long)(collections ? pauses[collections*99/100] : 0));
    pscm_release(procedure);
    procedure = NULL;
    for (int i = 0; i < 4; ++i) { pscm_release(symbols[i]); symbols[i] = NULL; }
    if (!pscm_vm_collect(vm)) goto done;
    pscm_memory_stats after = pscm_vm_memory(vm);
    printf("after release and collection: %zu bytes, %zu live source forms\n", after.heap_bytes, after.source_forms);
    ok = after.source_forms == baseline.source_forms && after.heap_bytes == baseline.heap_bytes;
done:
    if (!ok) fprintf(stderr, "%s failed: %s\n", name, error.message);
    for (int i = 0; i < 4; ++i) if (symbols[i]) pscm_release(symbols[i]);
    if (procedure) pscm_release(procedure);
    if (vm) pscm_vm_destroy(vm);
    return ok;
}

int main(void) {
    return !(measure("empty", "(lambda () #t)", 0) &&
             measure("decision", "(lambda (d w e) (cond ((< d 1.5) 'attack) ((< d 15) 'chase)"
                     " ((if e (not w) w) 'wander) (else 'idle)))", 1));
}
