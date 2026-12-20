#include <stdbool.h>
#include <stddef.h>
#define SIZE 0x10U
/* goto somewhere; getenv("foo"); union U {}; */
#if 0
void off(void) { goto skip; skip: ; }
#endif
static int value(int n)
{
	return n;
}

static int clean(bool flag, const int *p)
{
	const char *msg = "goto; 007; #undef; if() malloc()";
	int x = 0;
	if (flag) {
		x = value(1);
	} else if (p != NULL) {
		x = *p;
	} else {
		x = 0;
	}
	for (unsigned i = 0U; i < SIZE; ++i) {
		x += 1;
	}
	(void)value(x);
	switch (x) {
	case 1:
		break;
	default:
		break;
	}
	return x;
}

static int *null_ptr(void)
{
	int *p = NULL;
	return p;
}
