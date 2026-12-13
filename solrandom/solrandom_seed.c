/* One-shot boot collector. A saved seed can supplement fresh jitter,
 * but a failed health test must never fall back to disk or wall time. */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <termios.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "jitterentropy.h"
#include "solrandom.h"

#define SEED "/etc/solrandom.seed"
#define CONTROL "/devices/pseudo/solrandom@0:seed"

static int collect(rng_byte seed[32])
{
    unsigned flags = JENT_DISABLE_INTERNAL_TIMER | JENT_FORCE_FIPS;
    struct rand_data *ec;
    ssize_t n;
    int error = jent_entropy_init_ex(3, flags);
    if (error) {
        fputs("solrandom: jitter startup test failed\n", stderr);
        return 1;
    }
    ec = jent_entropy_collector_alloc(3, flags);
    if (!ec) {
        fputs("solrandom: collector unavailable\n", stderr);
        return 1;
    }
    n = jent_read_entropy(ec, (char *)seed, 32);
    jent_entropy_collector_free(ec);
    if (n != 32)
        fputs("solrandom: jitter read failed\n", stderr);
    return n != 32;
}

static int mix_saved(rng_byte seed[32])
{
    struct stat st, before;
    struct flock lk = {0};
    rng_byte next[32];
    int fd, i, status = 1;
    if (lstat(SEED, &before))
        return errno != ENOENT;
    if (!S_ISREG(before.st_mode) || (fd = open(SEED, O_RDWR)) < 0)
        return 1;
    lk.l_type = F_WRLCK;
    lk.l_whence = SEEK_SET;
    if (fcntl(fd, F_SETLK, &lk) || fstat(fd, &st) ||
        st.st_dev != before.st_dev || st.st_ino != before.st_ino ||
        st.st_uid || (st.st_mode & 077) || st.st_nlink != 1 ||
        st.st_size != 32 || read(fd, next, 32) != 32)
        goto done;
    for (i = 0; i < 32; i++)
        next[i] ^= seed[i];
    rng_step(next, seed);
    if (!lseek(fd, 0, SEEK_SET) && write(fd, next, 32) == 32 && !fsync(fd))
        status = 0;
done:
    rng_wipe(next, sizeof next);
    close(fd);
    return status;
}

/* Only for a dedicated QEMU port connected to the trusted host wrapper.
 * Never autodetect a serial entropy source or fall back to one. */
static int collect_host(rng_byte seed[32])
{
    struct termios saved, raw;
    struct stat st;
    char reply[68];
    unsigned i, pos = 0;
    int fd, status = 1;
    /* Both dial-in and dial-out names address the same UART. */
    if (stat("/dev/term/b", &st) || !S_ISCHR(st.st_mode) || st.st_uid ||
        (st.st_mode & 077))
        return 1;
    fd = open("/dev/cua/b", O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0)
        return 1;
    if (fstat(fd, &st) || !S_ISCHR(st.st_mode) || st.st_uid ||
        (st.st_mode & 077) || tcgetattr(fd, &saved))
        goto done;
    raw = saved;
    raw.c_iflag = raw.c_oflag = raw.c_lflag = 0;
    raw.c_cflag = CLOCAL | CS8 | CREAD;
    cfsetispeed(&raw, B9600);
    cfsetospeed(&raw, B9600);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 30;
    if (tcsetattr(fd, TCSAFLUSH, &raw))
        goto done;
    if (fcntl(fd, F_SETFL, 0) || write(fd, "SSTRAND1\n", 9) != 9)
        goto restore;
    while (pos < sizeof reply) {
        ssize_t n = read(fd, reply + pos, sizeof reply - pos);
        if (n <= 0)
            goto restore;
        pos += n;
    }
    if (memcmp(reply, "R1:", 3) || reply[67] != '\n')
        goto restore;
    for (i = 0; i < 64; i++) {
        unsigned c = reply[i + 3];
        if (c >= 'a' && c <= 'f')
            c = c - 'a' + 10;
        else if (c >= '0' && c <= '9')
            c -= '0';
        else
            goto restore;
        if (i & 1)
            seed[i/2] |= c;
        else
            seed[i/2] = c << 4;
    }
    status = 0;
restore:
    tcsetattr(fd, TCSAFLUSH, &saved);
done:
    rng_wipe(reply, sizeof reply);
    close(fd);
    return status;
}

int main(int argc, char **argv)
{
    struct rlimit limit = {0, 0};
    struct stat st;
    rng_byte seed[32];
    int ctl, status = 1;
    int check = argc == 2 && !strcmp(argv[1], "--check");
    if (argc == 2 && !strcmp(argv[1], "--stop") && geteuid() == 0) {
        ctl = open(CONTROL, O_WRONLY);
        if (ctl < 0 || ioctl(ctl, SOLRANDOM_STOP, 0)) {
            perror("solrandom: stop");
            return 1;
        }
        close(ctl);
        return 0;
    }
    if ((!check && (argc != 1 || geteuid())) ||
        setrlimit(RLIMIT_CORE, &limit))
        return 1;
    alarm(90);
    if (check) {
        if (collect(seed))
            goto done;
        puts("solrandom: jitter startup and 32-byte collection passed");
        status = 0;
        goto done;
    }
    if (!lstat("/etc/solrandom.qemu", &st)) {
        if (!S_ISREG(st.st_mode) || st.st_uid || (st.st_mode & 077) ||
            collect_host(seed)) {
            fputs("solrandom: private QEMU port B unavailable or invalid\n", stderr);
            goto done;
        }
    } else if (errno != ENOENT || collect(seed)) {
        goto done;
    }
    ctl = open(CONTROL, O_WRONLY);
    if (ctl < 0)
        goto done;
    if (!fstat(ctl, &st) && S_ISCHR(st.st_mode) && !mix_saved(seed) &&
        write(ctl, seed, 32) == 32)
        status = 0;
    close(ctl);
done:
    rng_wipe(seed, sizeof seed);
    return status;
}
