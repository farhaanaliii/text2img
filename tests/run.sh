#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
BIN=build/text2img
rm -rf out
mkdir -p out
python3 -c "import os,random; random.seed(42); open('tests/inputs/random.bin','wb').write(bytes(random.randrange(256) for _ in range(4096)))"
"$BIN" --input tests/inputs/paragraph.txt --compare --output-dir out/paragraph
"$BIN" --input tests/inputs/short.txt --method noise --output out/short-noise.png
"$BIN" --input tests/inputs/unicode.txt --method noise --output out/unicode-noise.png
"$BIN" --input tests/inputs/random.bin --compare --output-dir out/random
"$BIN" --text "hello world" --method hilbert --width 256 --height 256 --color gray --output out/hello-hilbert.png
"$BIN" --text "hello world" --method noise --width 256 --height 256 --color mono --output out/hello-mono.png
python3 tests/check_png.py out/paragraph/noise.png out/random/noise.png out/hello-hilbert.png out/hello-mono.png
echo "tests ok"
