#include "text2img.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "hash.h"
#include "noise.h"

Image *image_create(uint32_t width, uint32_t height, int channels) {
    if (width == 0 || height == 0 || width > TEXT2IMG_MAX_DIMENSION ||
        height > TEXT2IMG_MAX_DIMENSION || (channels != 1 && channels != 3)) {
        return NULL;
    }

    uint64_t pixels = (uint64_t)width * height;
    if (pixels > TEXT2IMG_MAX_PIXELS) {
        return NULL;
    }

    Image *image = calloc(1, sizeof(Image));
    if (image == NULL) {
        return NULL;
    }

    image->width = width;
    image->height = height;
    image->channels = channels;
    image->pixels = calloc((size_t)pixels * (size_t)channels, 1);
    if (image->pixels == NULL) {
        free(image);

        return NULL;
    }

    return image;
}

void image_free(Image *image) {
    if (image == NULL) {
        return;
    }

    free(image->pixels);
    free(image);
}

static uint8_t clamp_byte(double value) {
    if (value <= 0.0) {
        return 0;
    }

    if (value >= 255.0) {
        return 255;
    }

    return (uint8_t)(value + 0.5);
}

int image_apply_color_mode(Image *image, ColorMode mode) {
    if (image == NULL || image->channels != 3) {
        return -1;
    }

    if (mode == COLOR_RGB) {
        return 0;
    }

    size_t count = (size_t)image->width * image->height;
    uint8_t *gray = malloc(count);
    if (gray == NULL) {
        return -1;
    }

    for (size_t i = 0; i < count; i++) {
        double luminance = 0.299 * image->pixels[i * 3] + 0.587 * image->pixels[i * 3 + 1] +
                           0.114 * image->pixels[i * 3 + 2];
        gray[i] = mode == COLOR_MONO ? (luminance >= 128.0 ? 255 : 0) : (uint8_t)(luminance + 0.5);
    }

    free(image->pixels);
    image->pixels = gray;
    image->channels = 1;

    return 0;
}

void text_stats_compute(const uint8_t *data, size_t size, TextStats *stats) {
    memset(stats, 0, sizeof(*stats));
    stats->size = size;
    if (size == 0) {
        sha256_digest(NULL, 0, stats->digest);
        stats->seed = 0;

        for (int i = 0; i < 8; i++) {
            stats->seed = (stats->seed << 8) | stats->digest[i];
        }

        return;
    }

    size_t freq[256] = {0};
    size_t printable = 0, whitespace = 0, vowels = 0, digits = 0;
    double sum = 0.0;
    int in_word = 0;
    size_t word_length = 0;
    size_t word_length_total = 0;

    for (size_t i = 0; i < size; i++) {
        uint8_t byte = data[i];
        freq[byte]++;
        sum += byte;
        if (byte >= 32 && byte <= 126) {
            printable++;
        }

        if (byte == ' ' || byte == '\n' || byte == '\r' || byte == '\t') {
            whitespace++;
        }

        if (byte == 'a' || byte == 'e' || byte == 'i' || byte == 'o' || byte == 'u' ||
            byte == 'A' || byte == 'E' || byte == 'I' || byte == 'O' || byte == 'U') {
            vowels++;
        }

        if (byte >= '0' && byte <= '9') {
            digits++;
        }

        int is_space = (byte == ' ' || byte == '\n' || byte == '\r' || byte == '\t');
        if (!is_space && !in_word) {
            in_word = 1;
            word_length = 1;
        } else if (!is_space) {
            word_length++;
        } else if (in_word) {
            stats->word_count++;
            word_length_total += word_length;
            in_word = 0;
        }
    }

    if (in_word) {
        stats->word_count++;
        word_length_total += word_length;
    }

    stats->mean = sum / (double)size;
    stats->printable_ratio = (double)printable / (double)size;
    stats->whitespace_ratio = (double)whitespace / (double)size;
    stats->vowel_ratio = (double)vowels / (double)size;
    stats->digit_ratio = (double)digits / (double)size;
    stats->avg_word_length = stats->word_count > 0
                                 ? (double)word_length_total / (double)stats->word_count
                                 : 0.0;
    double entropy = 0.0;

    for (int i = 0; i < 256; i++) {
        if (freq[i] == 0) {
            continue;
        }

        stats->unique_bytes++;
        double p = (double)freq[i] / (double)size;
        entropy -= p * (log(p) / log(2.0));
    }

    stats->entropy = entropy;
    sha256_digest(data, size, stats->digest);

    for (int i = 0; i < 8; i++) {
        stats->seed = (stats->seed << 8) | stats->digest[i];
    }
}

uint64_t text_seed_override(const TextStats *stats, int has_override, uint64_t override_value) {
    return has_override ? override_value : stats->seed;
}

static void hsl_to_rgb(double h, double s, double l, uint8_t *r, uint8_t *g, uint8_t *b) {
    while (h < 0.0) {
        h += 360.0;
    }

    while (h >= 360.0) {
        h -= 360.0;
    }

    double c = (1.0 - fabs(2.0 * l - 1.0)) * s;
    double x = c * (1.0 - fabs(fmod(h / 60.0, 2.0) - 1.0));
    double m = l - c / 2.0;
    double rp = 0.0, gp = 0.0, bp = 0.0;
    if (h < 60.0) {
        rp = c; gp = x;
    } else if (h < 120.0) {
        rp = x; gp = c;
    } else if (h < 180.0) {
        gp = c; bp = x;
    } else if (h < 240.0) {
        gp = x; bp = c;
    } else if (h < 300.0) {
        rp = x; bp = c;
    } else {
        rp = c; bp = x;
    }

    *r = clamp_byte((rp + m) * 255.0);
    *g = clamp_byte((gp + m) * 255.0);
    *b = clamp_byte((bp + m) * 255.0);
}

static void palette_color(const TextStats *stats, double t, uint8_t *r, uint8_t *g, uint8_t *b) {
    double hue = fmod(stats->mean * 1.41 + stats->entropy * 23.0, 360.0);
    uint8_t stops[3][3];
    hsl_to_rgb(hue, 0.55, 0.16, &stops[0][0], &stops[0][1], &stops[0][2]);
    hsl_to_rgb(hue + 45.0, 0.45, 0.48, &stops[1][0], &stops[1][1], &stops[1][2]);
    hsl_to_rgb(hue + 110.0, 0.38, 0.76, &stops[2][0], &stops[2][1], &stops[2][2]);
    if (t < 0.0) {
        t = 0.0;
    }

    if (t > 1.0) {
        t = 1.0;
    }

    int lower = t < 0.5 ? 0 : 1;
    double local = t < 0.5 ? t * 2.0 : (t - 0.5) * 2.0;
    *r = clamp_byte(stops[lower][0] + (stops[lower + 1][0] - stops[lower][0]) * local);
    *g = clamp_byte(stops[lower][1] + (stops[lower + 1][1] - stops[lower][1]) * local);
    *b = clamp_byte(stops[lower][2] + (stops[lower + 1][2] - stops[lower][2]) * local);
}

static uint8_t stream_byte(const uint8_t *data, size_t size, size_t index) {
    if (size == 0) {
        return 0;
    }

    return data[index % size];
}

static int method_raw(const uint8_t *data, size_t size, Image *image) {
    size_t count = (size_t)image->width * image->height;

    for (size_t i = 0; i < count; i++) {
        image->pixels[i * 3] = stream_byte(data, size, i * 3);
        image->pixels[i * 3 + 1] = stream_byte(data, size, i * 3 + 1);
        image->pixels[i * 3 + 2] = stream_byte(data, size, i * 3 + 2);
    }

    return 0;
}

static void hilbert_rotate(int n, int *x, int *y, int rx, int ry) {
    if (ry == 0) {
        if (rx == 1) {
            *x = n - 1 - *x;
            *y = n - 1 - *y;
        }

        int tmp = *x;
        *x = *y;
        *y = tmp;
    }
}

static void hilbert_xy(int n, int d, int *x, int *y) {
    int rx, ry, s, t = d;
    *x = 0;
    *y = 0;

    for (s = 1; s < n; s *= 2) {
        rx = 1 & (t / 2);
        ry = 1 & (t ^ rx);
        hilbert_rotate(s, x, y, rx, ry);
        *x += s * rx;
        *y += s * ry;
        t /= 4;
    }
}

static int method_hilbert(const uint8_t *data, size_t size, Image *image) {
    int n = (int)image->width;
    size_t count = (size_t)image->width * image->height;

    for (size_t d = 0; d < count; d++) {
        int x = 0, y = 0;
        hilbert_xy(n, (int)d, &x, &y);
        size_t at = ((size_t)y * image->width + (size_t)x) * 3;
        image->pixels[at] = stream_byte(data, size, d * 3);
        image->pixels[at + 1] = stream_byte(data, size, d * 3 + 1);
        image->pixels[at + 2] = stream_byte(data, size, d * 3 + 2);
    }

    return 0;
}

static int method_noise(const TextStats *stats, Image *image) {
    double scale = 3.0 + (stats->entropy / 8.0) * 3.0;
    double strength = 2.0 + stats->vowel_ratio * 4.0;

    for (uint32_t y = 0; y < image->height; y++) {
        for (uint32_t x = 0; x < image->width; x++) {
            double nx = (double)x / (double)image->width * scale;
            double ny = (double)y / (double)image->height * scale;
            double value = noise_warped(stats->seed, nx, ny, strength);
            double detail = noise_fbm(stats->seed ^ 0xabcdefull, nx * 3.0, ny * 3.0, 3);
            double t = value * 0.85 + detail * 0.15;
            uint8_t r = 0, g = 0, b = 0;
            palette_color(stats, t, &r, &g, &b);
            size_t at = ((size_t)y * image->width + x) * 3;
            image->pixels[at] = r;
            image->pixels[at + 1] = g;
            image->pixels[at + 2] = b;
        }
    }

    return 0;
}

#define SIGNAL_PROFILE_LEN 1024

static void signal_profile_build(const uint8_t *data, size_t size, double profile[SIGNAL_PROFILE_LEN]) {
    if (size == 0) {
        for (int i = 0; i < SIGNAL_PROFILE_LEN; i++) {
            profile[i] = 0.5;
        }

        return;
    }

    double sampled[SIGNAL_PROFILE_LEN];

    for (int i = 0; i < SIGNAL_PROFILE_LEN; i++) {
        double position = (double)i / (double)(SIGNAL_PROFILE_LEN - 1) * (double)(size - 1);
        size_t lower = (size_t)position;
        size_t upper = lower + 1 < size ? lower + 1 : lower;
        double local = position - (double)lower;
        sampled[i] = ((double)data[lower] / 255.0) * (1.0 - local) +
                     ((double)data[upper] / 255.0) * local;
    }

    double smoothed[SIGNAL_PROFILE_LEN];

    for (int i = 0; i < SIGNAL_PROFILE_LEN; i++) {
        double total = 0.0;
        int count = 0;

        for (int k = -32; k <= 32; k++) {
            int at = i + k;
            if (at < 0) {
                at = 0;
            }

            if (at >= SIGNAL_PROFILE_LEN) {
                at = SIGNAL_PROFILE_LEN - 1;
            }

            total += sampled[at];
            count++;
        }

        smoothed[i] = total / (double)count;
    }

    double low = smoothed[0];
    double high = smoothed[0];

    for (int i = 1; i < SIGNAL_PROFILE_LEN; i++) {
        if (smoothed[i] < low) {
            low = smoothed[i];
        }

        if (smoothed[i] > high) {
            high = smoothed[i];
        }
    }

    double range = high - low;

    for (int i = 0; i < SIGNAL_PROFILE_LEN; i++) {
        profile[i] = range > 1e-9 ? (smoothed[i] - low) / range : 0.5;
    }
}

static double signal_profile_at(const double profile[SIGNAL_PROFILE_LEN], double fraction) {
    while (fraction < 0.0) {
        fraction += 1.0;
    }

    while (fraction >= 1.0) {
        fraction -= 1.0;
    }

    double position = fraction * SIGNAL_PROFILE_LEN;
    int lower = (int)position % SIGNAL_PROFILE_LEN;
    int upper = (lower + 1) % SIGNAL_PROFILE_LEN;
    double local = position - (int)position;

    return profile[lower] + (profile[upper] - profile[lower]) * local;
}

static double signal_height(const double profile[SIGNAL_PROFILE_LEN], double xf, double yf) {
    return 0.5 * signal_profile_at(profile, xf) + 0.5 * signal_profile_at(profile, yf);
}

static int method_signal(const uint8_t *data, size_t size, const TextStats *stats, Image *image) {
    double profile[SIGNAL_PROFILE_LEN];
    signal_profile_build(data, size, profile);

    for (uint32_t y = 0; y < image->height; y++) {
        for (uint32_t x = 0; x < image->width; x++) {
            double xf = (double)x / (double)image->width;
            double yf = (double)y / (double)image->height;
            double height = signal_height(profile, xf, yf);
            double hx = signal_height(profile, xf + 1.0 / (double)image->width, yf);
            double hy = signal_height(profile, xf, yf + 1.0 / (double)image->height);
            double gx = (hx - height) * (double)image->width;
            double gy = (hy - height) * (double)image->height;
            double shade = 0.85 - gx * 0.05 - gy * 0.05;
            if (shade < 0.55) {
                shade = 0.55;
            }

            if (shade > 1.05) {
                shade = 1.05;
            }

            uint8_t r = 0, g = 0, b = 0;
            palette_color(stats, height, &r, &g, &b);
            size_t at = ((size_t)y * image->width + x) * 3;
            image->pixels[at] = clamp_byte(r * shade);
            image->pixels[at + 1] = clamp_byte(g * shade);
            image->pixels[at + 2] = clamp_byte(b * shade);
        }
    }

    return 0;
}

int method_generate(Method method, const uint8_t *data, size_t size,
                    const TextStats *stats, uint32_t width, uint32_t height,
                    Image *image) {
    if (image == NULL || image->width != width || image->height != height) {
        return -1;
    }

    switch (method) {
        case METHOD_RAW:

            return method_raw(data, size, image);
        case METHOD_HILBERT:

            return method_hilbert(data, size, image);
        case METHOD_NOISE:

            return method_noise(stats, image);
        case METHOD_SIGNAL:

            return method_signal(data, size, stats, image);
    }

    return -1;
}

EvalMetrics eval_compute(const Image *image) {
    EvalMetrics metrics;
    memset(&metrics, 0, sizeof(metrics));
    if (image == NULL || image->width == 0 || image->height == 0) {
        return metrics;
    }

    size_t count = (size_t)image->width * image->height;
    double *luminance = malloc(count * sizeof(double));
    if (luminance == NULL) {
        return metrics;
    }

    size_t histogram[256] = {0};
    double sum = 0.0;

    for (size_t i = 0; i < count; i++) {
        double value;
        if (image->channels == 1) {
            value = image->pixels[i];
        } else {
            value = 0.299 * image->pixels[i * 3] + 0.587 * image->pixels[i * 3 + 1] +
                    0.114 * image->pixels[i * 3 + 2];
        }

        luminance[i] = value;
        histogram[(int)(value + 0.5) > 255 ? 255 : (int)(value + 0.5)]++;
        sum += value;
    }

    double mean = sum / (double)count;
    double variance = 0.0;
    double entropy = 0.0;

    for (size_t i = 0; i < count; i++) {
        double diff = luminance[i] - mean;
        variance += diff * diff;
    }

    for (int i = 0; i < 256; i++) {
        if (histogram[i] == 0) {
            continue;
        }

        double p = (double)histogram[i] / (double)count;
        entropy -= p * (log(p) / log(2.0));
    }

    double covariance = 0.0;
    double variance_right = 0.0;
    size_t pairs = 0;

    for (uint32_t y = 0; y < image->height; y++) {
        for (uint32_t x = 0; x + 1 < image->width; x++) {
            size_t at = (size_t)y * image->width + x;
            covariance += (luminance[at] - mean) * (luminance[at + 1] - mean);
            variance_right += (luminance[at + 1] - mean) * (luminance[at + 1] - mean);
            pairs++;
        }
    }

    size_t edges = 0;

    for (uint32_t y = 0; y < image->height; y++) {
        for (uint32_t x = 0; x < image->width; x++) {
            size_t at = (size_t)y * image->width + x;
            double dx = x + 1 < image->width ? fabs(luminance[at + 1] - luminance[at]) : 0.0;
            double dy = y + 1 < image->height ? fabs(luminance[at + image->width] - luminance[at]) : 0.0;
            if (dx > 24.0 || dy > 24.0) {
                edges++;
            }
        }
    }

    metrics.luminance_entropy = entropy;
    metrics.luminance_stddev = sqrt(variance / (double)count);
    metrics.lag1_correlation = (pairs > 0 && variance > 0.0 && variance_right > 0.0)
                                   ? (covariance / (double)pairs) /
                                         sqrt((variance / (double)count) * (variance_right / (double)pairs))
                                   : 0.0;
    metrics.edge_density = (double)edges / (double)count;
    free(luminance);

    return metrics;
}

int eval_reproducible(Method method, const uint8_t *data, size_t size,
                      const TextStats *stats, uint32_t width, uint32_t height) {
    Image *first = image_create(width, height, 3);
    Image *second = image_create(width, height, 3);
    if (first == NULL || second == NULL) {
        image_free(first);
        image_free(second);

        return 0;
    }

    int ok = method_generate(method, data, size, stats, width, height, first) == 0 &&
             method_generate(method, data, size, stats, width, height, second) == 0;
    int same = ok && memcmp(first->pixels, second->pixels,
                            (size_t)width * height * 3) == 0;
    image_free(first);
    image_free(second);

    return same;
}

const char *method_name(Method method) {
    switch (method) {
        case METHOD_RAW: return "raw";
        case METHOD_HILBERT: return "hilbert";
        case METHOD_NOISE: return "noise";
        case METHOD_SIGNAL: return "signal";
    }

    return "unknown";
}

const char *color_name(ColorMode mode) {
    switch (mode) {
        case COLOR_RGB: return "rgb";
        case COLOR_GRAY: return "gray";
        case COLOR_MONO: return "mono";
    }

    return "unknown";
}

int method_parse(const char *text, Method *method) {
    if (text == NULL || method == NULL) {
        return -1;
    }

    if (strcmp(text, "raw") == 0) {
        *method = METHOD_RAW;
    } else if (strcmp(text, "hilbert") == 0) {
        *method = METHOD_HILBERT;
    } else if (strcmp(text, "noise") == 0) {
        *method = METHOD_NOISE;
    } else if (strcmp(text, "signal") == 0) {
        *method = METHOD_SIGNAL;
    } else {
        return -1;
    }

    return 0;
}

int color_parse(const char *text, ColorMode *mode) {
    if (text == NULL || mode == NULL) {
        return -1;
    }

    if (strcmp(text, "rgb") == 0) {
        *mode = COLOR_RGB;
    } else if (strcmp(text, "gray") == 0) {
        *mode = COLOR_GRAY;
    } else if (strcmp(text, "mono") == 0) {
        *mode = COLOR_MONO;
    } else {
        return -1;
    }

    return 0;
}
