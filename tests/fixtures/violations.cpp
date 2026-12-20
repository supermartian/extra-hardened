#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <csetjmp> // expect 21.10.2
#include <cstddef>
#include <clocale>
#include <cctype>
#pragma once // expect 19.6.1
#define MAX(a,b) ((a) > (b) ? (a) : (b)) // expect 19.0.2
#define NAME(x) #x // expect 19.3.1 19.0.2
#undef UNDECLARED // expect 19.0.4
#if UNKNOWN_TEST // expect 19.1.3
#endif
enum Level { low, high }; // expect 10.2.2
struct Field { signed int b:1; }; // expect 12.2.1 12.2.3
union Data { int x; }; // expect 12.3.1
extern int list[]; // expect 6.0.2
int ***deep; // expect 11.3.2
struct FieldWrapper { int a; };
struct Error {};
int get();
void call() { call(); } // expect 8.2.10
int missing(int x) { if (x > 0) { return x; } } // expect 9.6.5
void foo(int unused) { // expect 0.2.2
    int x = 010; // expect 5.13.3
    unsigned u = 0xffffffff; // expect 5.13.4
    long l = 2l; // expect 5.13.5
    int y = (int)l; // expect 8.2.2
    int *p = 0; // expect 7.11.1
    auto q = reinterpret_cast<char*>(p); // expect 8.2.5
    const int *cp = p;
    p = const_cast<int *>(cp); // expect 8.2.3
    auto z = +x; // expect 8.3.2
    z = -u; // expect 8.3.1
    x = (x, 1); // expect 8.19.1
    get(); // expect 0.1.2
    if ((x = get()) > 0) { x = 0; } // expect 8.18.2
    if (x > 0) y++; // expect 9.3.1
    if (x > 0) {} else if (y > 0) {} // expect 9.4.1
    switch (x) { case 2: break; } // expect 9.4.2
label:
    if (x < 0) { goto label; } // expect 9.6.1 9.6.3
    auto v = new int{42}; // expect 21.6.1 21.6.2
    delete v; // expect 21.6.1 21.6.2
    try { throw p; } // expect 18.1.1
    catch (Error e) {} // expect 18.3.2
    (void)std::printf("x"); // expect 30.0.1
    (void)std::atoi("2"); // expect 21.2.1
    (void)std::system("test"); // expect 21.2.3
    (void)std::memcpy(&x, &y, sizeof(x)); // expect 24.5.2
    (void)std::isdigit(x); // expect 24.5.1
    (void)std::setlocale(LC_ALL, "C"); // expect 25.5.1
    (void)offsetof(FieldWrapper, a); // expect 21.2.4
    std::abort(); // expect 18.5.2
}
int uninit() { int x; return x; } // expect 11.6.2
int *stack_address() { int x = 0; return &x; } // expect 6.8.2
void extra() {
    static int counter = 0; // expect 6.7.1
    asm("nop"); // expect 10.4.1
    auto p = reinterpret_cast<int *>(1); // expect 8.2.5 8.2.6
    auto n = reinterpret_cast<unsigned long>(p); // expect 8.2.5 8.2.7
}
int &mutable_ref(const int &x) { return const_cast<int &>(x); } // expect 8.2.3
