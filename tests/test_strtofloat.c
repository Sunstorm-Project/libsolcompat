#include <errno.h>
#include <fenv.h>
#include <float.h>
#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned failed;
#define CHECK(e) do { if (!(e)) { printf("FAILED line %d: %s\n", __LINE__, #e); ++failed; } } while (0)

int main(void)
{
    char *end, text[128];
    const char *empty = "  -nothing";
    const long double values[] = {1.0L + LDBL_EPSILON, LDBL_MAX, LDBL_MIN,
        0x1p-16494L, 0x1.0123456789abcdef0123456789abp4000L};
    const long double up = 1.0L + LDBL_EPSILON;
    size_t i;
    CHECK(fesetround(FE_TONEAREST) == 0);
    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        CHECK(snprintf(text, sizeof(text), "%.36Lg", values[i]) > 0);
        CHECK(strtold(text, &end) == values[i] && *end == 0);
        CHECK(snprintf(text, sizeof(text), "%La", values[i]) > 0);
        CHECK(strtold(text, &end) == values[i] && *end == 0);
    }
    CHECK(strtof("1.000000059604644775390625000000001", NULL) == 0x1.000002p0f);
    CHECK(strtof("0x1.00000100000000000001p0", NULL) == 0x1.000002p0f);
    CHECK(strtold("0x1.00000000000000000000000000008p0", NULL) == 1.0L);
    CHECK(strtold("0x1.00000000000000000000000000008001p0", NULL) == up);
    CHECK(strtold("0x1.00000000000000000000000000001p0", NULL) == 1.0L);
    CHECK(strtold("0x1p+", &end) == 1.0L && !strcmp(end, "p+"));
    CHECK(strtold("0x.z", &end) == 0.0L && !strcmp(end, "x.z"));
    CHECK(strtold(" -12e-X", &end) == -12.0L && !strcmp(end, "e-X"));
    CHECK(strtold(empty, &end) == 0.0L && end == empty);
    CHECK(strtold("INFinity!", &end) == HUGE_VALL && *end == '!');
    CHECK(__builtin_isnan(strtold("-nan(tag)z", &end)) && *end == 'z');
    CHECK(__builtin_signbit(strtold("-0.00", NULL)));
    errno = 0;
    CHECK(__builtin_isinf(strtof("1e100", NULL)) && errno == ERANGE);
    errno = 0;
    CHECK(strtof("1e-100", NULL) == 0.0f && errno == ERANGE);
    errno = 0;
    CHECK(__builtin_isinf(strtold("0x1p16384", NULL)) && errno == ERANGE);
    CHECK(fesetround(FE_UPWARD) == 0);
    CHECK(strtold("1.000000000000000000000000000000000001", NULL) == up);
    CHECK(__builtin_signbit(strtof("-1e-47", NULL)));
    CHECK(__builtin_signbit(strtold("-1e-4967", NULL)));
    CHECK(fesetround(FE_DOWNWARD) == 0);
    CHECK(!__builtin_signbit(strtof("1e-47", NULL)));
    CHECK(!__builtin_signbit(strtold("1e-4967", NULL)));
    CHECK(strtold("-1.000000000000000000000000000000000001", NULL) == -up);
    CHECK(fesetround(FE_TONEAREST) == 0);
    if (setlocale(LC_NUMERIC, "de")) {
        CHECK(strtold("12,75!", &end) == 12.75L && *end == '!');
        CHECK(strtold("0x1,8p1!", &end) == 3.0L && *end == '!');
        CHECK(strtold("12.75", &end) == 12.0L && *end == '.');
        puts("Exercised German numeric locale");
    }
    return failed != 0;
}
