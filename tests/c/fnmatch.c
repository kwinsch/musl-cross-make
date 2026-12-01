/* musl fnmatch fixes carried since r6 (patches/musl-1.2.6/upstream-47..49):
 * a bracket range with a multibyte end point was mis-parsed, a reversed
 * range [z-a] matched 'z', and an invalid byte right after the last matched
 * character was taken for end-of-string (a false match, e.g. for allowlist
 * patterns). Multibyte decoding needs a UTF-8 LC_CTYPE. */
#include <fnmatch.h>
#include <locale.h>
#include <stdio.h>

static const struct { const char *pat, *str; int want; } cases[] = {
	{ "[a-c]",                "b",            0 },
	{ "[\xc3\xa0-\xc3\xbf]",  "\xc3\xa9",     0 },           /* é in à-ÿ */
	{ "[z-a]",                "z",            FNM_NOMATCH }, /* 48 */
	/* 47: parsing resumed inside the multibyte end point, so whatever
	 * followed the range (or the negation) was never considered */
	{ "[\xc3\xa0-\xc3\xbf" "b]", "b",         0 },
	{ "[!\xc3\xa0-\xc3\xbf]", "b",            0 },
	{ "a",                    "a\xff",        FNM_NOMATCH }, /* 49 */
	{ "*a",                   "xa\x80",       FNM_NOMATCH }, /* 49, tail */
	{ "*a",                   "xa",           0 },
};

int main(void)
{
	unsigned i, bad = 0;

	if (!setlocale(LC_CTYPE, "C.UTF-8")) {
		puts("c fnmatch: FAIL (no C.UTF-8)");
		return 1;
	}
	for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
		int r = fnmatch(cases[i].pat, cases[i].str, 0);
		if (r != cases[i].want) {
			printf("c fnmatch: FAIL case %u (got %d)\n", i, r);
			bad = 1;
		}
	}
	if (!bad)
		puts("c fnmatch: ok");
	return bad;
}
