#ifndef SOLRANDOM_H
#define SOLRANDOM_H

#define SOLRANDOM_STOP (('R' << 8) | 1)

/* RFC 8439 ChaCha20 block. Each key is used for exactly one block,
 * so the counter and nonce are both zero. Never return the key half. */
typedef unsigned char rng_byte;
typedef unsigned int rng_word;
typedef char rng_word_is_32_bits[sizeof(rng_word) == 4 ? 1 : -1];

static void
rng_wipe(void *p, unsigned n)
{
    volatile rng_byte *v = p;
    while (n--)
        *v++ = 0;
}

static rng_word
rng_rot(rng_word x, unsigned n)
{
    return (x << n) | (x >> (32 - n));
}

#define QR(a,b,c,d) do { \
    a += b; d = rng_rot(d ^ a, 16); \
    c += d; b = rng_rot(b ^ c, 12); \
    a += b; d = rng_rot(d ^ a, 8); \
    c += d; b = rng_rot(b ^ c, 7); \
} while (0)

static void
rng_step(rng_byte key[32], rng_byte out[32])
{
    rng_word s[16] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574};
    rng_word x[16];
    unsigned i, j;
    for (i = 0; i < 32; i++)
        s[4 + i/4] |= (rng_word)key[i] << (8 * (i%4));
    for (i = 0; i < 16; i++)
        x[i] = s[i];
    for (i = 0; i < 10; i++) {
        QR(x[0],x[4],x[8],x[12]);
        QR(x[1],x[5],x[9],x[13]);
        QR(x[2],x[6],x[10],x[14]);
        QR(x[3],x[7],x[11],x[15]);
        QR(x[0],x[5],x[10],x[15]);
        QR(x[1],x[6],x[11],x[12]);
        QR(x[2],x[7],x[8],x[13]);
        QR(x[3],x[4],x[9],x[14]);
    }
    for (i = 0; i < 16; i++) {
        rng_byte *dst = i < 8 ? key : out;
        x[i] += s[i];
        for (j = 0; j < 4; j++)
            dst[(i%8)*4 + j] = (rng_byte)(x[i] >> (8*j));
    }
    rng_wipe(s, sizeof s);
    rng_wipe(x, sizeof x);
}
#undef QR
#endif
