#ifdef AUDIT_EXPLICIT_COMPAT
#include <solcompat/random.h>
#else
#include <sys/random.h>
#endif
int main(void) { return getrandom(0, 0, GRND_NONBLOCK) != 0; }
