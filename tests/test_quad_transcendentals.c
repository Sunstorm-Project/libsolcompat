/* Inputs are exact C constants. Expected results were independently computed
 * with MPFR at 113-bit precision, with rounding to nearest, ties to even. */
#include <float.h>
#include <math.h>
#include <stdio.h>

static unsigned failures;
static void verify(const char *name, long double result, long double reference)
{
    /* Allow two representable steps on either side of the rounded value. */
    long double lower = nextafterl(nextafterl(reference, -HUGE_VALL), -HUGE_VALL);
    long double upper = nextafterl(nextafterl(reference, HUGE_VALL), HUGE_VALL);
    if (!(result >= lower && result <= upper)) {
        printf("FAILED %s got %La expected %La\n", name, result, reference);
        ++failures;
    }
}

int main(void)
{
    verify("sinl(0.5L)", sinl(0.5L), 0x7.abba1d12c17bfa1d92f0d93f60e0p-4L);
    verify("sinl(0x1p2000L)", sinl(0x1p2000L), -0x3.0b9c461dc881369f424675e66c20p-4L);
    verify("cosl(0.75L)", cosl(0.75L), 0xb.b4ff632a908f73ec151839cb9d98p-4L);
    verify("cosl(0x1p2000L)", cosl(0x1p2000L), -0xf.b51f46ecee46914b75de81636a78p-4L);
    verify("tanl(0.75L)", tanl(0.75L), 0xe.e7d1b0887775f06184cd76c016f0p-4L);
    verify("tanl(0x1p2000L)", tanl(0x1p2000L), 0x3.1a20aef246a526d5f297895cd2d6p-4L);
    verify("asinl(0.75L)", asinl(0.75L), 0xd.91a98ae3406e040ac1ed9b06af10p-4L);
    verify("acosl(0.75L)", acosl(0.75L), 0xb.9051c960ecaa428dd6deb6696c70p-4L);
    verify("atanl(3.0L)", atanl(3.0L), 0x1.3fc176b7a855ffd77cb88581def9p0L);
    verify("atan2l(0x1p2000L, 0x1p2001L)", atan2l(0x1p2000L, 0x1p2001L), 0x7.6b19c1586ed3da2b7f222f65e1d4p-4L);
    verify("sinhl(0.75L)", sinhl(0.75L), 0xd.283596e9e347f2ee3cf47bf04b00p-4L);
    verify("sinhl(800.0L)", sinhl(800.0L), 0x2.3a7ae6c7fdcca484a657a7cc1346p1152L);
    verify("coshl(0.75L)", coshl(0.75L), 0x1.4b705d1e5d6a787aa2de94beca32p0L);
    verify("coshl(800.0L)", coshl(800.0L), 0x2.3a7ae6c7fdcca484a657a7cc1346p1152L);
    verify("tanhl(1.25L)", tanhl(1.25L), 0xd.9291ddb596f713b6dd4e6b8059e8p-4L);
    verify("asinhl(2.0L)", asinhl(2.0L), 0x1.719218313d0872f8e831837f0e95p0L);
    verify("asinhl(0x1p2000L)", asinhl(0x1p2000L), 0x5.6afccd580ef6b607c50ccec736e0p8L);
    verify("acoshl(2.0L)", acoshl(2.0L), 0x1.51242719804349be684bd0188d53p0L);
    verify("acoshl(0x1p2000L)", acoshl(0x1p2000L), 0x5.6afccd580ef6b607c50ccec736e0p8L);
    verify("atanhl(0.75L)", atanhl(0.75L), 0xf.913957192d2baa37b4a4b67930e0p-4L);
    verify("expl(0.75L)", expl(0.75L), 0x2.1df3b68cfb9ef7a986addc7dcee2p0L);
    verify("expl(800.0L)", expl(800.0L), 0x4.74f5cd8ffb9949094caf4f98268cp1152L);
    verify("exp2l(0.75L)", exp2l(0.75L), 0x1.ae89f995ad3ad5e8734d1773205ap0L);
    verify("exp2l(1500.0L)", exp2l(1500.0L), 0x1.0000000000000000000000000000p1500L);
    verify("expm1l(0x1p-1600L)", expm1l(0x1p-1600L), 0x1.0000000000000000000000000000p-1600L);
    verify("expm1l(0.75L)", expm1l(0.75L), 0x1.1df3b68cfb9ef7a986addc7dcee2p0L);
    verify("logl(3.0L)", logl(3.0L), 0x1.193ea7aad030a976a4198d55053bp0L);
    verify("logl(0x1p2000L)", logl(0x1p2000L), 0x5.6a4b5b401724e68e1942eb139edcp8L);
    verify("log10l(3.0L)", log10l(3.0L), 0x7.a249e593f57f4230c0d0ea086890p-4L);
    verify("log10l(0x1p2000L)", log10l(0x1p2000L), 0x2.5a0f5b9777a45f2bf0b086480cdep8L);
    verify("log2l(3.0L)", log2l(3.0L), 0x1.95c01a39fbd6879fa00b120a068cp0L);
    verify("log2l(0x1p-2000L)", log2l(0x1p-2000L), -0x7.d000000000000000000000000000p8L);
    verify("log1pl(0x1p-1600L)", log1pl(0x1p-1600L), 0x1.0000000000000000000000000000p-1600L);
    verify("log1pl(0.75L)", log1pl(0.75L), 0x8.f42faf3820681ef62cd2f9f1e360p-4L);
    verify("log1pl(0x1.39ba5a3c14378e8d29ce4665fa7ep-113L)", log1pl(0x1.39ba5a3c14378e8d29ce4665fa7ep-113L), 0x9.cdd2d1e0a1bc74694e72332fd3f0p-116L);
    verify("log1pl(-0x1.23456789abcdef1234p-46L)", log1pl(-0x1.23456789abcdef1234p-46L), -0x4.8d159e26af42177fb19fb5865274p-48L);
    verify("cbrtl(3.0L)", cbrtl(3.0L), 0x1.7137449123ef65cdde7f16c56e32p0L);
    verify("cbrtl(0x1p3000L)", cbrtl(0x1p3000L), 0x1.0000000000000000000000000000p1000L);
    verify("powl(1.25L, 31.5L)", powl(1.25L, 31.5L), 0x4.68ed032c6d147fa03a5dcc0b430cp8L);
    verify("powl(0x1p2000L, 0.5L)", powl(0x1p2000L, 0.5L), 0x1.0000000000000000000000000000p1000L);
    verify("hypotl(0x1p2000L, 0x1p2001L)", hypotl(0x1p2000L, 0x1p2001L), 0x2.3c6ef372fe94f82be73980c0b9dcp2000L);
    verify("hypotl(0x1p-2000L, 0x1p-2001L)", hypotl(0x1p-2000L, 0x1p-2001L), 0x1.1e3779b97f4a7c15f39cc0605ceep-2000L);
    verify("erfl(1.25L)", erfl(1.25L), 0xe.c432ecc55f00406276a08d164e30p-4L);
    verify("erfl(0x1.6b1a6551aa5f953c99130ebbab1cp-41L)", erfl(0x1.6b1a6551aa5f953c99130ebbab1cp-41L), 0xc.cdbe6df27870610936f7bc455960p-44L);
    verify("erfcl(1.25L)", erfcl(1.25L), 0x1.3bcd133aa0ffbf9d895f72e9b1d3p-4L);
    verify("erfcl(30.0L)", erfcl(30.0L), 0xe.54a046e0a5144457b8e8a1f389a8p-1308L);
    verify("erfcl(0x1.23456789abcdefp-40L)", erfcl(0x1.23456789abcdefp-40L), 0xf.ffffffffeb755f377480159d5f58p-4L);
    verify("erfcl(-0x1.23456789abcdefp-80L)", erfcl(-0x1.23456789abcdefp-80L), 0x1.0000000000000000000148aa0c89p0L);
    verify("lgammal(2.75L)", lgammal(2.75L), 0x7.9a7ab1cfaac13bea0934141a0040p-4L);
    verify("tgammal(0.75L)", tgammal(0.75L), 0x1.39b4e8b50f62c027af524acd318cp0L);
    verify("tgammal(170.5L)", tgammal(170.5L), 0xc.ac4fc248b3d3d3e98486b13553b0p1012L);
    verify("tgammal(190.0L)", tgammal(190.0L), 0x3.40e0b02ea7b5fcfcad0b84dca93ep1160L);
    return failures != 0;
}
