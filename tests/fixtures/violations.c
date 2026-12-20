#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <stdarg.h> // expect 17.1
#include <setjmp.h> // expect 21.4
#include <signal.h> // expect 21.5
#include <tgmath.h> // expect 21.11
#include <fenv.h> // expect 21.12
#define JOIN(a,b) a ## b // expect 20.10
#undef JOIN // expect 20.5
#if NOT_DEFINED_FOR_TEST // expect 20.9
#endif
inline int square(int n) { return n * n; } // expect 8.10
int old_style(); // expect 8.2
extern int vector[]; // expect 8.11
union Data { signed int flag:1; }; // expect 19.2 6.2 6.3
struct Packet { int size; char data[]; }; // expect 18.7
int ***deep; // expect 18.5
void loop(void) { loop(); } // expect 17.2
int result(int n) { if (n > 0) { return 1; } } // expect 17.4 15.5
void test(int n, int *restrict p, int a[5]) { // expect 8.14
    int items[n]; // expect 18.8
    unsigned u = 0xffffffff; // expect 7.2
    long l = 10l; // expect 7.3
    int x = 071; // expect 7.1
    int len = sizeof(a); // expect 12.5
    len = sizeof(x++); // expect 13.6
    n++; // expect 17.8
    p += 1; // expect 18.4 17.8
    x = (x, 1); // expect 12.3
    if ((x = 1) != 0) { x = 2; } // expect 13.4
    if (p) { x = 0; } // expect 11.11
    if (n) x++; // expect 14.4 15.6
    if (n == 1) {} else if (n == 2) {} // expect 15.7
again:
    if (n < 0) { goto again; } // expect 15.1 15.2
    switch (x) { case 1: break; } // expect 16.4 16.6
    switch (x) { case 1: break; default: break; case 2: break; } // expect 16.5
    switch (n == 0) { case 0: break; default: break; } // expect 16.7
    int *ptr = malloc(sizeof(int)); // expect 21.3 11.5
    free(ptr); // expect 21.3
    printf("ok"); // expect 21.6 17.7
    (void)atoi("0"); // expect 21.7
    (void)rand(); // expect 21.24
    (void)system("test"); // expect 21.21
    (void)time(NULL); // expect 21.10
    qsort(a, 5, sizeof(int), NULL); // expect 21.9
    exit(0); // expect 21.8
}
int uninit(void) { int x; return x; } // expect 9.1
int *stack_address(void) { int x = 0; return &x; } // expect 18.6
int *zero = 0; // expect 11.9
int *drop(const int *p) { return (int *)p; } // expect 11.8
void fall(int x) {
    switch (x) {
        case 1: (void)result(1);
        case 2: break; // expect 16.3
        default: break;
    }
}
