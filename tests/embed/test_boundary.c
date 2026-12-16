#include "embed/eval.h"
#include "runtime/prims.h"
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s (%s)\n", __LINE__, #expr, error.message); return 1; } } while (0)

static int contains(FILE *stream, const char *expected) {
    char text[64];
    rewind(stream);
    size_t n = fread(text, 1, sizeof(text), stream);
    return n == strlen(expected) && !memcmp(text, expected, n);
}

static scm_val echo_values(void *context, size_t count, const scm_val *args) {
    (void)context;
    return scm_make_values_array(count, args);
}

static scm_val make_sequences(void *context, size_t argc, const scm_val *args) {
    (void)context; (void)argc; (void)args;
    scm_val x = scm_from_fixnum(42);
    scm_val list = scm_list_n(17, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x);
    scm_val text = scm_string_n(1, scm_make_char(0x3bb));
    scm_val bytes = scm_bytevector_n(1, x);
    return scm_vector_n(4, scm_length(list), scm_string_append_n(2, text, text),
                        scm_bytevector_append_n(2, bytes, bytes), scm_list_n(0));
}

static scm_val oversized_closure(void *context, size_t argc, const scm_val *argv) {
    (void)context; (void)argc; (void)argv;
    return scm_make_closure(NULL, SIZE_MAX / sizeof(scm_val) + 1);
}

static scm_val return_foreign(void *context, size_t argc, const scm_val *argv) {
    (void)argc; (void)argv;
    return pscm_value(context);
}

static scm_val send_to_other(void *context, size_t argc, const scm_val *argv) {
    (void)argc; (void)argv;
    pscm_error error;
    if (pscm_eval(context, "other", "(display (read-line) (current-error-port))", NULL, &error) != PSCM_OK)
        pscm_fail(error.message);
    return SCM_VOID;
}

int main(void) {
    pscm_error error = {0};
    FILE *input = tmpfile(), *output = tmpfile(), *diagnostics = tmpfile();
    FILE *other_input = tmpfile(), *other_errors = tmpfile();
    CHECK(input && output && diagnostics && other_input && other_errors);
    fputs("\nabc\n", input);
    fputs("other", other_input);
    rewind(input);
    rewind(other_input);
    pscm_vm *vm = pscm_vm_create_with_ports(input, output, diagnostics, &error);
    pscm_vm *other = pscm_vm_create_with_ports(other_input, NULL, other_errors, &error);
    CHECK(vm && other);
    CHECK(pscm_register(vm, "other", 0, 0, send_to_other, other, &error));
    CHECK(pscm_register(vm, "echo-values", 0, SCM_VALUES_MAX, echo_values, NULL, &error));
    CHECK(pscm_register(vm, "sequences", 0, 0, make_sequences, NULL, &error));
    scm_val value, item;
    CHECK(pscm_eval(vm, "sequences", "(equal? (sequences) '#(17 \"\\x3bb;\\x3bb;\" #u8(42 42) ()))",
                    &value, &error) == PSCM_OK && value == SCM_TRUE);
    CHECK(pscm_eval(vm, "save", "(define saved (current-error-port))", NULL, &error) == PSCM_OK);
    CHECK(pscm_vm_collect(vm));
    CHECK(pscm_eval(vm, "callback", "(lambda (x) x)", &value, &error) == PSCM_OK);
    pscm_handle *callback = pscm_retain(vm, value);
    CHECK(callback && !pscm_retain(other, value));
    CHECK(!pscm_call(other, value, 0, NULL, NULL, &error) && strstr(error.message, "different VM"));
    CHECK(pscm_eval(other, "foreign", "(list 'other)", &item, &error) == PSCM_OK);
    pscm_handle *foreign = pscm_retain(other, item);
    CHECK(foreign && !pscm_call(vm, value, 1, &item, NULL, &error) && strstr(error.message, "different VM"));
    CHECK(pscm_register(vm, "foreign", 0, 0, return_foreign, foreign, &error));
    CHECK(pscm_eval(vm, "bad-return", "(define unsafe (foreign))", NULL, &error) == PSCM_ERROR);
    CHECK(strstr(error.message, "different VM"));
    CHECK(!pscm_lookup(vm, "unsafe", &item, &error));
    CHECK(!pscm_with_vm(vm, oversized_closure, NULL, 0, NULL, NULL, &error));
    CHECK(strstr(error.message, "closure too large"));
    CHECK(!pscm_with_vm(vm, NULL, NULL, 0, NULL, NULL, &error));
    CHECK(!pscm_call(vm, pscm_value(callback), 1, NULL, &value, &error) && value == SCM_VOID);
    CHECK(!pscm_lookup(vm, NULL, &value, &error));
    CHECK(!pscm_lookup(vm, "saved", NULL, &error));
    CHECK(pscm_eval(vm, "null", NULL, NULL, &error) == PSCM_ERROR);
    CHECK(pscm_vm_collect(vm) && pscm_vm_collect(other));
    item = scm_from_fixnum(42);
    CHECK(pscm_call(vm, pscm_value(callback), 1, &item, &value, &error) && value == item);
    pscm_release(callback);
    CHECK(pscm_register(vm, "foreign", 0, 0, echo_values, NULL, &error));
    pscm_release(foreign);
    CHECK(pscm_eval(vm, "io",
        "(write (read-line)) (other) (write-char (peek-char) saved)"
        "(write-char (read-char)) (display (read-line (current-input-port)) saved)"
        "(newline) (flush-output-port saved) (eof-object? (read-char))", &value, &error) == PSCM_OK);
    CHECK(value == SCM_TRUE && contains(output, "\"\"a\n") && contains(diagnostics, "abc") && contains(other_errors, "other"));

    CHECK(pscm_eval(vm, "zero", "(values)", &value, &error) == PSCM_OK);
    CHECK(!scm_values_count(value) && !scm_values_ref(value, 0, &item));
    CHECK(pscm_eval(vm, "one", "(values #f)", &value, &error) == PSCM_OK);
    CHECK(scm_values_count(value) == 1 && scm_values_ref(value, 0, &item) && item == SCM_FALSE);
    CHECK(pscm_eval(vm, "many", "(lambda () (echo-values 4 'five))", &value, &error) == PSCM_OK);
    CHECK(pscm_call(vm, value, 0, NULL, &value, &error));
    pscm_handle *values = pscm_retain(vm, value);
    CHECK(values && pscm_vm_collect(vm));
    CHECK(scm_values_count(pscm_value(values)) == 2);
    CHECK(scm_values_ref(pscm_value(values), 1, &item) && scm_is_symbol(item));
    CHECK(!scm_values_ref(pscm_value(values), 2, &item));
    pscm_release(values);
    CHECK(pscm_eval(vm, "consume", "(call-with-values (lambda () (values 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16)) +)", &value, &error) == PSCM_OK);
    CHECK(scm_to_fixnum(value) == 136);

    CHECK(pscm_eval(vm, "raise", "(lambda () (raise #f))", &value, &error) == PSCM_OK);
    CHECK(!pscm_call(vm, value, 0, NULL, &value, &error));
    CHECK(error.has_condition && error.condition == SCM_FALSE);
    CHECK(pscm_eval(vm, "condition", "(dynamic-wind (lambda () #t) (lambda () (error \"bad\" 7 'tag)) (lambda () #t))", NULL, &error) == PSCM_ERROR);
    CHECK(error.has_condition && !strcmp(error.message, "bad"));
    pscm_handle *condition = pscm_retain(vm, error.condition);
    CHECK(condition && pscm_vm_collect(vm));
    CHECK(scm_error_objectp(pscm_value(condition)) == SCM_TRUE);
    CHECK(scm_to_fixnum(scm_car(scm_error_irritants(pscm_value(condition)))) == 7);
    pscm_release(condition);
    CHECK(pscm_eval(vm, "resume", "(with-exception-handler (lambda (x) (values x 2)) (lambda () (raise-continuable 1)))", &value, &error) == PSCM_OK);
    CHECK(scm_values_count(value) == 2 && !error.has_condition);
    CHECK(pscm_eval(vm, "secondary", "(with-exception-handler (lambda (x) #f) (lambda () (raise 'first)))", NULL, &error) == PSCM_ERROR);
    CHECK(error.has_condition && scm_error_objectp(error.condition) == SCM_TRUE);
    CHECK(pscm_eval(vm, "close", "(close-output-port saved) (display 42 saved)", NULL, &error) == PSCM_ERROR);
    CHECK(!error.has_condition && strstr(error.message, "closed"));
    CHECK(pscm_eval(vm, "recover", "(+ 2 3)", &value, &error) == PSCM_OK && scm_to_fixnum(value) == 5);
    pscm_vm_destroy(other);
    pscm_vm_destroy(vm);
    CHECK(fseek(diagnostics, 0, SEEK_END) == 0 && fputs("!", diagnostics) >= 0);
    CHECK(contains(diagnostics, "abc!"));
    fclose(input); fclose(output); fclose(diagnostics); fclose(other_input); fclose(other_errors);
    return 0;
}
