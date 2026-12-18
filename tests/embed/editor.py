"""Verify framing, source positions and persistent evaluation over real pipes."""
from pathlib import Path
import subprocess
import sys
import tempfile


def send(child, text, filename="interactive.scm", kind="E"):
    name = filename.encode()
    code = text.encode()
    child.stdin.write(f"{kind} {len(name)} {len(code)}\n".encode() + name + code)
    child.stdin.flush()
    status, length, error = child.stdout.readline().decode().split()
    return status, child.stdout.read(int(length)), child.stdout.read(int(error))


def main(driver):
    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        library = root / "lib dir" / "test.sld"
        library.parent.mkdir()
        library.write_text("(define-library (test) (export magic) (import (scheme base)) "
                           "(begin (define (magic n) (+ 1 n))))")
        file = str(library.parent / "test program.scm")
        with subprocess.Popen([driver, "--steps", "100000", "--editor"], cwd=root,
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE) as child:
            assert child.stdout.readline() == b"PSCM1\n"
            assert send(child, "(define (double x)\n (* x 2))") == ("ok", b"", b"")
            assert send(child, "(values (double 4) 7)") == ("ok", b"8\n7\n", b"")
            assert send(child, '(display "ok 1 3\\nλ")') == ("ok", "ok 1 3\nλ".encode(), b"")
            assert send(child, "(begin")[0] == "incomplete"
            status, out, error = send(child, '\n(display "test")\n(unknown 42)', file)
            assert status == "error" and out == b"test" and (file + ":3:").encode() in error
            assert send(child, "(let loop () (loop))")[0] == "error"
            assert send(child, " " * 80000 + "(double 21)") == ("ok", b"42\n", b"")
            assert send(child, "(import (scheme base) (scheme write) (test)) (display (magic 7))",
                        file, "P") == ("ok", b"8", b"")
            assert send(child, "(double 1)") == ("ok", b"2\n", b"")
            assert send(child, "(exit 0)") == ("exit", b"", b"")
            assert child.wait(timeout=5) == 0
        for bad in [b"E 429496729600 1\n", b"E 3 2\nx", b"E 1 3\nx1\x002", b"P 2 1048577\n"]:
            p = subprocess.run([driver, "--editor"], input=bad, capture_output=True, timeout=5)
            assert p.returncode == 1 and p.stdout == b"PSCM1\n"


if __name__ == "__main__":
    main(str(Path(sys.argv[1]).resolve()))
