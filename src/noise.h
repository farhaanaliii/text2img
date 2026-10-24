#ifndef TEXT2IMG_NOISE_H
#define TEXT2IMG_NOISE_H

#include <stdint.h>

double noise_value(uint64_t seed, double x, double y);
double noise_fbm(uint64_t seed, double x, double y, int octaves);
double noise_warped(uint64_t seed, double x, double y, double strength);

#endif
