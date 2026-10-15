#ifndef MINUNIT_H
#define MINUNIT_H
/* Mini framework de testes (sem dependências). Troca por Unity é simples se for preciso. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int mu_fail = 0;
static int mu_checks = 0;

#define CHECK(cond) do { mu_checks++; if (!(cond)) { mu_fail++; \
    printf("  FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); mu_checks++; \
    if (_a != _b) { mu_fail++; printf("  FALHOU %s:%d: %s == %s (%lld != %lld)\n", \
    __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)
#define CHECK_NEAR(a, b, tol) do { double _a = (double)(a), _b = (double)(b); mu_checks++; \
    if (fabs(_a - _b) > (tol)) { mu_fail++; printf("  FALHOU %s:%d: %s ~ %s (%g vs %g)\n", \
    __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)
#define RUN(fn) do { printf("- %s\n", #fn); fn(); } while (0)
#define MU_DONE() do { printf("%d verificacoes, %d falhas\n", mu_checks, mu_fail); \
    return mu_fail ? EXIT_FAILURE : EXIT_SUCCESS; } while (0)
#endif
