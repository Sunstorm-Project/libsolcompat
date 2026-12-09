/*
 * solcompat/random.h — Cryptographic and general-purpose randomness
 *
 * explicit_bzero, getentropy, arc4random family
 */
#ifndef SOLCOMPAT_RANDOM_H
#define SOLCOMPAT_RANDOM_H

#include <stddef.h>
#include <sys/types.h>
#include <stdint.h>
#include <sys/types.h>

/* Same Linux flag values as the installed sys/random.h overlay. */
#ifndef GRND_NONBLOCK
#define GRND_NONBLOCK 0x0001
#endif
#ifndef GRND_RANDOM
#define GRND_RANDOM 0x0002
#endif
#ifndef GRND_INSECURE
#define GRND_INSECURE 0x0004
#endif

#ifdef __cplusplus
extern "C" {
#endif

void explicit_bzero(void *s, size_t n);

ssize_t getrandom(void *buffer, size_t length, unsigned int flags);
int getentropy(void *buffer, size_t length);
ssize_t getrandom(void *buffer, size_t length, unsigned int flags);

uint32_t arc4random(void);
void arc4random_buf(void *buf, size_t nbytes);
uint32_t arc4random_uniform(uint32_t upper_bound);

#ifdef __cplusplus
}
#endif

#endif /* SOLCOMPAT_RANDOM_H */
