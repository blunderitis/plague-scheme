"""Check byte limits, binary input and file errors before any Scheme prefix runs."""
from pathlib import Path
import subprocess
import sys
import tempfile


def check(*command, data=b"", status=0, output=b"", diagnostic=b""):
    result = subprocess.run(command, input=data, capture_output=True, timeout=15)
    if (result.returncode != status or result.stdout.replace(b"\r\n", b"\n") != output
            or (diagnostic not in result.stderr if diagnostic else result.stderr)):
        raise RuntimeError(f"{command}: exit {result.returncode}, stdout {result.stdout[:200]!r}, "
                           f"stderr {result.stderr[:500]!r}")


def main(evaluator, compiler):
    with tempfile.TemporaryDirectory(prefix="plague-source-") as work:
        source = Path(work) / "input.scm"
        binary = b'(display "prefix")\x00(display "suffix")\n'
        source.write_bytes(binary)
        check(evaluator, "--repl", data=b"(begin\n" + binary + b")\n", status=1, diagnostic=b"NUL")
        check(evaluator, "--repl", data=b'(display "prefix")\x00\n', status=1, diagnostic=b"NUL")
        for driver in (evaluator, compiler):
            check(driver, source, status=1, diagnostic=b"non-text")
            check(driver, work, status=1, diagnostic=str(work).encode())

        limit = 64 * 1024
        exact = b"42".ljust(limit)
        check(evaluator, "--repl", data=exact, output=b"42\n")
        check(evaluator, "--repl", data=exact + b" ", status=1, diagnostic=b"64 KiB")
        check(evaluator, "--repl", data=b"(define x\n", status=1, diagnostic=b"<stdin>")
        source.write_bytes(exact)
        check(evaluator, source)
        source.write_bytes(b" " + exact)
        check(evaluator, source, status=1, diagnostic=b"oversized")
        check(compiler, "-p", source, output=b"42\n")

        source.write_text("(let* ((a 42) (b a)) b)\n" * 40, encoding="utf-8")
        check(compiler, source, "-o", source.with_suffix(".c"))
        check(compiler, "-L", work, "-o", status=1, diagnostic=b"Missing argument")
        if sys.platform.startswith("linux") and Path("/dev/full").exists():
            check(compiler, source, "-o", "/dev/full", status=1, diagnostic=b"write failed")


if __name__ == "__main__":
    main(*sys.argv[1:])
