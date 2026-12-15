<div align="center">

# text2img

![C17](https://img.shields.io/badge/C-C17-blue.svg)
![Dependencies](https://img.shields.io/badge/dependencies-none-green.svg)
![Output](https://img.shields.io/badge/output-PNG-lightgrey.svg)
![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue.svg)

A stupid little test: can plain algorithms turn text into a picture with no AI model at all?

</div>

## Honest answer first

This is not AI text-to-image. There is no learned model, no diffusion, no understanding of what the words mean. Type "a quiet mountain lake at dawn" and you do not get a mountain or a lake, you get a deterministic pattern seeded by those bytes. Same text always gives the same image, similar text gives a similar pattern, and random bytes give the same kind of pattern in a different palette. That is the whole point of the experiment, and also its limit.

What it actually is: four deterministic text-to-pattern methods in dependency-free C17, plus metrics to compare them honestly. Raw bytes as pixels, bytes along a Hilbert curve, domain-warped fractal noise, and a signal profile of the byte sequence. It was a test of how far byte statistics and noise algorithms get you without a model. Answer: textures, not scenes.

## Build

```
make
```

The build has no external dependencies: one C compiler and the standard library, plus libm. The binary is placed in `build/`.

For a portable build on Linux, macOS, or Windows, use CMake instead:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --config Release --output-on-failure
```

## Platform support

Linux, macOS, and Windows are supported. The code uses only standard C17 plus libm, with one platform branch: directory creation uses `_mkdir` on Windows and `mkdir` on POSIX systems. Output paths use forward slashes, which Windows file APIs accept. No other POSIX-only APIs are used, and all multi-byte values are written with explicit shifts, so the output does not depend on host endianness.

Linux builds are verified with GCC and with CMake. Windows and macOS builds are provided through CMake and the CI matrix in `.github/workflows/ci.yml`; they are not verified in a local Windows or macOS environment.

## Usage

```
./build/text2img --text "a quiet mountain lake at dawn" --method noise --output out.png
./build/text2img --input essay.txt --method signal --color gray --output signal.png
./build/text2img --input essay.txt --compare --output-dir out/essay
```

Options: `--method raw|hilbert|noise|signal|all` (default `noise`), `--width` and `--height` (default 512x512), `--color rgb|gray|mono` (default `rgb`), `--output` for a single method, `--output-dir` for `all` or `--compare`, `--seed` to override the text-derived seed for controlled experiments, `--stats` to print the input statistics, and `--input -` to read from stdin.

The compare form writes one PNG per method plus `metrics.csv` into the output directory and prints the same metrics table. The hilbert method requires a square power-of-two size, such as 256x256 or 512x512. Inputs are capped at 64 MiB and images at 4096x4096 and about 16.8 million pixels, with explicit errors instead of silent truncation.

## Methods

All methods read the whole input as bytes. Unicode is handled as UTF-8 bytes, so no decoding step can fail on multi-byte characters. Every parameter is derived from a SHA-256 digest of the full input plus whole-text statistics (mean byte, entropy, vowel ratio, word length). Short inputs are not a special case for the noise and signal methods, which are driven by that digest and those statistics; the byte methods simply tile the input when it is shorter than the image.

- raw. Three consecutive bytes become one RGB pixel, row by row, tiling if the input is short. This is the direct byte-to-pixel baseline.
- hilbert. The same byte triples as raw, placed along a Hilbert space-filling curve instead of row by row. Bytes that are close in the text stay close in the image.
- noise. Domain-warped fractal Brownian motion over value noise: a first fractal field displaces the sampling point, a second field displaces it again, and the result is coloured through a three-stop gradient whose hue comes from the text's mean byte and entropy.
- signal. The byte sequence is resampled to 1024 samples, smoothed over a 65-sample window, and normalized to its own range, giving one profile of the text's ups and downs. The image height at a point is the average of that profile read along x and along y, hill-shaded and coloured with the same text palette.

Colour modes are rgb, gray (luminance), and mono (luminance thresholded at 128). PNG files are written in the matching colour type: RGB for rgb, grayscale for gray and mono. The PNG writer is implemented in the project with stored DEFLATE blocks.

## Demo

```
./build/text2img --text "a quiet mountain lake at dawn" --method noise --output out.png
./build/text2img --input tests/inputs/paragraph.txt --compare --output-dir out/paragraph
```

The compare run writes raw, hilbert, noise, and signal PNGs plus `metrics.csv`. The four images below are that demo output, generated from the same input, the paragraph in `tests/inputs/paragraph.txt`, at 256x256:

### raw

![raw example](examples/raw.png)

### hilbert

![hilbert example](examples/hilbert.png)

### noise

![noise example](examples/noise.png)

### signal

![signal example](examples/signal.png)

## Famous texts

The images in this section use the noise method at 256x256, generated from public-domain texts in `tests/inputs/`. Each image's palette and field are derived from that text's byte statistics and SHA-256 seed, not from its subject matter.

### Gettysburg Address, Abraham Lincoln, 1863

![Gettysburg Address, noise example](examples/famous_gettysburg.png)

### Hamlet, "To be, or not to be", William Shakespeare

![Hamlet, noise example](examples/famous_hamlet.png)

### Pride and Prejudice, opening, Jane Austen, 1813

![Pride and Prejudice, noise example](examples/famous_pride.png)

### Declaration of Independence, preamble, 1776

![Declaration of Independence, noise example](examples/famous_declaration.png)

## Evaluation

Metrics are computed from the finished image: luminance histogram entropy in bits, lag-1 horizontal neighbour correlation, edge density (fraction of pixels whose horizontal or vertical luminance step exceeds 24), luminance standard deviation, and a reproducibility check that regenerates the image and compares every byte. High neighbour correlation means smooth, coherent structure; high entropy and edge density mean noise-like detail.

Results at 512x512, from the test suite (`tests/run.sh`), for the paragraph in `tests/inputs/paragraph.txt` and for 4096 random bytes as a control:

| input | method | entropy | lag-1 | edge density | stddev | reproducible |
| --- | --- | --- | --- | --- | --- | --- |
| paragraph | raw | 4.99 | -0.39 | 0.73 | 18.8 | yes |
| paragraph | hilbert | 4.99 | -0.21 | 0.66 | 18.8 | yes |
| paragraph | noise | 5.86 | 0.99 | 0.00 | 14.9 | yes |
| paragraph | signal | 6.70 | 0.74 | 0.38 | 33.0 | yes |
| random | raw | 7.58 | 0.01 | 0.92 | 49.5 | yes |
| random | hilbert | 7.58 | -0.00 | 0.93 | 49.5 | yes |
| random | noise | 5.86 | 1.00 | 0.00 | 18.2 | yes |
| random | signal | 6.73 | 0.46 | 0.67 | 40.0 | yes |

## Limitations

No method produces a recognizable scene or object from text. The noise method is the most coherent (lag-1 about 0.99), but the random control produces the same kind of field in a different palette, so that coherence comes from the fractal noise algorithm, while the text controls the seed, palette, base frequency, and warp strength. The signal method is the only one where the paragraph and the random control differ substantially in structure (lag-1 0.74 versus 0.46), because its band pattern is derived from the byte sequence itself, but its output is a woven crosshatch texture, not a scene. Text meaning is not contained in byte statistics: two paragraphs about different subjects with similar letter frequencies get similar palettes, and scene-like output would require a learned prior or a hand-built scene grammar, both outside this project's scope. The noise edge density of 0.00 is a property of the threshold: the fractal field changes by less than 24 luminance levels between neighbouring pixels almost everywhere.

## Development

```
make test
```

The test script builds the binary, runs the paragraph and random controls through compare, checks short, Unicode, and empty inputs, exercises gray and mono output, and validates every PNG by decoding its stored DEFLATE stream and checking dimensions and scanline length. Source files are `src/main.c` (command line), `src/core.c` (statistics, palette, methods, evaluation), `src/hash.c` (SHA-256 and lattice hashing), `src/noise.c` (value noise, fractal Brownian motion, domain warping), and `src/png.c` (dependency-free PNG writer).

## License

GPL-3.0. See [LICENSE](LICENSE).
