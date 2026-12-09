/* musl time fixes carried by this fork (patches/musl-1.2.6/):
 *   upstream-pending-07  ualarm passed values over one second to setitimer
 *                        unnormalised: EINVAL, no timer, garbage result
 *   upstream-pending-11  a POSIX TZ rule with an out-of-range month indexed
 *                        past a table (out-of-bounds read, crash); such a TZ
 *                        is now ignored in favour of UTC
 * The out-of-bounds TZ case comes last: before the fix it crashes. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

static int bad;

static void fail(const char *what)
{
	printf("c time: FAIL %s\n", what);
	bad = 1;
}

/* 2026-07-01 12:00:00 UTC: summer time under the US rules */
static const time_t july = 1782907200;

static void tz_case(const char *tz, long want_off, int want_dst, const char *what)
{
	struct tm tm;

	setenv("TZ", tz, 1);
	tzset();
	if (!localtime_r(&july, &tm) || tm.tm_gmtoff != want_off || tm.tm_isdst != want_dst) {
		printf("c time: FAIL %s (off=%ld dst=%d)\n", what, tm.tm_gmtoff, tm.tm_isdst);
		bad = 1;
	}
}

int main(void)
{
	unsigned left;

	setvbuf(stdout, 0, _IONBF, 0);

	ualarm(2500000, 0);
	left = ualarm(0, 0);    /* cancels it; returns what was left */
	if (left <= 2000000 || left > 2500000) fail("ualarm over one second");

	tz_case("EST5EDT,M3.2.0,M11.1.0", -4 * 3600, 1, "valid M rule");
	tz_case("EST5EDT,J60,J300", -4 * 3600, 1, "valid J rule");
	tz_case("EST5EDT,M3.2.0,M13.1.0", 0, 0, "month 13 not ignored");
	tz_case("EST5EDT,M3.6.0,M11.1.0", 0, 0, "week 6 not ignored");
	tz_case("EST5EDT,J0,J300", 0, 0, "J0 not ignored");
	tz_case("EST5EDT,M400000000.1.0,M11.1.0", 0, 0, "huge month not ignored");

	if (!bad)
		puts("c time: ok");
	return bad;
}
