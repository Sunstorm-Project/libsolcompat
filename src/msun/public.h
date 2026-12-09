/* Keep libm consumers' existing public ABI while hiding private msun kernels. */
#pragma GCC visibility push(default)
#include <math.h>
#pragma GCC visibility pop
