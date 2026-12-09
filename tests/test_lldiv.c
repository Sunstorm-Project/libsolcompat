#include <stddef.h>
#include <stdlib.h>
#ifdef __cplusplus
#include <cstdlib>
#include <type_traits>
static_assert(std::is_same<std::lldiv_t, ::lldiv_t>::value, "C and C++ division types differ");
#endif

int main(void)
{
    lldiv_t (*volatile divide)(long long, long long) = lldiv;
    long long (*volatile absolute)(long long) = llabs;
    lldiv_t answer = divide(-8589934593LL, 2LL);
    return answer.quot != -4294967296LL || answer.rem != -1 ||
           absolute(answer.quot) != 4294967296LL;
}
