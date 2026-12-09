/* musl stdio fixes carried by this fork (patches/musl-1.2.6/):
 *   upstream-pending-06  getdelim compared the byte from its getc path as
 *                        plain char, so a delimiter >= 0x80 never matched
 *                        there (signed-char archs: x86_64 of ours)
 *   upstream-pending-05  fmemopen(buf, 0, "w+") wrote its initial null one
 *                        byte past the zero-size buffer
 * The fmemopen case comes last: before the fix it writes into .rodata and
 * the process dies. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int bad;

static void fail(const char *what)
{
	printf("c stdio: FAIL %s\n", what);
	bad = 1;
}

/* in .rodata: a write through it faults */
static const char ro[1] = "";

int main(void)
{
	static const char data[] = "abc\xc8" "def\xc8";
	char *s = 0;
	size_t n = 0;
	ssize_t r;
	int p[2];
	FILE *f;

	setvbuf(stdout, 0, _IONBF, 0);

	/* unbuffered: every byte goes through getdelim's getc path */
	if (pipe(p) || write(p[1], data, sizeof data - 1) != sizeof data - 1)
		return 2;
	close(p[1]);
	if (!(f = fdopen(p[0], "r")) || setvbuf(f, 0, _IONBF, 0))
		return 2;
	r = getdelim(&s, &n, 0xc8, f);
	if (r != 4 || memcmp(s, "abc\xc8", 4)) fail("getdelim high-bit delimiter");
	r = getdelim(&s, &n, 0xc8, f);
	if (r != 4 || memcmp(s, "def\xc8", 4)) fail("getdelim second record");
	free(s);
	fclose(f);

	f = fmemopen((void *)ro, 0, "w+");
	if (f) fclose(f);

	if (!bad)
		puts("c stdio: ok");
	return bad;
}
