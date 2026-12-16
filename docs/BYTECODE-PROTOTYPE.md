# Experimental evaluator bytecode

Build with `-DPSCM_EXPERIMENTAL_BYTECODE=ON` to try the prototype. The default is off. Hosts use the same persistent VM, retained procedures, and public C API in both builds.

On the first invocation of an interpreted closure, the prototype tries to translate a single body expression into a private, in-memory instruction array. It handles scalar literals, quoted symbols, lexical and global reads, three-operand `if`, a subset of `cond`, and calls with named operators, including tail calls. Unsupported closures run through the tree evaluator. The prototype bounds code size at 128 instructions and limits the operand stack to the capacity of an existing machine frame.

Calls and returns use the existing evaluator machine. A suspended bytecode frame holds the next instruction, pending operands, lexical environment and source form. The collector traces the operands and code, and continuation capture copies the frame. Loads read current binding locations. Each operator checks its current binding so an intervening definition can change an ordinary call into syntax. Execution can resume tree evaluation at that expression without repeating earlier operands. Larger code objects and the additional fields in prototype frames and closures have a memory cost.

Literals are read when their instructions execute. In particular, a quoted symbol in a skipped branch consumes no slot in the intern table.

## Initial Linux measurements

These measurements predate the code review changes to literal allocation and VM ownership checks. They used Clang 21.1.8 Release builds on an Intel Core i5-6500T. Each column gives the median of three process runs per engine, in the order tree, bytecode, bytecode, tree, tree, bytecode. Each p99 is computed within a run before taking the median across runs. Timings are local measurements and include allocator instrumentation.

| Workload | Tree median / p99 | Bytecode median / p99 |
| --- | ---: | ---: |
| Public C API, empty retained callback | 0.91 / 1.48 µs | 0.52 / 0.56 µs |
| Public C API, three-argument decision | 1.52 / 2.65 µs | 0.92 / 1.43 µs |
| Arthur, single decision with host argument preparation | 1.73 / 3.49 µs | 1.09 / 1.98 µs |
| Arthur, 40-enemy update | 92.00 / 279.29 µs | 54.53 / 212.54 µs |
| Arthur, rendered offscreen frame | 6.50 / 8.36 ms | 6.26 / 8.35 ms |
| Cavern, retained tick callback | 0.617 / 1.654 ms | 0.588 / 1.714 ms |
| Cavern, retained draw callback | 0.717 / 1.733 ms | 0.618 / 1.580 ms |

The microbenchmark warms the retained procedure with 1,000 calls, then checks the result on each of 20,000 calls. The empty callback was especially noisy (run medians of 0.47–1.34 µs for tree and 0.41–0.83 µs for bytecode). The decision uses integer distances and the same branching rules as Arthur. The game itself passes a flonum created through the public host boundary.

Arthur ran the same seeded 480-frame arena route on both libraries. The traces of all enemy fields and player health matched byte for byte every frame. The first 60 frames were excluded from the timing distribution. The full harness process, including its separate decision loop, recorded 28 collections with tree evaluation and 14 with bytecode. The median run's p99 collection pause was 0.44 ms with tree evaluation and 0.17 ms with bytecode.

Cavern's unmodified web replay passed its movement, damage, and boss assertions with both libraries. Median process time was 2.29 s for tree evaluation and 2.25 s for bytecode. Total linked calloc requests grew from 802 MB to 835 MB, and collections increased from 136 to 168. The p99 collector pause was 1.28 ms with tree evaluation and 1.24 ms with bytecode. These totals include startup. The replay itself drives ticks from Scheme.

A separate headless Cavern harness exercised the actual retained tick and draw callbacks from C for the first 1,910 movement steps of the browser route. It checked the original room, position and health assertions at recorded checkpoints. Each call was timed separately, excluding presentation. The harness recorded 166 collections with tree evaluation and 181 with bytecode. The median run’s p99 pause was 1.707 ms and 1.126 ms respectively.

For the decision microbenchmark, linked calloc requests averaged 5,958 bytes per call with tree evaluation and 5,926 with bytecode. Sampled managed heap peaked at 373,088 and 112,504 bytes respectively. Tree evaluation collected seven times and bytecode zero times during the timed window with a 256 KiB growth threshold. Both VMs returned to their own post-initialization heap size with zero live user source forms after releasing handles and collecting. Cumulative requested bytes measure allocation traffic, while the peak samples measure memory still held at callback boundaries.

## Initial verification

The Linux Release test suite passed all 32 gates in each configuration, including both compiler regression gates. The bytecode build also passed all 21 evaluator gates under AddressSanitizer and UndefinedBehaviorSanitizer. These are Linux results. The prototype has yet to be qualified on Windows.

The embedding fixtures retain a procedure across a failing call, redefine its callee, discard the procedure, collect the VM, and resume the captured continuation twice. A second fixture keeps a newly allocated string live as a pending bytecode operand while another operand invokes C. It samples heap use during the loop and checks both live source forms and managed heap bytes after collection.

## Reproducing the public API measurement

From the repository root on Linux with Clang, CMake, Ninja, and a linker supporting GNU `--wrap`:

```sh
for mode in OFF ON; do
    dir="build/bench-bytecode-$mode"
    CC=clang CXX=clang++ cmake -S . -B "$dir" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DPSCM_EXPERIMENTAL_BYTECODE="$mode"
    cmake --build "$dir" --target plague_scheme_embed
    clang -O3 -Isrc tools/bench-bytecode.c "$dir/libplague_scheme_embed.a" \
        -Wl,--wrap=calloc,--wrap=scm_runtime_collect -lm -o "$dir/bench-bytecode"
    "$dir/bench-bytecode"
done
```

The benchmark profiles collection via a link-time wrapper. Neither clocks nor profiling counters are added to the evaluator library. The regression fixture exercises live binding replacement, collection, repeated continuation resumption, and recovery through the public API. [Control tests](../tests/embed/test_control.c)
