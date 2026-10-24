#include "noise.h"

#include "hash.h"

static double smoothstep(double t) {
    return t * t * (3.0 - 2.0 * t);
}

double noise_value(uint64_t seed, double x, double y) {
    int32_t x0 = (int32_t)x;
    int32_t y0 = (int32_t)y;
    if (x < (double)x0) {
        x0 -= 1;
    }

    if (y < (double)y0) {
        y0 -= 1;
    }

    double fx = smoothstep(x - (double)x0);
    double fy = smoothstep(y - (double)y0);
    double v00 = lattice_value(seed, x0, y0);
    double v10 = lattice_value(seed, x0 + 1, y0);
    double v01 = lattice_value(seed, x0, y0 + 1);
    double v11 = lattice_value(seed, x0 + 1, y0 + 1);
    double lower = v00 + (v10 - v00) * fx;
    double upper = v01 + (v11 - v01) * fx;

    return lower + (upper - lower) * fy;
}

double noise_fbm(uint64_t seed, double x, double y, int octaves) {
    double total = 0.0;
    double amplitude = 0.5;
    double frequency = 1.0;
    double normalizer = 0.0;

    for (int i = 0; i < octaves; i++) {
        total += amplitude * noise_value(seed + (uint64_t)i * 0x9e3779b97f4a7c15ull,
                                         x * frequency, y * frequency);
        normalizer += amplitude;
        amplitude *= 0.5;
        frequency *= 2.0;
    }

    return normalizer > 0.0 ? total / normalizer : 0.0;
}

double noise_warped(uint64_t seed, double x, double y, double strength) {
    double qx = noise_fbm(seed, x, y, 4);
    double qy = noise_fbm(seed ^ 0x5deece66dull, x + 5.2, y + 1.3, 4);
    double rx = noise_fbm(seed ^ 0x1234567ull, x + strength * qx + 1.7, y + strength * qy + 9.2, 4);
    double ry = noise_fbm(seed ^ 0x89abcdefull, x + strength * qx + 8.3, y + strength * qy + 2.8, 4);

    return noise_fbm(seed, x + strength * rx, y + strength * ry, 5);
}
