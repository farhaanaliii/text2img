<div align="center">

# text2img

![C17](https://img.shields.io/badge/C-C17-blue.svg)
![Dependencies](https://img.shields.io/badge/dependencies-none-green.svg)
![Output](https://img.shields.io/badge/output-PNG-lightgrey.svg)

An experiment in turning arbitrary text into images without a learned image model, fonts, stock pictures, or rendered characters.

</div>

## The honest verdict first

No method here produces a recognizable scene or object from text. That is the finding, not a failure of the build: without a model that knows what a lake, a tree, or a face looks like, byte statistics and deterministic noise cannot invent that knowledge. What the methods do produce, reproducibly, is texture whose structure, palette, and pattern class are traceable to either the text or the algorithm, and the comparison below keeps those two sources separate.

The most coherent output is the noise method: smooth, marble-like fields with a horizontal neighbour correlation of about 0.99. But the random-byte control produces the same kind of field, in a different palette, so that coherence belongs to the fractal noise algorithm, not to the meaning of the text. The text controls the seed, the palette, the base frequency, and the warp strength; the algorithm supplies all of the spatial structure. Calling that a picture of the text's subject would be pattern-matching, not evidence.

## Methods

All methods read the whole input as bytes. Unicode is handled as UTF-8 bytes, so no decoding step can fail on multi-byte characters, and the same input always gives the same output because every parameter is derived from a SHA-256 digest of the full input plus simple whole-text statistics (mean byte, entropy, vowel ratio, word length). Short inputs are not a special case for the noise and signal methods, which are driven by that digest and those statistics; the byte methods simply tile the input when it is shorter than the image.

- raw (control). Three consecutive bytes become one RGB pixel, row by row, tiling if the input is short. This is the naive byte-to-pixel converter the brief warns against, kept deliberately as a baseline. It shows what direct mapping actually looks like: static, with visible repetition for short inputs.
- hilbert (spatial arrangement). The same byte triples as raw, but placed along a Hilbert space-filling curve instead of row by row. The curve preserves locality: bytes that are close in the text stay close in the image. In practice this changes the texture of the static slightly (neighbour correlation moves from -0.39 to -0.21 for the test paragraph) without making it coherent, which is itself informative: locality alone does not create structure where the byte sequence has none.
- noise (seeded procedural). Domain-warped fractal Brownian motion over value noise, in the style of Inigo Quilez's warping construction: a first fractal field displaces the sampling point, a second field displaces it again, and the result is coloured through a three-stop gradient whose hue comes from the text's mean byte and entropy. This is the only method that looks like a natural texture (cloud, marble, smoke), and the only one whose coherence survives the random control, which proves the coherence is algorithmic.
- signal (sequence-driven). The byte sequence is resampled to 1024 samples, smoothed over a 65-sample window, and normalized to its own range, giving one profile of the text's ups and downs. The image height at a point is the average of that profile read along x and along y, hill-shaded and coloured with the same text palette. Because the field is separable in x and y, the honest visual result is a woven crosshatch, not terrain. Its band pattern does change genuinely with the input (compare the fine bands of the paragraph with the coarse bands of the random control), so unlike noise, its large-scale pattern is sequence-derived rather than seed-derived.

Colour modes are rgb, gray (luminance), and mono (luminance thresholded at 128). PNG files are always written in the matching colour type: RGB for rgb, grayscale for gray and mono. The PNG writer is implemented in the project with stored DEFLATE blocks, so the build has no external dependencies at all: one C compiler and the standard library, plus libm.

## Usage

Build with make, which puts the single binary in build/:

```
make
./build/text2img --text "a quiet mountain lake at dawn" --method noise --output out.png
./build/text2img --input essay.txt --method signal --color gray --output signal.png
./build/text2img --input essay.txt --compare --output-dir out/essay
```

The compare form writes one PNG per method plus metrics.csv into the output directory, and prints the same metrics table. Useful options: --width and --height (default 512x512, hilbert requires a square power of two such as 256x256), --seed to override the text-derived seed for controlled experiments, --stats to print the text statistics, and --input - to read from stdin. Inputs are capped at 64 MiB and images at 4096x4096 and about 16.8 million pixels, with explicit errors instead of silent truncation.

## Evaluation

Metrics are computed from the finished image, not claimed from the algorithm: luminance histogram entropy in bits, lag-1 horizontal neighbour correlation, edge density (fraction of pixels whose horizontal or vertical luminance step exceeds 24), luminance standard deviation, and a reproducibility check that regenerates the image and compares every byte. High neighbour correlation means smooth, coherent structure; high entropy and edge density mean noise-like detail. Neither, on its own, means realism.

Results at 512x512, from the test suite (tests/run.sh), for the paragraph in tests/inputs/paragraph.txt and for 4096 random bytes as a control:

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

Reading this table honestly: raw and hilbert are noise by every metric, for both inputs. Noise is smooth for both inputs, so its smoothness cannot be used as evidence that it understood the text. Signal is the only method where the paragraph and the random control differ substantially in structure (lag-1 0.74 versus 0.46, edge density 0.38 versus 0.67), which is what a genuinely text-derived method should show, even though its output is a texture, not a scene. The noise edge density of 0.00 is a property of the threshold, not a claim of perfection: the fractal field changes by less than 24 luminance levels between neighbouring pixels almost everywhere.

## Limitations and what would actually change the answer

Text meaning is not in byte statistics. Two paragraphs about completely different subjects with similar letter frequencies get similar palettes, and two texts with identical bytes get identical images regardless of language or intent. A different arrangement or scale of the same input changes the noise seed and palette slightly, and changes the signal bands substantially, but neither reveals a hidden picture in the text, because there is none encoded there. Genuinely scene-like output would need either a learned prior (an image model, which this project excludes) or a hand-built scene grammar driven by parsed words (for example, mapping nouns to drawn shapes), which would be illustration by the algorithm's author, not an image emerging from the text's bytes. That distinction is the point of the experiment, and the code is structured so each method's text-derived inputs are visible in one place rather than hidden inside the generator.

## Development

```
make test
```

The test script builds the binary, runs the paragraph and random controls through compare, checks short, Unicode, and empty inputs, exercises gray and mono output, and validates every PNG by decoding its stored DEFLATE stream and checking dimensions and scanline length. Source files are src/main.c (command line), src/core.c (statistics, palette, methods, evaluation), src/hash.c (SHA-256 and lattice hashing), src/noise.c (value noise, fractal Brownian motion, domain warping), and src/png.c (dependency-free PNG writer).
