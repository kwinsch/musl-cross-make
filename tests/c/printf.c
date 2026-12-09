/* musl printf/wprintf fixes carried by this fork (patches/musl-1.2.6/):
 *   upstream-41           INT_MIN from a '*' field width is EOVERFLOW
 *   upstream-pending-01   wprintf_core read nl_arg[] on its first pass, so a
 *                         positional '*N$' width failed with EOVERFLOW
 *                         whenever the stack held INT_MIN there (our
 *                         regression from upstream-41, shipped in r5/r6)
 *   upstream-pending-02   wprintf %p failed (EINVAL/EOVERFLOW, no output)
 *   upstream-pending-03   a positional precision '.*N$' as the only numbered
 *                         reference (e.g. with %m) read nl_arg[] unfilled
 *   upstream-pending-04   fmt_fp: huge precision overflowed int: SIGSEGV for
 *                         %e/%g of values below 1, wrong %g results, and zero
 *                         padding silently dropped near INT_MAX
 * dirty() fills the stack the printf frames reuse with INT_MIN, which makes
 * reads of uninitialised nl_arg[] deterministic (and fatal for the width).
 * The fmt_fp cases come last: before the fix they crash the process. */
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

static int bad;

static void fail(const char *what)
{
	printf("c printf: FAIL %s\n", what);
	bad = 1;
}

__attribute__((noinline)) static void dirty(void)
{
	int a[8192];
	for (int i = 0; i < 8192; i++) a[i] = INT_MIN;
	__asm__ volatile ("" : : "r"(a) : "memory");
}

/* Formats the compiler must not check: some are invalid on purpose. */
static const char *volatile f_minw = "%*d", *volatile f_gap = "%.*2$m",
	*volatile f_posprec = "[%.*1$m]";
static const wchar_t *volatile wf_posprec = L"[%.*1$m]";

/* Not format-checked by the compiler, unlike snprintf with a literal. */
static int sn(char *b, size_t n, const char *fmt, ...)
{
	va_list ap;
	int r;
	va_start(ap, fmt);
	r = vsnprintf(b, n, fmt, ap);
	va_end(ap);
	return r;
}

static int wide_is(const wchar_t *w, const char *s)
{
	while (*s && *w == (unsigned char)*s) w++, s++;
	return !*s && !*w;
}

int main(void)
{
	char b[64], ref[64];
	wchar_t w[64];
	int r;

	/* unbuffered: the FAIL lines must survive a crash in a later case */
	setvbuf(stdout, 0, _IONBF, 0);

	/* upstream-41 */
	errno = 0;
	if (snprintf(b, sizeof b, f_minw, INT_MIN, 1) != -1 || errno != EOVERFLOW)
		fail("narrow INT_MIN width");
	errno = 0;
	if (swprintf(w, 64, L"%*d", INT_MIN, 1) != -1 || errno != EOVERFLOW)
		fail("wide INT_MIN width");

	/* upstream-pending-01 */
	dirty();
	r = swprintf(w, 64, L"[%2$*1$d]", 6, 42);
	if (r != 8 || !wide_is(w, "[    42]")) fail("wide positional width");
	dirty();
	r = swprintf(w, 64, L"[%2$.*1$d]", 4, 42);
	if (r != 6 || !wide_is(w, "[0042]")) fail("wide positional precision");
	dirty();
	r = snprintf(b, sizeof b, "[%2$*1$d]", 6, 42);
	if (r != 8 || strcmp(b, "[    42]")) fail("narrow positional width");

	/* upstream-pending-02 */
	snprintf(ref, sizeof ref, "[%-12p]", (void *)0x1234);
	r = swprintf(w, 64, L"[%-12p]", (void *)0x1234);
	if (r != (int)strlen(ref) || !wide_is(w, ref)) fail("wide %p");

	/* upstream-pending-03 */
	snprintf(ref, sizeof ref, "[%.3s]", strerror(ENOENT));
	dirty();
	errno = ENOENT;
	r = snprintf(b, sizeof b, f_posprec, 3);
	if (r != (int)strlen(ref) || strcmp(b, ref)) fail("narrow positional precision %m");
	dirty();
	errno = ENOENT;
	r = swprintf(w, 64, wf_posprec, 3);
	if (r != (int)strlen(ref) || !wide_is(w, ref)) fail("wide positional precision %m");
	errno = 0;
	if (snprintf(b, sizeof b, f_gap, 0, 3) != -1 || errno != EINVAL)
		fail("positional precision gap not EINVAL");

	/* upstream-pending-04 */
	if (sn(0, 0, "%.*g", INT_MAX, 0.0005) != sn(0, 0, "%.800g", 0.0005))
		fail("%.*g INT_MAX 0.0005");
	if (sn(0, 0, "%.*g", INT_MAX, 5e-324) != sn(0, 0, "%.800g", 5e-324))
		fail("%.*g INT_MAX 5e-324");
	if (sn(0, 0, "%.*Lg", INT_MAX, 1e-4000L) != sn(0, 0, "%.20000Lg", 1e-4000L))
		fail("%.*Lg INT_MAX 1e-4000L");
	errno = 0;
	if (sn(0, 0, "%#.*g", INT_MAX, 0.0005) != -1 || errno != EOVERFLOW)
		fail("%#.*g INT_MAX 0.0005 not EOVERFLOW");
	errno = 0;
	if (sn(0, 0, "%.*e", INT_MAX, 0.5) != -1 || errno != EOVERFLOW)
		fail("%.*e INT_MAX 0.5 not EOVERFLOW");
	/* largest precisions whose output still fits INT_MAX: the zero
	 * padding used to be computed as p+9 / p+18 and overflowed */
	r = sn(b, 16, "%.*f", INT_MAX - 2, 0.0);
	if (r != INT_MAX || strcmp(b, "0.0000000000000")) fail("%.*f zero padding near INT_MAX");
	r = sn(b, 16, "%.*e", INT_MAX - 6, 0.5);
	if (r != INT_MAX || strcmp(b, "5.0000000000000")) fail("%.*e zero padding near INT_MAX");

	if (!bad)
		puts("c printf: ok");
	return bad;
}
