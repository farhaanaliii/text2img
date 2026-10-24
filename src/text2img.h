#ifndef TEXT2IMG_H
#define TEXT2IMG_H

#include <stddef.h>
#include <stdint.h>

#define TEXT2IMG_MAX_DIMENSION 4096
#define TEXT2IMG_MAX_PIXELS 16777216u
#define TEXT2IMG_MAX_INPUT (64u * 1024u * 1024u)

typedef enum {
    COLOR_RGB,
    COLOR_GRAY,
    COLOR_MONO
} ColorMode;

typedef enum {
    METHOD_RAW,
    METHOD_HILBERT,
    METHOD_NOISE,
    METHOD_SIGNAL
} Method;

typedef struct {
    uint32_t width;
    uint32_t height;
    uint8_t *pixels;
    int channels;
} Image;

typedef struct {
    size_t size;
    double entropy;
    double mean;
    double printable_ratio;
    double whitespace_ratio;
    double vowel_ratio;
    double digit_ratio;
    size_t word_count;
    double avg_word_length;
    size_t unique_bytes;
    uint64_t seed;
    uint8_t digest[32];
} TextStats;

typedef struct {
    double luminance_entropy;
    double lag1_correlation;
    double edge_density;
    double luminance_stddev;
    int reproducible;
} EvalMetrics;

Image *image_create(uint32_t width, uint32_t height, int channels);
void image_free(Image *image);
int image_apply_color_mode(Image *image, ColorMode mode);

void text_stats_compute(const uint8_t *data, size_t size, TextStats *stats);
uint64_t text_seed_override(const TextStats *stats, int has_override, uint64_t override_value);

int method_generate(Method method, const uint8_t *data, size_t size,
                    const TextStats *stats, uint32_t width, uint32_t height,
                    Image *image);

int png_write(const char *path, const Image *image, char *error, size_t error_size);
int png_write_rgb(const char *path, const Image *image, char *error, size_t error_size);

EvalMetrics eval_compute(const Image *image);
int eval_reproducible(Method method, const uint8_t *data, size_t size,
                      const TextStats *stats, uint32_t width, uint32_t height);

const char *method_name(Method method);
const char *color_name(ColorMode mode);
int method_parse(const char *text, Method *method);
int color_parse(const char *text, ColorMode *mode);

#endif
