# fortify-headers (vendored)

Standalone, libc-agnostic `_FORTIFY_SOURCE` implementation — bare musl ships no
fortify machinery, so `-D_FORTIFY_SOURCE=N` is a no-op without these headers.

- Upstream: https://github.com/jvoisin/fortify-headers
- Version:  3.0.3 (tag 3.0.3 = master 580e027e, 2026-11-10)
- License:  0BSD (see LICENSE; unchanged since 3.0.2)
- Tarball sha256: 1bdbae56fc00bf137c80aeb9043f999d76423accb2a813f80bc2c5ead041df72
  (GitHub tag archive 3.0.3.tar.gz; every file matches the git blob hashes
  of the tagged tree. Alpine aports was still on 3.0.2 on 2026-12-01, so
  there is no second published sum to cross-check against.)

Why 3.0.3: with 3.0.2, `-flto` together with `-fhardened` or
`-D_FORTIFY_SOURCE` failed to link any program that takes the address of a
wrapped function, e.g. C++ `std::to_string` (vsnprintf through a pointer):
"inlining failed in call to 'always_inline' 'vsnprintf': function body can
be overwritten at link time". 3.0.3 calls GCC builtins when they are
enabled and honours `-fno-builtin`; run-caps `fortify-lto` gates it.

Local modifications (the tree under `include/` is 3.0.3 PLUS these; each is
kept as a diff in `patches/` for upstreaming and re-application on update):

- `patches/0001-sprintf-vsprintf-bos0.diff` — sprintf/vsprintf sized by the
  maximum object size; fixes a level-2 false positive and an unchecked
  overflow at exactly 0 bytes remaining (2026-09-24, r5; rebased onto
  3.0.3 for r6 — upstream still uses `__bos(s, 2)` there).

Vendored (header-only, ~10 files) rather than downloaded: keeps the build
offline/reproducible and avoids GitHub tag-tarball naming that doesn't fit the
top-level Makefile's download rules. To update: drop a new `include/` here,
re-apply `patches/*.diff` (drop the ones upstream merged), bump the version
+ hash, and re-verify against upstream.

Wired in by `patches/gcc-16.2.0/0014-add-fortify-headers-paths.diff` (adds
`<sysroot>/include/fortify` ahead of the musl headers) + the Makefile `install`
rule (copies these into `output/<triple>/include/fortify/`). Same mechanism
Alpine uses (their gcc patch 0017 + fortify-headers package).
