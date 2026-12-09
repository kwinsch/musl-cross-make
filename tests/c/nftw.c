/* musl nftw fix carried by this fork (patches/musl-1.2.6/):
 *   upstream-pending-10  the directory fd opened before calling fn leaked
 *                        when fn stopped the walk in preorder, and when a
 *                        followed symlink led back to a directory already
 *                        on the path; repeated calls ran into EMFILE */
#define _XOPEN_SOURCE 700
#include <fcntl.h>
#include <ftw.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int stop(const char *p, const struct stat *s, int t, struct FTW *f)
{
	(void)p, (void)s, (void)t, (void)f;
	return 1;
}

static int walk(const char *p, const struct stat *s, int t, struct FTW *f)
{
	(void)p, (void)s, (void)t, (void)f;
	return 0;
}

/* count, not the lowest free fd: at a cycle the leaked descriptor is
 * the inner one, while the outer one below it is closed normally */
static int open_fds(void)
{
	int fd, n = 0;
	for (fd = 0; fd < 1024; fd++)
		n += fcntl(fd, F_GETFD) != -1;
	return n;
}

int main(void)
{
	const char *tmp = getenv("TMPDIR");
	char dir[PATH_MAX - 8], loop[PATH_MAX];
	int i, before, bad = 0;

	setvbuf(stdout, 0, _IONBF, 0);

	snprintf(dir, sizeof dir, "%s/mcm-nftw-XXXXXX", tmp && *tmp ? tmp : "/tmp");
	if (!mkdtemp(dir)) return 2;
	snprintf(loop, sizeof loop, "%s/loop", dir);
	if (symlink(".", loop)) { rmdir(dir); return 2; }

	before = open_fds();
	for (i = 0; i < 20; i++) nftw(dir, stop, 16, FTW_PHYS);
	if (open_fds() != before) {
		puts("c nftw: FAIL fd leaked when fn stops at a directory");
		bad = 1;
	}
	before = open_fds();
	for (i = 0; i < 20; i++) nftw(dir, walk, 16, 0);
	if (open_fds() != before) {
		puts("c nftw: FAIL fd leaked at a symlink cycle");
		bad = 1;
	}

	unlink(loop);
	rmdir(dir);
	if (!bad)
		puts("c nftw: ok");
	return bad;
}
