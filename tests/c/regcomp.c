/* musl regcomp fix carried by this fork (patches/musl-1.2.6/):
 *   upstream-pending-08  tre_parse did not check two AST allocations, so an
 *                        allocation failure inside regcomp crashed it
 *                        (NULL dereference) instead of REG_ESPACE
 * regcomp.flags wraps malloc/calloc/realloc; each child fails the n-th
 * allocation regcomp makes and must come back with an error, not a signal. */
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

void *__real_malloc(size_t);
void *__real_calloc(size_t, size_t);
void *__real_realloc(void *, size_t);

static int fail_at = -1, count;

static int hit(void)
{
	return fail_at >= 0 && ++count == fail_at;
}

void *__wrap_malloc(size_t n) { return hit() ? 0 : __real_malloc(n); }
void *__wrap_calloc(size_t a, size_t b) { return hit() ? 0 : __real_calloc(a, b); }
void *__wrap_realloc(void *p, size_t n) { return hit() ? 0 : __real_realloc(p, n); }

/* From the report (musl list 2026/11/29/5): a random-generated ERE that
 * compiles, and its delta-debugged reduction, which glibc rejects with
 * REG_EBRACE but which reaches the unchecked allocation first.  Which
 * allocation that is depends on pointer size (tre allocates nodes from
 * blocks): the first two crash 64-bit targets, the "a*" variant also armhf. */
static const char *const pats[] = {
	"([a-c]?\\.(.{3,4}(a*\xc3\xa9(b?)(.+[^a]?b+1)+)([a-c]b)+x?)(((\\6b){2,11} *)){1,56})+",
	"]?4}(a*\xc3\xa9(b?.+1,56})+",
	"a*([a-c]?\\.(.{3,4}(a*\xc3\xa9(b?)(.+[^a]?b+1)+)([a-c]b)+x?)(((\\6b){2,11} *)){1,56})+",
};

int main(void)
{
	int i, n, st, crashes = 0;
	regex_t re;

	setvbuf(stdout, 0, _IONBF, 0);

	for (i = 0; i < 3; i += 2) {
		if (regcomp(&re, pats[i], REG_EXTENDED)) {
			printf("c regcomp: FAIL pattern %d does not compile\n", i);
			return 1;
		}
		regfree(&re);
	}

	for (i = 0; i < 3; i++)
	for (n = 1; n <= 60; n++) {
		pid_t pid = fork();
		if (pid < 0) return 2;
		if (!pid) {
			fail_at = n;
			count = 0;
			_exit(regcomp(&re, pats[i], REG_EXTENDED) ? 1 : 0);
		}
		if (waitpid(pid, &st, 0) != pid) return 2;
		if (WIFSIGNALED(st)) {
			printf("c regcomp: FAIL pattern %d: signal %d when allocation %d fails\n",
			       i, WTERMSIG(st), n);
			crashes++;
		}
	}
	if (!crashes)
		puts("c regcomp: ok");
	return crashes != 0;
}
