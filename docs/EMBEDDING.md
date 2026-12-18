# Plague Scheme Embedding API

A C or C++ host can evaluate Scheme source in a persistent VM or link Scheme programs compiled to C. For a first integration, the complete example creates a VM, defines a Scheme procedure and calls it from C. [Evaluator example](#complete-embedding-example) · [Compiled host setup](#register-native-procedures-in-a-compiled-application) · [Documentation index](README.md)

## Persistent source evaluator

Link `plague_scheme_embed` and include `embed/eval.h`. Create a VM with
`pscm_vm_create`. Its borrowed FILE stream receives explicit Scheme output.
Call `pscm_eval(vm, filename, source, &result, &error)` with a NUL-terminated
source buffer. Later submissions see earlier definitions and mutations. On
`PSCM_INCOMPLETE`, append more input and resubmit the accumulated buffer.
Parsing completes before any form in a submission executes. A runtime
error preserves earlier effects. Read `error.message` after failure.

### Streams, conditions and return values

Use `pscm_vm_create_with_ports(input, output, diagnostics, &error)` to
set the three textual ports for a VM. A null stream selects the corresponding
C standard stream. Keep each supplied `FILE *` open through VM destruction.
Closing a borrowed port in Scheme closes its Scheme wrapper. The host still
owns the stream. `pscm_vm_create(output, &error)` remains the output-only
shorthand.

For example, `(display (read-line) (current-error-port))` reads from that
VM's input and writes to its error stream. Ordinary output goes to its
current output port. Unhandled evaluator failures return to C, where the
host decides how to present them. Character input and output on textual ports
decode and encode UTF-8. Import `(scheme read)` to read one datum from
the current or an explicit port. The same port can then supply the next
character to `peek-char` or `read-char`. A single read accepts up to 64 KiB
including leading comments and whitespace. String ports support the same
operations. `write` prints cycles using datum labels, and `write-shared`
also labels repeated pairs and vectors.

An unhandled `raise`, `raise-continuable`, or `error` returns `PSCM_ERROR`
with `error.has_condition` set. `error.condition` holds the original Scheme
object, which can itself be `#f`. For `(error "bad input" x)`, use
`scm_error_objectp`, `scm_error_message`, and `scm_error_irritants` from
`runtime/prims.h` to inspect the message and list of irritants. Parser
diagnostics, execution limits, and native `pscm_fail` calls report a
message with `has_condition` clear. Scheme can handle explicit raises
using `with-exception-handler`. A continuable handler can return values
to the point where the condition was raised.

On success, `pscm_eval` and `pscm_call` deliver a single `scm_val` result.
Use `scm_values_count(result)` and `scm_values_ref(result, i, &item)` to
read its values in order. An ordinary result counts as one, and `(values)`
counts as zero. An out-of-range index returns false. Inside a native
callback, `scm_make_values_array(count, items)` returns up to
`SCM_VALUES_MAX` values (currently 16) to Scheme. A Scheme consumer
receives them as arguments through `call-with-values`. The REPL prints
each printable result on its own line.

Retain a condition or result with `pscm_retain` before collecting its VM
if C will use it afterward. Retaining a multiple-value result keeps its
elements alive. [C host test](../tests/embed/test_boundary.c)

### Host bindings and lifetime

Use `pscm_register` to install a named native procedure with minimum and
maximum arities, function and context pointer. The VM copies the name and
borrows the context. The callback receives borrowed Scheme arguments,
checks their types before changing host state, and returns a Scheme value.
Call `pscm_fail` from C inside the callback to report an error. It unwinds
to the enclosing API boundary. Release temporary native resources before
raising an error and keep C++ destructors outside that unwind path.

Use `pscm_lookup` for named values. Use `pscm_retain` on any value,
including an anonymous closure received by a callback. Check for a null
handle on allocation failure, call the procedure with `pscm_call` and
`pscm_value(handle)`, then release the handle with `pscm_release`.
Use values and handles only with their originating VM. Destroying the VM
invalidates both. Passing a live heap value from another VM to `pscm_call`
returns an error. Attempting to retain it returns a null handle.
Use `pscm_with_vm` when C needs to construct heap
arguments with runtime constructors. Run the VM on one host thread.

### Continuations and tail calls

The evaluator keeps pending Scheme calls in VM memory. Tail calls, including calls through `apply`, reuse the caller's continuation. A continuation captured with `call/cc` can be retained with `pscm_retain` and invoked repeatedly with `pscm_call` on the same VM. Its arguments become the values delivered to the saved computation. Resuming a continuation also runs any remaining forms from the original submission. Use `call-with-values` when the saved computation expects zero or several values.

On a transfer, `dynamic-wind` runs the exit thunks from the inside out and the entry thunks from the outside in. Resumption restores the saved parameter values and exception handlers. Scheme entered through a nested C callback has its own continuation boundary. An attempt to transfer across that boundary returns a diagnostic. Nested library initialization and includes evaluated through a nested C invocation also have their own boundary. Leading includes in a procedure or binding body are spliced into that body. A continuation can resume a body initializer after the host collects the VM. [Host control tests](../tests/embed/test_control.c).

An opt-in bytecode prototype executes small procedure bodies through the same host API. [Build option and benchmark results](BYTECODE-PROTOTYPE.md)

### Execution limits and collection

Set an evaluator step limit with `pscm_vm_set_budget`. The default is
10,000 steps per outermost call, shared with nested Scheme calls from C.
Use `pscm_vm_set_interrupt` to poll a host cancellation flag between
evaluator steps. A nonzero poll result or an exhausted budget returns a
Scheme error. Native procedures run until they return or raise an error.

Call `pscm_vm_collect(vm)` between submissions or event deliveries to reclaim
unreachable objects. Retain each Scheme value that C needs across collection,
including values stored in a native context. A raw `scm_val` in host memory
does not keep the object alive. Collection returns zero if the VM is active,
including during native callbacks.

By default the host chooses when to collect. To reclaim temporary objects during
a single long Scheme evaluation, call `pscm_vm_set_gc_interval(vm, bytes)`
while the VM is idle. A positive interval triggers collection between outer
evaluator steps when the managed heap has grown by that many bytes since the
last collection. Zero restores manual scheduling. Retain borrowed heap values,
including results and raised conditions, before the next evaluation or procedure
call if the host will need them again. The procedure and arguments supplied to
`pscm_call` stay live until it returns.

Automatic collection pauses while native code and its nested Scheme calls run.
A single primitive or nested call can still reach the heap limit before the
next collection. The file runner and REPL use a 1 MiB interval. The REPL also
collects after each completed or failed submission.

The managed heap has a 64 MiB limit per VM.
The evaluator frees parsed forms after evaluation when closures and saved continuations have released
their references. `pscm_vm_memory` reports managed heap bytes
(including allocator headers) and the number of live top-level source forms.
Parser and host allocations are outside the heap byte count.

[Public interface](../src/embed/eval.h) and [C host and callback example](../tests/embed/test_eval.c)

With the CMake build from the [project quick start](../README.md#build-and-run), run a file with
`./build/native/pscm-eval script.scm`. Start an interactive session with
`./build/native/pscm-repl`, or preload definitions with
`./build/native/pscm-eval --repl script.scm`. The REPL prints expression
results and continues after errors. Batch mode prints only explicit output.
Both REPLs reject input containing a NUL byte before evaluating that submission.
The file runner and terminal REPL accept up to 64 KiB per submission. Named in-memory evaluator submissions accept up to 1 MiB. Imported files, included files and individual reads still have a 64 KiB limit.
For a long computation, set the step budget before the filename, for example
`./build/native/pscm-eval --steps 30000000 script.scm`.

### Command line, environment and exit

A fresh VM sees `("plague-scheme")` as its command line and an empty environment.
Use `pscm_vm_set_process_context(vm, argv, envp, &error)` to replace both.
Pass null-terminated arrays with a program name in `argv[0]` and
`NAME=VALUE` strings in `envp`. The VM copies them. A failed configuration
keeps the previous context. Environment names use exact, case-sensitive
matching. The runner supplies its environment, the script path, and any
arguments following the path. Scripts can read them with `command-line`,
`get-environment-variable`, and `get-environment-variables` from
`(scheme process-context)`.

When Scheme calls `exit` or `emergency-exit`, `pscm_eval` returns `PSCM_EXIT`
or `PSCM_EMERGENCY_EXIT`. The boolean APIs `pscm_call` and `pscm_with_vm`
return zero and put the same status in `error.status`. The host receives
the original Scheme argument in `error.exit_value`, or `#t` when omitted.
Retain a heap value before collecting the VM if you need it later. Rebuild
C and C++ hosts against the updated `pscm_error` structure.

Ordinary exit runs active evaluator `dynamic-wind` after procedures from
innermost to outermost. Emergency exit skips them. An exit during native
re-entry returns control to the C callback for cleanup and propagates when
the callback returns. After the outermost call returns, the host may destroy
the VM or start a fresh evaluation in its existing environment. Continuation
capture and re-entry through wind frames remain roadmap work. [Host test](../tests/embed/test_exit.c)

The CLI returns status 0 for an omitted argument or `#t`, passes exact integers
from 0 through 255 through as exit codes, and returns 1 for other arguments.
An exit during script preload ends the CLI before the first REPL prompt.

## Embedding compiled Scheme

For a standalone executable, compile a Scheme file and link the generated C with the runtime archive. The following commands run from the project root after the Linux build in the quick start. They print `3`. [Build the tools](../README.md#build-and-run)

```sh
./build/native/pscm examples/counter.scm -o build/native/counter.c
clang build/native/counter.c build/native/libplague_scheme_embed.a -Isrc -lm -o build/native/counter
./build/native/counter
```

For a native application that owns `main`, compile with `--host`. Its initialization callback can register native procedures before compiled Scheme runs. Add `--repl` to expose the compiled program's top-level bindings at an evaluator prompt. [Native registration](#register-native-procedures-in-a-compiled-application) · [C host fixture](../tests/embed/test_compiled_host.c) · [Scheme fixture](../tests/embed/compiled-host.scm)

## Generated Code Structure

The compiler emits C code for top-level forms, procedures and their captured variables. A compiled tail call returns a pending call to the trampoline. When a computation can resume later, its return continuation keeps the values it will need. Immutable captures store a Scheme value directly. A captured variable that can be assigned shares a location across closures.

For a program using evaluator services, the generated entry point creates a VM, installs the compiled library bindings and runs the top-level code. Use the generated `pscm_compiled_main` entry point to supply host initialization. [Compiled entry point](../src/embed/compiled.h)

## Value Representation

All Scheme values are represented as `scm_val`, a 64-bit tagged value:

```c
typedef uint64_t scm_val;
```

### Immediate Values

```c
SCM_NIL          // Empty list ()
SCM_FALSE        // #f
SCM_TRUE         // #t
SCM_VOID         // Void/undefined
SCM_EOF          // End-of-file object
```

### Fixnums (Small Integers)

Integers within range are stored directly:

```c
scm_val n = scm_from_fixnum(42);
int64_t x = scm_to_fixnum(n);
int is_num = scm_is_fixnum(n);
```

Range: -2^62 to 2^62-1 (approximately +/- 4.6 * 10^18)

### Type Checking

```c
scm_is_nil(v)        // Is empty list?
scm_is_false(v)      // Is #f?
scm_is_true(v)       // Is #t?
scm_is_boolean(v)    // Is #t or #f?
scm_is_truthy(v)     // Is truthy? (anything except #f)
scm_is_fixnum(v)     // Is a small integer?
scm_is_pair(v)       // Is a pair/cons cell?
scm_is_string(v)     // Is a string?
scm_is_symbol(v)     // Is a symbol?
scm_is_vector(v)     // Is a vector?
scm_is_closure(v)    // Is a procedure?
scm_is_port(v)       // Is a port?
scm_is_char(v)       // Is a character?
scm_is_number(v)     // Is any numeric type?
scm_is_flonum(v)     // Is a floating-point number?
scm_is_rational(v)   // Is an exact rational?
scm_is_complex(v)    // Is a complex number?
```

## Runtime Initialization

An embedding host creates and destroys its VM through `pscm_vm_create` and `pscm_vm_destroy`. Generated executables initialize their own runtime. The lower-level `scm_init` and `scm_shutdown` functions serve standalone C code that uses the runtime directly.

## Creating Values

### Pairs and Lists

```c
scm_val pair = scm_cons(car, cdr);
scm_val car_val = scm_car(pair);
scm_val cdr_val = scm_cdr(pair);
scm_set_car(pair, new_car);
scm_set_cdr(pair, new_cdr);

// Create a list from variadic arguments
scm_val lst = scm_list_n(3, val1, val2, val3);
```

### Strings

```c
scm_val s = scm_make_string("hello", 5);

// Access string data
scm_string_t *str = (scm_string_t *)scm_to_ptr(s);
printf("Length: %zu, Data: %s\n", str->length, str->data);
```

### Symbols (Interned Strings)

```c
scm_val sym = scm_intern("my-symbol", 9);
scm_val sym2 = scm_make_symbol("another", 7);
```

### Numbers

```c
// Fixnums
scm_val n = scm_from_fixnum(42);

// Floating-point
scm_val f = scm_make_flonum(3.14159);

// Rationals (exact fractions)
scm_val r = scm_make_rational(1, 3);  // 1/3

// Complex
scm_val c = scm_make_complex(scm_from_fixnum(1), scm_from_fixnum(2));  // 1+2i
```

### Characters

```c
scm_val ch = scm_make_char('A');
scm_val unicode_ch = scm_make_char(0x03B1);  // Greek alpha
```

### Vectors

```c
scm_val vec = scm_make_vector(10, SCM_FALSE);  // 10 elements, filled with #f

// Access elements
scm_val elem = scm_vector_ref(vec, scm_from_fixnum(0));
scm_vector_set(vec, scm_from_fixnum(0), scm_from_fixnum(42));
```

### Bytevectors

```c
scm_val bv = scm_make_bytevector(100, 0);  // 100 bytes, all zeros
```

## Calling Scheme Procedures from C

Use `pscm_lookup` to get a named procedure from the VM. Pass it to `pscm_call` with an argument count, an array of Scheme values, and destinations for the result and diagnostic. A zero return signals failure. Retain the procedure if C will keep it across collection. [Complete example](#complete-embedding-example) · [Handle lifetime](#host-bindings-and-lifetime)

## Arithmetic Operations

```c
scm_val scm_add(scm_val a, scm_val b);
scm_val scm_sub(scm_val a, scm_val b);
scm_val scm_mul(scm_val a, scm_val b);
scm_val scm_div(scm_val a, scm_val b);

// Variadic versions
scm_val scm_add_n(int argc, ...);  // (+ a b c ...)
scm_val scm_mul_n(int argc, ...);  // (* a b c ...)
```

## Comparison Operations

```c
scm_val scm_num_eq(scm_val a, scm_val b);  // =
scm_val scm_num_lt(scm_val a, scm_val b);  // <
scm_val scm_num_gt(scm_val a, scm_val b);  // >
scm_val scm_num_le(scm_val a, scm_val b);  // <=
scm_val scm_num_ge(scm_val a, scm_val b);  // >=

scm_val scm_eq(scm_val a, scm_val b);      // eq?
scm_val scm_eqv(scm_val a, scm_val b);     // eqv?
scm_val scm_equal(scm_val a, scm_val b);   // equal?
```

## I/O Operations

### Standard Ports

```c
extern scm_val scm_stdin_port;
extern scm_val scm_stdout_port;
extern scm_val scm_stderr_port;

scm_val scm_current_input_port(void);
scm_val scm_current_output_port(void);
scm_val scm_current_error_port(void);
```

### File I/O

```c
scm_val port = scm_open_input_file(scm_make_string("input.txt", 9));
scm_val out = scm_open_output_file(scm_make_string("output.txt", 10));

scm_close_port(port);
```

### Character I/O

```c
scm_val ch = scm_read_char(0);           // Read from current input
scm_val ch = scm_read_char(1, port);     // Read from specific port
scm_val ch = scm_peek_char(0);           // Peek at next character
scm_write_char(1, ch);                   // Write to current output
scm_write_char(2, ch, port);             // Write to specific port
```

### Output

```c
scm_display(value);        // Display value (no quotes on strings)
scm_write(value);          // Write value (with quotes on strings)
scm_newline();             // Print newline
scm_print(value);          // Internal: print value for debugging
```

## Error Handling

```c
// Raise an error (does not return)
scm_error("error message", irritant_value);

// Create error object
scm_val err = scm_error_object(2, scm_make_string("error!", 6), val);

// Check error objects
if (scm_error_objectp(v) == SCM_TRUE) {
    scm_val msg = scm_error_message(v);
    scm_val irritants = scm_error_irritants(v);
}
```

## Exception Handling

```c
// Push/pop exception handlers
scm_push_exception_handler(handler_closure);
scm_pop_exception_handler();

// Raise exceptions
scm_raise(exception_value);          // Non-continuable
scm_raise_continuable(exception);    // Continuable

// With exception handler
scm_val result = scm_with_exception_handler(handler, thunk);
```

## Advanced: CPS and Trampolining

The runtime uses Continuation-Passing Style (CPS) with trampolining for proper tail-call optimization. This is mostly transparent when using `scm_call`, but can be used directly:

```c
// Create a thunk (pending call)
scm_val thunk = scm_bounce(closure, arg);
scm_val thunk = scm_bounce2(closure, arg1, arg2);

// Run trampoline
scm_val result = scm_trampoline(thunk);
```

## Complete Embedding Example

Save this as `host.c`. C defines `advance` in the VM, looks it up, and calls it with an immediate integer argument. The host checks both evaluation and invocation before reading the result.

```c
#include "embed/eval.h"
#include <inttypes.h>
#include <stdio.h>

int main(void) {
    pscm_error error;
    pscm_vm *vm = pscm_vm_create(stdout, &error);
    if (!vm) {
        fprintf(stderr, "%s\n", error.message);
        return 1;
    }

    scm_val advance, result;
    scm_val delta = scm_from_fixnum(4);
    int ok = pscm_eval(vm, "counter.scm", "(define (advance n) (+ 3 n))",
                       NULL, &error) == PSCM_OK
          && pscm_lookup(vm, "advance", &advance, &error)
          && pscm_call(vm, advance, 1, &delta, &result, &error);
    if (ok) printf("%" PRId64 "\n", scm_to_fixnum(result));
    else fprintf(stderr, "%s\n", error.message);

    pscm_vm_destroy(vm);
    return ok ? 0 : 1;
}
```

From the project root on Linux, link against the same archive as the Scheme tools. Running the program prints `7`.

```sh
clang host.c build/native/libplague_scheme_embed.a -Isrc -lm -o build/native/host
./build/native/host
```

A CMake host can add the sibling checkout and inherit the include path and link dependencies from the library target.

```cmake
cmake_minimum_required(VERSION 3.20)
project(counter_host LANGUAGES C)
add_subdirectory(../plague-scheme plague-scheme)
add_executable(counter_host host.c)
target_link_libraries(counter_host PRIVATE plague_scheme_embed)
```

## Memory management for compiled programs

Programs using the compiled VM runner have a per-VM tracing collector. Generated code registers its live top-level values as roots. Collection can run between outer machine steps, including during long-running compiled Scheme calls. A host that creates its own evaluator VM starts with manual collection and can opt into an allocation interval. [Execution limits and collection](#execution-limits-and-collection)

The runtime also supports Boehm GC for allocations made outside a VM. To use it, install the Boehm development headers and library, compile the runtime with `PSCM_USE_BOEHM_GC` defined, and link the resulting executable with `libgc`.

## Thread Safety

The current implementation is not thread-safe. Do not call Scheme runtime functions from multiple threads simultaneously.

## Hash tables

Plague Scheme supports a subset of SRFI 125 through `(scheme hash-table)` and two SRFI 128 procedures through `(scheme comparator)`. A string-keyed table can store any Scheme value, including lists and `#f`.

```scheme
(import (scheme base) (scheme comparator) (scheme hash-table))

(define strings
  (make-comparator (lambda (key) (string? key))
                   (lambda (a b) (string=? a b))
                   #f
                   (lambda (key) (string-hash key))))
(define settings (make-hash-table strings))
(hash-table-set! settings "size" (list 640 480) "enabled" #f)
(hash-table-ref/default settings "size" '())  ; => (640 480)
(hash-table-contains? settings "enabled")   ; => #t
(hash-table-delete! settings "enabled")     ; => 1
```

The constructor accepts one hashable comparator. Use `hash-table?` to recognize tables. `hash-table-set!` accepts alternating keys and values, and `hash-table-delete!` accepts multiple keys and returns the number removed. The compiler accepts plain built-in library imports. Comparator callbacks should be pure, and keys must keep the same equality and hash behavior while stored. If a key comparison inserts or removes an entry in the same table, the pending operation raises an error. The callback's changes persist, and the table remains usable.

## Supported R7RS Features

Plague Scheme implements a substantial subset of R7RS-small:

- **Core forms**: lambda, if, define, set!, quote, quasiquote
- **Derived forms**: let, let*, letrec, cond, case, and, or, when, unless, do, begin
- **Macros**: define-syntax, syntax-rules (hygienic)
- **Continuations**: call/cc, call-with-values, values, dynamic-wind
- **Numbers**: Fixnums, flonums, rationals, complex
- **Data types**: Pairs, vectors, strings, symbols, bytevectors, characters
- **I/O**: Ports, file I/O, string ports
- **Exceptions**: raise, guard, with-exception-handler

## Compiler Options

`pscm -h` lists the available switches. Host integrations commonly use `-o` for the C output path, `-L` for additional library directories, `--host` for a native entry point and `--repl` for an interactive prompt after initialization. `--list-imports` prints the imported names after expansion.

## Library System

A host can submit a library declaration in one call to `pscm_eval` and
import its exports in a later call on the same VM.

```scheme
(define-library (example counter)
  (export tick! current)
  (import (scheme base))
  (begin
    (define n 0)
    (define (current) n)
    (define-syntax tick!
      (syntax-rules ()
        ((_ amount) (set! n (+ n amount)))))))

(import (rename (example counter) (tick! advance!)))
(advance! 3)
(current)  ; => 3
```

The evaluator initializes each library on first import. Multiple imports
share its bindings. Import sets support nested `only`, `except`, `prefix`,
and `rename`. A library body sees its own definitions and selected imports.
The interactive global environment starts with the existing built-ins.

Install `pscm_vm_set_library_resolver` to load a missing library from a host
resource. The callback receives the importing filename and the requested
library name as a Scheme list. It returns a filename and the text of one
`define-library` declaration. Its name must match the request. The VM also
uses this callback for library availability checks in `cond-expand`, which
can occur before initialization. Install `pscm_vm_set_include_resolver` for
`include`, `include-ci` and `include-library-declarations`. It receives the
importing filename and requested path. Both callbacks return zero for a
missing resource. Returned strings must remain valid until the next resolver
call. The VM copies the information it retains. [Public API](../src/embed/eval.h) and [in-memory resolver example](../tests/embed/test_library.c).

The file runner resolves `(example counter)` as `example/counter.sld`
relative to the importing file. Nested includes resolve relative to the
file containing the include. A host-created VM accesses library and include
files through its installed resolvers. `include-ci` and `#!fold-case` use Unicode identifier folding.

The Scheme-to-C compiler accepts plain built-in imports. Both engines use
`syntax-rules` for list and vector patterns, nested repetitions and custom
ellipsis identifiers. The roadmap tracks compiler library loading and
remaining binding and reader differences. [Conformance roadmap](R7RS-ROADMAP.md)

## Evaluation environments and host services

Use `pscm_eval` for a script or REPL that shares definitions across submissions. Use `pscm_eval_program` for a program with explicit imports. Its definitions and imported names live in a fresh scope. An import-free script uses the interaction environment. The file runner follows these rules and loads a `--repl` startup script into the interactive session.

The evaluator provides all 16 Appendix A libraries. `environment` constructs an immutable environment from the specified import sets. The interaction environment is mutable and belongs to the VM. For example, the following program imports just one procedure into the environment used by `eval`.

```scheme
(import (scheme base) (scheme eval))
(define arithmetic (environment '(rename (only (scheme base) +) (+ add))))
(eval '(add 19 23) arithmetic) ; => 42
```

Scheme can construct code by sharing list tails. For example, with `args` bound to `(list 2 3)`, evaluating `(list 'list (cons '+ args) (cons '* args))` in a base environment returns `(5 6)`. Shared subexpressions execute at each occurrence. Quoted data can contain shared and cyclic pairs and vectors. A host can retain a procedure returned by `eval` and call it after VM collection.

In a persistent session, `define-values` publishes its bindings together after the producer returns. If the value count is wrong or a destination rejects redefinition, existing bindings keep their values and new names stay unbound. Side effects performed by the producer persist. [Host regression tests](../tests/embed/test_eval_datums.c)

`load` accepts a path and an optional environment. Its default is the VM's interaction environment. An installed include resolver supplies source and a diagnostic filename relative to the calling file. Without one, the VM opens the path through its configured file service. A continuation captured by loaded Scheme code can resume that file and the calling Scheme computation after control has returned to the host.

Install a copied `scm_host_services_t` with `pscm_vm_set_host_services` between evaluations. The host retains its context pointer for the lifetime of those callbacks. Supply `open`, `exists`, and `remove` together for a custom filesystem. A successful open transfers ownership of the stream to the VM. Explicit close, idle collection and VM teardown release owned streams. The three streams passed to the VM constructor remain borrowed. Scheme can dynamically bind its current ports with `parameterize`, including across continuation exits and re-entry.

A host may supply TAI seconds and a jiffy clock independently. A custom jiffy clock needs a positive exact frequency. By default the evaluator reports monotonic milliseconds and approximates TAI as the system's Unix time plus 37 seconds. A null services pointer restores the platform defaults. Scheme handlers and the C error boundary can distinguish file and read conditions via `file-error?` and `read-error?`. [Public API](../src/embed/eval.h) and [host service fixture](../tests/embed/test_services.c).

## Register native procedures in a compiled application

Compile the Scheme entry file with `pscm --host -o program.c program.scm`. Link
the generated C and the host's own `main` against `plague_scheme_embed`. A
CMake consumer can set `PSCM_BUILD_COMPILER` to `ON` before adding the Plague
Scheme source directory to build the matching `pscm` executable.

Include `embed/compiled.h` and call `pscm_compiled_main(argv, init, context)`.
The runner creates a VM and calls `init(vm, context, error)` before running
compiled library initializers and top-level expressions. Register procedures
with `pscm_register` and return its failure status and diagnostic if an install
fails. The runner destroys the VM on return. The host owns the context and
releases any native resources after the call. Adding `--repl` opens the
interactive loop after the compiled program finishes initialization.

A Scheme library can look up each installed procedure once and export it for
compiled callers. For example, with `(scheme eval)` and `(scheme repl)`
imported, `(define tick! (eval 'tick! (interaction-environment)))` binds the
host's procedure. Subsequent `(tick! 2)` calls invoke that procedure directly.

## Editor protocol

Run `pscm-eval --steps 5000000 --editor` as a child process with binary pipes. It sends `PSCM1` followed by LF when ready. Each request is an ASCII header `E pathBytes sourceBytes` followed by LF, then the UTF-8 filename and UTF-8 source with no delimiters. Use decimal byte counts, a nonempty filename up to 32 KiB and source up to 1 MiB. Embedded NUL bytes and malformed frames end the session. Filenames determine how imports and includes resolve.

Use `E` for interactive evaluation, or `P` to evaluate a program with file-runner import semantics. Each reply is `status outputBytes diagnosticBytes` followed by LF, the captured program output and the diagnostic. Output includes printed values for interactive evaluations. The program reads EOF from its standard input. Requests run one at a time. Wait for the complete reply before writing the next request.

Statuses are `ok`, `incomplete`, `error` and `exit`. A nonempty diagnostic on exit indicates failure. Resubmit the accumulated input after an incomplete form. Errors preserve the VM. Close the pipe or end the child to reset the environment. The editor mode limits returned output to 1 MiB. Scheme code has the filesystem privileges of the launching user. Run only trusted programs.
