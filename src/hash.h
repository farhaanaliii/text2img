#ifndef TEXT2IMG_HASH_H
#define TEXT2IMG_HASH_H

#include <stddef.h>
#include <stdint.h>

void sha256_digest(const uint8_t *data, size_t size, uint8_t digest[32]);
uint64_t splitmix64_next(uint64_t *state);
uint64_t lattice_hash(uint64_t seed, int32_t x, int32_t y);
double lattice_value(uint64_t seed, int32_t x, int32_t y);

#endif
