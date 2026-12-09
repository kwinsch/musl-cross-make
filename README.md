musl-cross-make
===============

**Fork notice:** this is a friendly hard fork of
[richfelker/musl-cross-make](https://github.com/richfelker/musl-cross-make),
adapted to make it suitable for our purposes: curated presets as the
supported interface, hardened production defaults, more languages
(COBOL, Fortran, Ada), and distributable stage 2 toolchains. It does not
track upstream, and upstream-style workflows are not a support target —
the `presets/` + `./configure` path below is what we build and test.
Credit and thanks to Rich Felker for the original project; please report
issues with this fork here, not upstream.

This is the second generation of musl-cross-make, a fast, simple,
but advanced makefile-based approach for producing musl-targeting
cross compilers. Features include:

- Single-stage GCC build, used to build both musl libc and its own
  shared target libs depending on libc.

- No hard-coded absolute paths; resulting cross compilers can be
  copied/moved anywhere.

- Ability to build multiple cross compilers for different targets
  using a single set of patched source trees.

- Nothing is installed until running `make install`, and the
  installation location can be chosen at install time.

- Automatic download of source packages, including GCC prerequisites
  (GMP, MPC, MPFR), using https and checking hashes.

- Automatic patching with canonical musl support patches and patches
  which provide bug fixes and features musl depends on for some arch
  targets.


Usage
-----

The build system can be configured by providing a `config.mak` file in
the top-level directory. The only mandatory variable is `TARGET`, which
should contain a gcc target tuple (such as `i486-linux-musl`), but many
more options are available. See the provided `config.mak.dist` and
`presets/*` for examples.

To compile, run `make`. To install to `$(OUTPUT)`, run `make install`.

The default value for `$(OUTPUT)` is output; after installing here you
can move the cross compiler toolchain to another location as desired.


Quick start (this fork)
-----------------------

This fork ships curated presets and a selector, so common toolchains build
without hand-editing `config.mak`:

    ./configure            # pick a preset interactively (fzf if available)
    ./configure x86_64     # ...or select one directly, non-interactively
    make && make install   # toolchain installs under ./output

Host prerequisites beyond the usual toolchain build essentials:
`pkg-config` (the in-tree static zstd is handed to binutils via a
generated `.pc` file).

`./configure --list` shows the catalog. Presets live in `presets/` (each with
`# name:`/`# desc:` headers and an optional `# inherits:` base). The generated
`config.mak` is local-only (gitignored); append overrides at its end if needed.

Stage 2 (`./configure x86_64-stage2`, `aarch64-stage2`, `armhf-stage2`,
`riscv64-stage2`) rebuilds a toolchain so the *host* tools (gcc, cc1, as,
ld, gcc-ar) are musl-dynamic and do not use the build machine's glibc.
Host tools are always compiled by the x86_64 musl stage 1 (`STAGE1_TRIPLE`);
`TARGET` is what the new compiler emits and may be a foreign arch. Needs a
completed `./configure x86_64 && make install` in `output/`. Installs into
a per-target `dist/<triple>/` and wraps host executables in a static
launcher that execs them through a bundled musl loader (`stage2/relocate`).
Target features (static-pie, LTO including `gcc-ar`, OpenMP, …) stay; this
is not a static-linked gcc (musl `dlopen` is a stub). Gate a prefix with
`./run-caps --toolchain DIR --triple TRIPLE` and `./run-tests` (same flags).
`tools/patch-tests` checks that every patch carried for the configured
versions names the test that proves it (see `tests/README.md`);
`stage2/build-all` runs it first.

Stage 2 trees are built to be distributed: `stage2/package DIR VERSION`
verifies the tree carries no build-machine paths (hard gate) and cuts a
deterministic `dist/musl-cross-<triple>-<version>-linux-x86_64.tar.zst`
(the suffix is the host the tools run on; the archive extracts to a
directory of the same name and carries a `libexec/mcm/BUILDINFO`
provenance file);
`stage2/build-all VERSION` runs configure → build → test → package for every
`*-stage2` preset. The tarball runs straight off any x86_64 Linux host after
extraction (on musl hosts such as Alpine even the unwrapped tools kernel-exec
directly), and `./relocate --native` inside the extracted prefix — needing
nothing but the tree itself — converts it once into pristine ELFs with an
absolute loader path (re-run it after moving the prefix; version managers
like mise can run it as a post-install hook).

Consuming a release with mise
-----------------------------

Each release ships one tarball per target plus a `SHA256SUMS` file, signed
twice with minisign (since 16.2.0-r7):

- `SHA256SUMS.minisig2`: SLH-DSA (FIPS 205, post-quantum), key in the repo's
  `minisign2.pub` (`U0yte7c3N3Zbb/oKYLeUF0nDKPooKHYBSO5ZyNVgYzLa6QOhrkkLTzDk`).
  Needs minisign 2.0 or later. Prefer this one.
- `SHA256SUMS.minisig`: Ed25519, key in `minisign.pub`
  (`RWQukUuraz15ri0uapNdTpjy5p/urh/fGBEE7/M6qwxFdPqaqIwE01Qj`), for minisign
  0.12 and older. Releases up to r6 carry only this one.

```
minisign -Vm SHA256SUMS -p minisign2.pub   # SLH-DSA; minisign >= 2.0
minisign -Vm SHA256SUMS -p minisign.pub    # Ed25519
sha256sum -c --ignore-missing SHA256SUMS
```

The tarballs are portable — plain untar-and-run, no postinstall step — so
[mise](https://mise.jdx.dev)'s `http` backend can install and pin them
directly:

    [tools."http:musl-cross-x86_64"]
    version = "16.2.0-r7"
    os = ["linux"]
    url = "https://github.com/kwinsch/musl-cross-make/releases/download/{{ version }}/musl-cross-x86_64-linux-musl-{{ version }}-linux-x86_64.tar.zst"
    checksum_url = "https://github.com/kwinsch/musl-cross-make/releases/download/{{ version }}/SHA256SUMS"
    strip_components = 1
    bin_path = "bin"

Note the spaced `{{ version }}` (mise's Tera templating requires it). Swap
the target triple in the file name for the other targets.

**Integrity on install.** `checksum_url` is consulted only by `mise lock`.
A plain `mise install` without a lockfile performs **no** verification —
a tampered tarball installs silently (verified with mise 2026.8.6). Either
commit the `mise.lock` that `mise lock` writes, or pin the checksum inline
(take the value from `SHA256SUMS` after verifying its signature):

    checksum = "sha256:0d3ce148b346be9e02953e4a1470fba3f5b75a847f7fa30c6f271682ea898799"

With either in place a mismatching download fails with "Checksum mismatch".

Do NOT run `./relocate --native` as a mise postinstall: mise shares
extracted archives between installs through a content-addressed cache, and
the in-place ELF rewrite would mutate that shared copy. Native promotion is
for fixed-prefix manual installs (`/opt`, container images), where it
converts the tree once into pristine ELFs.

Linking modes (portable binaries)
---------------------------------

A bare, flagless compile produces a *dynamic* PIE that needs the musl
loader at `/lib/ld-musl-<arch>.so.1` — on a glibc machine it dies with
"required file not found". For binaries that run anywhere, link statically:

    x86_64-linux-musl-gcc -static hello.c        # static PIE (ASLR, movable)
    x86_64-linux-musl-gcc -static -no-pie hello.c # classic static ET_EXEC

**Ada:** gnatmake passes an unrecognized bare `-static` to the *compile*
phase only — the linker never sees it and the result is still dynamic.
Spell the link flags behind `-largs`:

    x86_64-linux-musl-gnatmake hello.adb -largs -static

(`-largs -static -no-pie` for the classic static form. Same rule for any
other link flag you'd give gcc.)

Hardening
---------

On by default (every compile, no flags): PIE (`-static` gives a static PIE),
`-fstack-protector-strong` (not for `-ffreestanding`/`-nostdlib` code unless
asked for explicitly), `-z now` (full RELRO for dynamic links; free on musl,
which never binds lazily) and `-Wtrampolines` (executable-stack trampolines
crash in non-main threads on musl). Opt-outs: `-no-pie`,
`-fno-stack-protector`, `-Wl,-z,lazy`, `-Wno-trampolines`.

**Deliberately opt-in: `_FORTIFY_SOURCE`.** The bundled fortify-headers
change runtime behaviour (overlapping `memcpy` traps, function-renaming
macros break) and suppress some compile-time overflow warnings, so the
toolchain does not impose them on code it doesn't own. For production
builds, add one flag:

    x86_64-linux-musl-gcc -O2 -fhardened -static app.c

`-fhardened` (GCC 14+) adds `_FORTIFY_SOURCE=2`, `_GLIBCXX_ASSERTIONS`,
`-ftrivial-auto-var-init=zero` and stack-clash protection. With `-static`
gcc notes that it skipped its *linker* hardening — expected and harmless,
the defaults above already provide it. For fortify level 3 (catches heap
buffers via `__builtin_dynamic_object_size`) spell it out instead:
`-O2 -D_FORTIFY_SOURCE=3` (combined with `-fhardened` it warns under
`-Whardened`). Fortify needs `-O1` or higher; at `-O0` it is silently off.

Supported `TARGET`s
-------------------

The following is a non-exhaustive list of `$(TARGET)` tuples that are
believed to work:

- `aarch64[_be]-linux-musl`
- `arm[eb]-linux-musleabi[hf]`
- `i*86-linux-musl`
- `microblaze[el]-linux-musl`
- `mips-linux-musl`
- `mips[el]-linux-musl[sf]`
- `mips64[el]-linux-musl[n32][sf]`
- `powerpc-linux-musl[sf]`
- `powerpc64[le]-linux-musl`
- `riscv64-linux-musl`
- `s390x-linux-musl`
- `sh*[eb]-linux-musl[fdpic][sf]`
- `x86_64-linux-musl[x32]`



How it works
------------

The current musl-cross-make is factored into two layers:

1. The top-level Makefile which is responsible for downloading,
   verifying, extracting, and patching sources, and for setting up a
   build directory, and

2. Litecross, the cross compiler build system, which is itself a
   Makefile symlinked into the build directory.

Most of the real magic takes place in litecross. It begins by setting
up symlinks to all the source trees provided to it by the caller, then
builds a combined `src_toolchain` directory of symlinks that combines
the contents of the top-level gcc and binutils source trees and
symlinks to gmp, mpc, and mpfr. One configured invocation them
configures all the GNU toolchain components together in a manner that
does not require any of them to be installed in order for the others
to use them.

Rather than building the whole toolchain tree at once, though,
litecross starts by building just the gcc directory and its
prerequisites, to get an `xgcc` that can be used to configure musl. It
then configures musl, installs musl's headers to a staging "build
sysroot", and builds `libgcc.a` using those headers. At this point it
has all the prerequisites to build musl `libc.a` and `libc.so`, which the
rest of the gcc target-libs depend on; once they are built, the full
toolchain `make all` can proceed.

Litecross does not actually depend on the musl-cross-make top-level
build system; it can be used with any pre-extracted, properly patched
set of source trees.


Project scope and goals
-----------------------

The primary goals of this project are to:

- Provide canonical musl support patches for GCC and binutils.

- Serve as a canonical example of how GCC should be built to target
  musl.

- Streamline the production of musl-targeting cross compilers so that
  musl users can easily produce musl-linked applications or bootstrap
  new systems using musl.

- Assist musl and toolchain developers in development and testing.

While the patches applied to GCC and binutils are all intended not to
break non-musl configurations, musl-cross-make itself is specific to
musl. Changes to add support for exotic target variants outside of
what upstream musl supports are probably out-of-scope unless they are
non-invasive. Changes to fix issues building musl-cross-make to run on
non-Linux systems are well within scope as long as they are clean.

Most importantly, this is a side project to benefit musl and its
users. It's not intended to be something high-maintenance or to divert
development effort away from musl itself.


Patches included
----------------

In addition to canonical musl support patches for GCC,
musl-cross-make's patch set provides:

- Static-linked PIE support
- Addition of `--enable-default-pie`
- Fixes for SH-specific bugs and bitrot in GCC
- Support for J2 Core CPU target in GCC & binutils
- SH/FDPIC ABI support

Most of these patches are integrated in gcc trunk/binutils master.
They should also be usable with Gregor's original musl-cross or other
build systems, if desired.

Some functionality (SH/FDPIC, and support for J2 specific features) is
presently only available with gcc 5.2.0 and later, and binutils 2.25.1
and later.

License
-------

The musl-cross-make build tools and documentation are licensed under
the MIT/Expat license as found in the `LICENSE` file.

Note that this license does not cover the patches (`patches/`) or
resulting binary artifacts.

Each patch (`patches/`) is distributed under the terms of the license
of the upstream project to which it is applied.

Similarly, any resulting binary artifacts produced using this build
tooling retain the original licensing from the upstream projects.  The
authors of musl-cross-make do not make any additional copyright claims
to these artifacts.

### Contribution

Unless you explicitly state otherwise, any contribution submitted for
inclusion in musl-cross-make by you shall be licensed as above without
any additional terms or conditions.
