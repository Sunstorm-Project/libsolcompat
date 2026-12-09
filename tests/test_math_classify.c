#include <float.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    volatile float subnormal = 0x1p-149f;
    volatile float small = FLT_MIN;
    int calls = 0;
    if (isnormal(subnormal) || !isnormal((double)subnormal) ||
        !isnormal(small) || !signbit(-0.0L) || isnan(0) ||
        !isfinite(++calls) || calls != 1)
        return 1;
    volatile long double huge = 0x1p2000L, tiny = 0x1p-16494L;
    volatile long double value[] = {huge, tiny};
    int index = 0;
    if (fpclassify(huge) != FP_NORMAL || fpclassify(tiny) != FP_SUBNORMAL ||
        fpclassify(-0.0L) != FP_ZERO || fpclassify(value[index++]) != FP_NORMAL || index != 1)
        return 2;
    puts("PASS float, double and binary128 classification, signed zero and single evaluation");
    return 0;
}
