import random
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CANDIDATES = [ROOT / "build" / "text2img", ROOT / "build" / "text2img.exe", ROOT / "build" / "Release" / "text2img.exe", ROOT / "build" / "Debug" / "text2img.exe"]


def find_binary():
    for candidate in CANDIDATES:
        if candidate.exists():
            return candidate
    raise SystemExit("binary not found: build it first with make or cmake")


def run(binary, *args):
    subprocess.run([str(binary), *[str(arg) for arg in args]], check=True)


def main():
    binary = find_binary()
    out = ROOT / "out"
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)

    random.seed(42)
    (ROOT / "tests" / "inputs" / "random.bin").write_bytes(bytes(random.randrange(256) for _ in range(4096)))

    run(binary, "--input", ROOT / "tests" / "inputs" / "paragraph.txt", "--compare", "--output-dir", out / "paragraph")
    run(binary, "--input", ROOT / "tests" / "inputs" / "short.txt", "--method", "noise", "--output", out / "short-noise.png")
    run(binary, "--input", ROOT / "tests" / "inputs" / "unicode.txt", "--method", "noise", "--output", out / "unicode-noise.png")
    run(binary, "--input", ROOT / "tests" / "inputs" / "random.bin", "--compare", "--output-dir", out / "random")
    run(binary, "--text", "hello world", "--method", "hilbert", "--width", "256", "--height", "256", "--color", "gray", "--output", out / "hello-hilbert.png")
    run(binary, "--text", "hello world", "--method", "noise", "--width", "256", "--height", "256", "--color", "mono", "--output", out / "hello-mono.png")
    subprocess.run([sys.executable, str(ROOT / "tests" / "check_png.py"), str(out / "paragraph" / "noise.png"), str(out / "random" / "noise.png"), str(out / "hello-hilbert.png"), str(out / "hello-mono.png")], check=True)
    print("tests ok")


if __name__ == "__main__":
    main()
