/* Host test: pico_libc.c (functions renamed with my_) against the real library. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

double my_sin(double), my_cos(double), my_exp(double), my_sqrt(double);
int my_atoi(const char *);

static int check(const char *name, double (*mine)(double),
                 double (*real)(double), double low, double high)
{
    double worst = 0, at = 0;
    int i;
    for (i = 0; i <= 100000; i++) {
        double x = low + (high - low) * i / 100000;
        double a = mine(x), b = real(x);
        double error = fabs(a - b) / (fabs(b) > 1 ? fabs(b) : 1);
        if (!(error <= worst)) { worst = error; at = x; }
    }
    printf("%s %-4s worst error %g at x=%g\n",
           worst < 1e-12 ? "PASS" : "FAIL", name, worst, at);
    return !(worst < 1e-12);
}

int main(void)
{
    int failures = 0;
    failures += check("sin", my_sin, sin, -1000, 1000);
    failures += check("cos", my_cos, cos, -1000, 1000);
    failures += check("exp", my_exp, exp, -50, 50);
    failures += check("sqrt", my_sqrt, sqrt, 0, 1e9);
    if (my_atoi(" -123x") != -123 || my_atoi("45") != 45) {
        puts("FAIL atoi");
        failures++;
    }
    return failures;
}
