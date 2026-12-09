#define _LARGEFILE_SOURCE 1
#define _LARGEFILE64_SOURCE 1
#include <stdio.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static int bounded(const char *mode)
{
    char data[8] = "abcd";
    FILE *fp = fmemopen(data, sizeof(data), mode);
    int failures = 0;
    fpos_t past = 9;
    fpos64_t negative = -1;
    if (!fp || fseek(fp, 2, SEEK_SET)) return 1;
    failures += fseek(fp, 9, SEEK_SET) == 0 || ftell(fp) != 2;
    failures += fseeko(fp, -3, SEEK_CUR) == 0 || ftell(fp) != 2;
    failures += fseeko64(fp, 0x100000002LL, SEEK_SET) == 0 || ftell(fp) != 2;
    failures += fseeko64(fp, LLONG_MAX, SEEK_CUR) == 0 || ftell(fp) != 2;
    failures += fsetpos(fp, &past) == 0 || ftell(fp) != 2;
    failures += fsetpos64(fp, &negative) == 0 || ftell(fp) != 2;
    failures += fseek(fp, 9, SEEK_END) == 0 || ftell(fp) != 2;
    failures += fseeko64(fp, sizeof(data), SEEK_SET) || ftell(fp) != sizeof(data);
    failures += fseeko(fp, 0, SEEK_END) != 0;
    long expected = mode[0] == 'r' ? 8 : mode[0] == 'a' ? 4 : 0;
    failures += ftell(fp) != expected;
    failures += fclose(fp) != 0;
    printf("fixed %s: %d failures\n", mode, failures);
    return failures;
}

int main(void)
{
    int bad = bounded("r") + bounded("w+") + bounded("a+");
    char *data = NULL;
    size_t size = 0;
    FILE *fp = open_memstream(&data, &size);
    if (!fp || fseeko(fp, 12, SEEK_SET) || fputc('x', fp) == EOF ||
        fclose(fp) || size != 13 || data[12] != 'x') return 1;
    free(data);
    fp = tmpfile64();
    if (!fp || fseeko64(fp, 0x100000002LL, SEEK_SET) ||
        ftello64(fp) != 0x100000002LL || fclose(fp)) return 1;
    return bad != 0;
}
