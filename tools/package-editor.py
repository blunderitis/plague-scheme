"""Package just the executable tools and their notices for editor downloads."""
from pathlib import Path
import hashlib
import platform
import struct
import subprocess
import sys
import tarfile
import tempfile


def package(directory, target):
    root = Path(__file__).resolve().parents[1]
    suffix = ".exe" if sys.platform == "win32" else ""
    tools = [directory / (name + suffix) for name in ("pscm", "pscm-eval")]
    system, arch = target.split("-")
    if system != {"Darwin": "macos", "Windows": "windows", "Linux": "linux"}[platform.system()]:
        raise RuntimeError("Incorrect platform")
    for tool in tools:
        if system == "windows":
            binary = tool.read_bytes()
            offset = struct.unpack_from("<I", binary, 60)[0]
            machine = struct.unpack_from("<H", binary, offset + 4)[0]
            if machine != {"arm64": 0xaa64, "x86": 0x14c, "x64": 0x8664}[arch]:
                raise RuntimeError(f"Unexpected architecture of {tool}")
        elif arch != {"x86_64": "x64", "arm64": "arm64"}[platform.machine()]:
            raise RuntimeError("Incorrect architecture")
        if system == "macos":
            subprocess.run(["codesign", "--force", "--sign", "-", tool], check=True)
            subprocess.run(["codesign", "--verify", "--strict", tool], check=True)
    asset = directory / f"pscm-{target}.tar.gz"
    with tarfile.open(asset, "w:gz") as archive:
        for path in [*tools, root / "LICENSE", root / "src/runtime/UNICODE-LICENSE.txt"]:
            archive.add(path, arcname=path.name)
    with tempfile.TemporaryDirectory() as work:
        with tarfile.open(asset, "r:gz") as archive:
            archive.extractall(work, filter="data")
        evaluator = Path(work) / tools[1].name
        subprocess.run([sys.executable, root / "tests/embed/editor.py", evaluator], check=True)
        example = root / "examples/counter.scm"
        out = subprocess.check_output([evaluator, example], text=True)
        if out.strip() != "3":
            raise RuntimeError(out)
        subprocess.run([Path(work) / tools[0].name, example, "-o", Path(work) / "counter.c"], check=True)
    print(hashlib.sha256(asset.read_bytes()).hexdigest(), asset.name, asset.stat().st_size)


if __name__ == "__main__":
    package(Path(sys.argv[1]).resolve(), sys.argv[2])
