#include "text2img.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc_table[256];
static int crc_table_ready = 0;

static void crc_table_build(void) {
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;

        for (int k = 0; k < 8; k++) {
            c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
        }

        crc_table[n] = c;
    }

    crc_table_ready = 1;
}

static uint32_t crc_compute(const uint8_t *data, size_t size) {
    if (!crc_table_ready) {
        crc_table_build();
    }

    uint32_t crc = 0xffffffffu;

    for (size_t i = 0; i < size; i++) {
        crc = crc_table[(crc ^ data[i]) & 0xff] ^ (crc >> 8);
    }

    return crc ^ 0xffffffffu;
}

static uint32_t adler_compute(const uint8_t *data, size_t size) {
    uint32_t a = 1;
    uint32_t b = 0;

    for (size_t i = 0; i < size; i++) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }

    return (b << 16) | a;
}

static void put_be32(uint8_t *at, uint32_t value) {
    at[0] = (uint8_t)(value >> 24);
    at[1] = (uint8_t)(value >> 16);
    at[2] = (uint8_t)(value >> 8);
    at[3] = (uint8_t)value;
}

static void put_le16(uint8_t *at, uint16_t value) {
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
}

static int write_all(FILE *file, const uint8_t *data, size_t size) {
    return size == 0 || fwrite(data, 1, size, file) == size;
}

static int write_chunk(FILE *file, const char *type, const uint8_t *data, size_t size) {
    uint8_t header[8];
    put_be32(header, (uint32_t)size);
    memcpy(header + 4, type, 4);
    if (!write_all(file, header, 8)) {
        return -1;
    }

    if (!write_all(file, data, size)) {
        return -1;
    }

    uint8_t *crc_input = malloc(size + 4);
    if (crc_input == NULL) {
        return -1;
    }

    memcpy(crc_input, type, 4);
    if (size > 0) {
        memcpy(crc_input + 4, data, size);
    }

    uint32_t crc = crc_compute(crc_input, size + 4);
    free(crc_input);
    uint8_t crc_bytes[4];
    put_be32(crc_bytes, crc);
    if (!write_all(file, crc_bytes, 4)) {
        return -1;
    }

    return 0;
}

int png_write(const char *path, const Image *image, char *error, size_t error_size) {
    if (path == NULL || image == NULL || image->pixels == NULL) {
        if (error != NULL) {
            snprintf(error, error_size, "invalid image or output path");
        }

        return -1;
    }

    size_t row_bytes = (size_t)image->width * (size_t)image->channels;
    size_t raw_size = (row_bytes + 1) * image->height;
    uint8_t *raw = malloc(raw_size);
    if (raw == NULL) {
        if (error != NULL) {
            snprintf(error, error_size, "out of memory");
        }

        return -1;
    }

    for (uint32_t y = 0; y < image->height; y++) {
        size_t at = (size_t)y * (row_bytes + 1);
        raw[at] = 0;
        memcpy(raw + at + 1, image->pixels + (size_t)y * row_bytes, row_bytes);
    }

    size_t block_count = (raw_size + 65534) / 65535;
    if (raw_size == 0) {
        block_count = 1;
    }

    size_t idat_size = 2 + block_count * 5 + raw_size + 4;
    uint8_t *idat = malloc(idat_size);
    if (idat == NULL) {
        free(raw);
        if (error != NULL) {
            snprintf(error, error_size, "out of memory");
        }

        return -1;
    }

    size_t pos = 0;
    idat[pos++] = 0x78;
    idat[pos++] = 0x01;
    size_t offset = 0;

    for (size_t block = 0; block < block_count; block++) {
        size_t remaining = raw_size - offset;
        size_t chunk = remaining < 65535 ? remaining : 65535;
        int final = (offset + chunk >= raw_size) ? 1 : 0;
        idat[pos++] = (uint8_t)final;
        put_le16(idat + pos, (uint16_t)chunk);
        pos += 2;
        put_le16(idat + pos, (uint16_t)(~chunk));
        pos += 2;
        if (chunk > 0) {
            memcpy(idat + pos, raw + offset, chunk);
            pos += chunk;
        }

        offset += chunk;
    }

    put_be32(idat + pos, adler_compute(raw, raw_size));
    pos += 4;
    free(raw);

    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        free(idat);
        if (error != NULL) {
            snprintf(error, error_size, "cannot open output file: %s", path);
        }

        return -1;
    }

    static const uint8_t signature[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    uint8_t ihdr[13];
    put_be32(ihdr, image->width);
    put_be32(ihdr + 4, image->height);
    ihdr[8] = 8;
    ihdr[9] = image->channels == 3 ? 2 : 0;
    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;
    int result = 0;
    if (!write_all(file, signature, 8) || write_chunk(file, "IHDR", ihdr, 13) != 0 ||
        write_chunk(file, "IDAT", idat, pos) != 0 || write_chunk(file, "IEND", NULL, 0) != 0) {
        result = -1;
        if (error != NULL) {
            snprintf(error, error_size, "failed writing PNG: %s", path);
        }
    }

    free(idat);
    if (fclose(file) != 0) {
        result = -1;
    }

    return result;
}

int png_write_rgb(const char *path, const Image *image, char *error, size_t error_size) {
    return png_write(path, image, error, error_size);
}
