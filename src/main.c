#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "text2img.h"

static void print_usage(const char *program) {
    fprintf(stderr,
            "Usage: %s --text TEXT | --input FILE [--input - for stdin]\n"
            "       [--method raw|hilbert|noise|signal|all] [--width N] [--height N]\n"
            "       [--color rgb|gray|mono] [--output FILE] [--output-dir DIR]\n"
            "       [--compare] [--stats] [--seed N]\n"
            "\n"
            "Defaults: method=noise, size=512x512, color=rgb, output=out.png.\n"
            "hilbert needs a square power-of-two size (for example 256x256 or 512x512).\n"
            "--method all and --compare need --output-dir; --compare also prints metrics\n"
            "and writes metrics.csv into that directory.\n",
            program);
}

static int is_power_of_two(uint32_t value) {
    return value != 0 && (value & (value - 1)) == 0;
}

static int ensure_dir(const char *path) {
    if (mkdir(path, 0755) == 0 || errno == EEXIST) {
        return 0;
    }

    return -1;
}

static uint8_t *read_all(FILE *file, size_t *size_out) {
    size_t capacity = 65536;
    size_t size = 0;
    uint8_t *data = malloc(capacity);
    if (data == NULL) {
        return NULL;
    }

    while (1) {
        if (size == capacity) {
            if (capacity >= TEXT2IMG_MAX_INPUT) {
                free(data);

                return NULL;
            }

            size_t next = capacity * 2;
            if (next > TEXT2IMG_MAX_INPUT) {
                next = TEXT2IMG_MAX_INPUT;
            }

            uint8_t *grown = realloc(data, next);
            if (grown == NULL) {
                free(data);

                return NULL;
            }

            data = grown;
            capacity = next;
        }

        size_t room = capacity - size;
        size_t read = fread(data + size, 1, room, file);
        size += read;
        if (read < room) {
            if (feof(file)) {
                break;
            }

            free(data);

            return NULL;
        }

        if (size >= TEXT2IMG_MAX_INPUT) {
            int extra = fgetc(file);
            if (extra != EOF) {
                free(data);

                return NULL;
            }

            break;
        }
    }

    *size_out = size;

    return data;
}

static int generate_one(Method method, const uint8_t *data, size_t size,
                        const TextStats *stats, uint32_t width, uint32_t height,
                        ColorMode color, const char *path, char *error, size_t error_size) {
    if (method == METHOD_HILBERT && (width != height || !is_power_of_two(width))) {
        snprintf(error, error_size, "hilbert needs a square power-of-two size");

        return -1;
    }

    Image *image = image_create(width, height, 3);
    if (image == NULL) {
        snprintf(error, error_size, "invalid image size");

        return -1;
    }

    int result = method_generate(method, data, size, stats, width, height, image);
    if (result == 0) {
        result = image_apply_color_mode(image, color);
    }

    if (result == 0) {
        result = png_write(path, image, error, error_size);
    }

    image_free(image);

    return result;
}

static void print_stats(const TextStats *stats) {
    printf("input_bytes=%zu entropy=%.3f mean=%.2f unique_bytes=%zu words=%zu "
           "avg_word_length=%.2f printable=%.3f whitespace=%.3f vowels=%.3f digits=%.3f\n",
           stats->size, stats->entropy, stats->mean, stats->unique_bytes, stats->word_count,
           stats->avg_word_length, stats->printable_ratio, stats->whitespace_ratio,
           stats->vowel_ratio, stats->digit_ratio);
}

int main(int argc, char **argv) {
    const char *text_arg = NULL;
    const char *input_path = NULL;
    const char *method_arg = "noise";
    const char *color_arg = "rgb";
    const char *output_path = NULL;
    const char *output_dir = NULL;
    uint32_t width = 512;
    uint32_t height = 512;
    int compare = 0;
    int show_stats = 0;
    int has_seed = 0;
    uint64_t seed_override = 0;

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        const char *value = NULL;
        if (i + 1 < argc && (strcmp(arg, "--text") == 0 || strcmp(arg, "--input") == 0 ||
                             strcmp(arg, "--method") == 0 || strcmp(arg, "--width") == 0 ||
                             strcmp(arg, "--height") == 0 || strcmp(arg, "--color") == 0 ||
                             strcmp(arg, "--output") == 0 || strcmp(arg, "--output-dir") == 0 ||
                             strcmp(arg, "--seed") == 0)) {
            value = argv[++i];
        }

        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            print_usage(argv[0]);

            return 0;
        } else if (strcmp(arg, "--text") == 0) {
            text_arg = value;
        } else if (strcmp(arg, "--input") == 0) {
            input_path = value;
        } else if (strcmp(arg, "--method") == 0) {
            method_arg = value;
        } else if (strcmp(arg, "--width") == 0) {
            width = (uint32_t)strtoul(value, NULL, 10);
        } else if (strcmp(arg, "--height") == 0) {
            height = (uint32_t)strtoul(value, NULL, 10);
        } else if (strcmp(arg, "--color") == 0) {
            color_arg = value;
        } else if (strcmp(arg, "--output") == 0) {
            output_path = value;
        } else if (strcmp(arg, "--output-dir") == 0) {
            output_dir = value;
        } else if (strcmp(arg, "--seed") == 0) {
            seed_override = strtoull(value, NULL, 0);
            has_seed = 1;
        } else if (strcmp(arg, "--compare") == 0) {
            compare = 1;
        } else if (strcmp(arg, "--stats") == 0) {
            show_stats = 1;
        } else {
            fprintf(stderr, "unknown argument: %s\n", arg);
            print_usage(argv[0]);

            return 2;
        }
    }

    if (text_arg != NULL && input_path != NULL) {
        fprintf(stderr, "use only one of --text and --input\n");

        return 2;
    }

    if (text_arg == NULL && input_path == NULL) {
        fprintf(stderr, "missing input: use --text TEXT or --input FILE\n");
        print_usage(argv[0]);

        return 2;
    }

    int all_methods = compare || strcmp(method_arg, "all") == 0;
    if (all_methods && output_dir == NULL) {
        fprintf(stderr, "--method all and --compare need --output-dir\n");

        return 2;
    }

    if (!all_methods && output_dir != NULL) {
        fprintf(stderr, "--output-dir is only for --method all / --compare\n");

        return 2;
    }

    if (width == 0 || height == 0 || width > TEXT2IMG_MAX_DIMENSION ||
        height > TEXT2IMG_MAX_DIMENSION ||
        (uint64_t)width * height > TEXT2IMG_MAX_PIXELS) {
        fprintf(stderr, "invalid size: width and height must be 1..%d with at most %u pixels\n",
                TEXT2IMG_MAX_DIMENSION, TEXT2IMG_MAX_PIXELS);

        return 2;
    }

    ColorMode color;
    if (color_parse(color_arg, &color) != 0) {
        fprintf(stderr, "unknown color: %s\n", color_arg);

        return 2;
    }

    Method single_method = METHOD_NOISE;
    if (!all_methods && method_parse(method_arg, &single_method) != 0) {
        fprintf(stderr, "unknown method: %s\n", method_arg);

        return 2;
    }

    uint8_t *data = NULL;
    size_t size = 0;
    if (text_arg != NULL) {
        size = strlen(text_arg);
        data = malloc(size > 0 ? size : 1);
        if (data == NULL) {
            fprintf(stderr, "out of memory\n");

            return 1;
        }

        if (size > 0) {
            memcpy(data, text_arg, size);
        }
    } else if (strcmp(input_path, "-") == 0) {
        data = read_all(stdin, &size);
        if (data == NULL) {
            fprintf(stderr, "failed reading stdin or input exceeds %u bytes\n", TEXT2IMG_MAX_INPUT);

            return 1;
        }
    } else {
        FILE *file = fopen(input_path, "rb");
        if (file == NULL) {
            fprintf(stderr, "cannot open input file: %s\n", input_path);

            return 1;
        }

        data = read_all(file, &size);
        fclose(file);
        if (data == NULL) {
            fprintf(stderr, "failed reading input or input exceeds %u bytes\n", TEXT2IMG_MAX_INPUT);

            return 1;
        }
    }

    TextStats stats;
    text_stats_compute(data, size, &stats);
    if (has_seed) {
        stats.seed = seed_override;
    }

    if (show_stats || compare) {
        print_stats(&stats);
    }

    char error[512];
    int status = 0;
    if (!all_methods) {
        const char *path = output_path != NULL ? output_path : "out.png";
        if (generate_one(single_method, data, size, &stats, width, height, color, path,
                         error, sizeof(error)) != 0) {
            fprintf(stderr, "error: %s\n", error);
            status = 1;
        } else {
            printf("%s\n", path);
        }

        free(data);

        return status;
    }

    if (ensure_dir(output_dir) != 0) {
        fprintf(stderr, "cannot create output directory: %s\n", output_dir);
        free(data);

        return 1;
    }

    FILE *csv = NULL;
    if (compare) {
        char csv_path[1024];
        snprintf(csv_path, sizeof(csv_path), "%s/metrics.csv", output_dir);
        csv = fopen(csv_path, "w");
        if (csv != NULL) {
            fprintf(csv, "method,color,width,height,luminance_entropy,lag1_correlation,"
                         "edge_density,luminance_stddev,reproducible\n");
        }

        printf("method,color,width,height,luminance_entropy,lag1_correlation,edge_density,"
               "luminance_stddev,reproducible\n");
    }

    static const Method methods[4] = {METHOD_RAW, METHOD_HILBERT, METHOD_NOISE, METHOD_SIGNAL};

    for (int i = 0; i < 4; i++) {
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s.png", output_dir, method_name(methods[i]));
        if (generate_one(methods[i], data, size, &stats, width, height, color, path,
                         error, sizeof(error)) != 0) {
            fprintf(stderr, "skipped %s: %s\n", method_name(methods[i]), error);
            continue;
        }

        printf("%s\n", path);
        if (compare) {
            Image *image = image_create(width, height, 3);
            if (image == NULL) {
                continue;
            }

            if (method_generate(methods[i], data, size, &stats, width, height, image) == 0 &&
                image_apply_color_mode(image, color) == 0) {
                EvalMetrics metrics = eval_compute(image);
                metrics.reproducible = eval_reproducible(methods[i], data, size, &stats,
                                                         width, height);
                printf("%s,%s,%u,%u,%.4f,%.4f,%.4f,%.2f,%d\n", method_name(methods[i]),
                       color_name(color), width, height, metrics.luminance_entropy,
                       metrics.lag1_correlation, metrics.edge_density, metrics.luminance_stddev,
                       metrics.reproducible);
                if (csv != NULL) {
                    fprintf(csv, "%s,%s,%u,%u,%.4f,%.4f,%.4f,%.2f,%d\n",
                            method_name(methods[i]), color_name(color), width, height,
                            metrics.luminance_entropy, metrics.lag1_correlation,
                            metrics.edge_density, metrics.luminance_stddev, metrics.reproducible);
                }
            }

            image_free(image);
        }
    }

    if (csv != NULL) {
        fclose(csv);
    }

    free(data);

    return status;
}
