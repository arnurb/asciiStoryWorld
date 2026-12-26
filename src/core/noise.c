#include "noise.h"

#include <math.h>

uint32_t rng_next(uint32_t *s)
{
    uint32_t x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

void perlin_init(Perlin *p, uint32_t seed)
{
    uint32_t st = seed * 2654435761u + 0x6D2B79F5u;
    for (int i = 0; i < 256; i++) p->perm[i] = (uint8_t)i;
    for (int i = 255; i > 0; i--) { /* Fisher-Yates */
        int j = (int)(rng_next(&st) % (uint32_t)(i + 1));
        uint8_t t = p->perm[i];
        p->perm[i] = p->perm[j];
        p->perm[j] = t;
    }
    for (int i = 0; i < 256; i++) p->perm[256 + i] = p->perm[i];
}

static float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
static float lerp(float a, float b, float t) { return a + t * (b - a); }

static float grad(int hash, float x, float y)
{
    switch (hash & 7) { /* 8 gradient directions */
    case 0: return x + y;
    case 1: return -x + y;
    case 2: return x - y;
    case 3: return -x - y;
    case 4: return x;
    case 5: return -x;
    case 6: return y;
    default: return -y;
    }
}

float perlin2(const Perlin *p, float x, float y)
{
    float fx = floorf(x), fy = floorf(y);
    int xi = (int)fx & 255, yi = (int)fy & 255;
    float xf = x - fx, yf = y - fy;
    float u = fade(xf), v = fade(yf);
    const uint8_t *P = p->perm;
    int aa = P[P[xi] + yi], ab = P[P[xi] + yi + 1];
    int ba = P[P[xi + 1] + yi], bb = P[P[xi + 1] + yi + 1];
    float x1 = lerp(grad(aa, xf, yf), grad(ba, xf - 1, yf), u);
    float x2 = lerp(grad(ab, xf, yf - 1), grad(bb, xf - 1, yf - 1), u);
    return lerp(x1, x2, v) * 0.7071f * 1.41421356f; /* ~[-1,1] */
}

float perlin_fbm(const Perlin *p, float x, float y, int octaves, float persistence)
{
    float sum = 0, amp = 1, freq = 1, norm = 0;
    if (octaves < 1) octaves = 1;
    for (int i = 0; i < octaves; i++) {
        /* offset each octave so lattice points don't line up */
        sum += amp * perlin2(p, x * freq + (float)i * 17.13f, y * freq + (float)i * 31.71f);
        norm += amp;
        amp *= persistence;
        freq *= 2.0f;
    }
    return sum / norm;
}
