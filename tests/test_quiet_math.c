#include <math.h>
#include <fenv.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ieeefp.h>
#include <sys/wait.h>
#include <unistd.h>

static int failures;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        ++failures;
    }
}

static void rounding(void)
{
    double (*volatile nearest)(double) = nearbyint;
    float (*volatile nearest_f)(float) = nearbyintf;
    const double inputs[] = {0.5, -0.5, 1.5, -1.5, 2.5, -2.5,
                             0x1.fffffffffffffp-2, -0x1p-1074,
                             0x1.fffffffffffffp51, 0x1.0000000000001p52};
    const struct {
        int mode;
        double results[10];
    } cases[] = {
        {FE_TONEAREST,  {0., -0., 2., -2., 2., -2., 0., -0., 0x1p52, 0x1.0000000000001p52}},
        {FE_DOWNWARD,   {0., -1., 1., -2., 2., -3., 0., -1., 0x1p52-1., 0x1.0000000000001p52}},
        {FE_UPWARD,     {1., -0., 2., -1., 3., -2., 1., -0., 0x1p52, 0x1.0000000000001p52}},
        {FE_TOWARDZERO, {0., -0., 1., -1., 2., -2., 0., -0., 0x1p52-1., 0x1.0000000000001p52}}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        check(fesetround(cases[i].mode) == 0, "set rounding");
        feclearexcept(FE_ALL_EXCEPT);
        feraiseexcept(FE_DIVBYZERO);
        for (unsigned j = 0; j < sizeof inputs / sizeof inputs[0]; ++j) {
            double result = nearest(inputs[j]);
            check(!memcmp(&result, &cases[i].results[j], sizeof result), "nearbyint rounding");
        }
        check(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO, "nearbyint flags");
        feclearexcept(FE_ALL_EXCEPT);
        check(nearest_f(2.5f) == cases[i].results[4], "nearbyintf rounding");
        check(!fetestexcept(FE_ALL_EXCEPT), "nearbyintf flags");
    }
}

int main(void)
{
    double (*volatile nearest)(double) = nearbyint;
    double (*volatile make_nan)(const char *) = nan;
    float (*volatile make_nanf)(const char *) = nanf;
    float (*volatile absolute)(float) = fabsf;
    float (*volatile copy_sign)(float,float) = copysignf;
    const uint32_t negative_snan = UINT32_C(0xff812345);
    float signaling, output;
    uint32_t bits;
    fenv_t saved;
    feholdexcept(&saved);
    rounding();
    feclearexcept(FE_ALL_EXCEPT);
    check(isnan(make_nan("")) && isnan(make_nanf("")), "quiet NaN constructors");
    check(!fetestexcept(FE_ALL_EXCEPT), "NaN construction flags");
    uint64_t snan_bits = UINT64_C(0x7ff0000000000001);
    double snan;
    memcpy(&snan, &snan_bits, sizeof snan);
    feclearexcept(FE_ALL_EXCEPT);
    double quieted = nearest(snan);
    uint64_t quiet_bits;
    memcpy(&quiet_bits, &quieted, sizeof quiet_bits);
    check((quiet_bits & UINT64_C(0x7ff8000000000000)) == UINT64_C(0x7ff8000000000000)
          && fetestexcept(FE_ALL_EXCEPT) == FE_INVALID, "nearbyint signaling NaN");
    memcpy(&signaling, &negative_snan, sizeof signaling);
    feclearexcept(FE_ALL_EXCEPT);
    check(solcompat_fpclassify_f(signaling) == FP_NAN, "classify signaling NaN");
    check(!fetestexcept(FE_ALL_EXCEPT), "classification flags");
    output = absolute(signaling);
    memcpy(&bits, &output, sizeof bits);
    check(bits == (negative_snan & UINT32_C(0x7fffffff)), "fabsf preserves payload");
    output = copy_sign(signaling, 1.f);
    memcpy(&bits, &output, sizeof bits);
    check(bits == (negative_snan & UINT32_C(0x7fffffff)), "copysignf preserves payload");
    check(!fetestexcept(FE_ALL_EXCEPT), "sign operation flags");
    pid_t child = fork();
    if (child == 0) {
        feclearexcept(FE_ALL_EXCEPT);
        fesetround(FE_TONEAREST);
        fpsetmask(FE_INEXACT);
        _exit(nearest(1.25) == 1.0 && fpgetmask() == FE_INEXACT ? 0 : 1);
    }
    int status;
    check(child > 0 && waitpid(child, &status, 0) == child &&
          WIFEXITED(status) && WEXITSTATUS(status) == 0, "nearbyint with inexact trap enabled");
    fesetenv(&saved);
    printf("Quiet math failures: %d\n", failures);
    return failures != 0;
}
