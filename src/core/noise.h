/*
 * noise.h — seeded 2D Perlin (gradient) noise with fractal octaves.
 * Deterministic for a given seed on every platform (own PRNG, no rand()).
 */
#ifndef CORE_NOISE_H
#define CORE_NOISE_H

#include <stdint.h>

typedef struct {
    uint8_t perm[512];
} Perlin;

void perlin_init(Perlin *p, uint32_t seed);
/* Single octave, roughly in [-1, 1]. */
float perlin2(const Perlin *p, float x, float y);
/* Fractal Brownian motion: `octaves` layers, each at double frequency and
 * `persistence` x amplitude. Normalised to roughly [-1, 1]. */
float perlin_fbm(const Perlin *p, float x, float y, int octaves, float persistence);

/* Small deterministic PRNG (xorshift32), also handy for random seeds. */
uint32_t rng_next(uint32_t *state);

#endif
