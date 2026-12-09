#include <fenv.h>
#include <ieeefp.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t expected_code;

static void observe_trap(int sig, siginfo_t *info, void *context)
{
    (void)context;
    _exit(sig == SIGFPE && info->si_code == expected_code ? 0 : 1);
}

static int trap_case(int flag, int code, int update)
{
    pid_t child = fork();
    if (child == 0) {
        struct sigaction action = {0};
        action.sa_sigaction = observe_trap;
        action.sa_flags = SA_SIGINFO;
        sigemptyset(&action.sa_mask);
        if (sigaction(SIGFPE, &action, NULL)) _exit(2);
        expected_code = code;
        fpsetmask(0);
        fpsetsticky(0);
        fpsetmask(flag);
        if (update) {
            fenv_t environment;
            if (feholdexcept(&environment) || fpgetmask() != 0 ||
                feraiseexcept(flag) || fpgetsticky() != flag) _exit(3);
            feupdateenv(&environment);
        } else {
            feraiseexcept(flag);
        }
        _exit(4);
    }
    int status;
    return child < 0 || waitpid(child, &status, 0) != child ||
           !WIFEXITED(status) || WEXITSTATUS(status) != 0;
}

static int masked_cases(void)
{
    fenv_t saved;
    if (feholdexcept(&saved)) return 1;
    int bad = 0;
    for (int bits = 0; bits <= FE_ALL_EXCEPT; ++bits) {
        fexcept_t copy;
        bad |= feclearexcept(FE_ALL_EXCEPT) || feraiseexcept(bits);
        bad |= fpgetsticky() != bits || fetestexcept(FE_ALL_EXCEPT) != bits;
        bad |= fegetexceptflag(&copy, FE_ALL_EXCEPT);
        bad |= feclearexcept(FE_ALL_EXCEPT) || fesetexceptflag(&copy, FE_ALL_EXCEPT);
        bad |= fpgetsticky() != bits;
    }
    for (int mode = 0; mode < 4; ++mode)
        bad |= fesetround(mode) || (int)fpgetround() != mode;
    return fesetenv(&saved) || bad;
}

int main(void)
{
    const int cases[][2] = {{FE_INVALID, FPE_FLTINV}, {FE_DIVBYZERO, FPE_FLTDIV},
                            {FE_OVERFLOW, FPE_FLTOVF}, {FE_UNDERFLOW, FPE_FLTUND},
                            {FE_INEXACT, FPE_FLTRES}};
    int failures = masked_cases();
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        for (int update = 0; update <= 1; ++update) {
            int failed = trap_case(cases[i][0], cases[i][1], update);
            if (failed) printf("Missing or incorrect trap for flag %d, update %d\n",
                               cases[i][0], update);
            failures += failed;
        }
    }
    printf("Floating-point environment: %d failures\n", failures);
    return failures != 0;
}
