# Toolchain smoke tests

`../run-tests` compiles and runs one small program per language against a
produced toolchain and compares stdout to the sibling `.expect` file. It is a
**publish gate**: a non-zero exit means the toolchain is not fit to ship.

These are *smoke* tests (does each language compile, link, and run?), not a
conformance suite. They deliberately touch the runtime areas our patches
affect — e.g. `cpp/exceptions` exercises libstdc++ unwinding, `cpp/locale` that
UTF-8 locale names do not throw (patch 0022), `cpp/bounds` the libstdc++
bounds fixes (patches 0028/0029/0032: `from_chars` against a guard page,
`vector<bool>` size overflow, wide-stream `bitset` extraction), `c/fnmatch`
the musl fnmatch fixes (upstream-47..49: multibyte range end points,
reversed ranges, invalid bytes taken for end-of-string), `c/printf` the
printf/wprintf fixes (upstream-41 and upstream-pending-01..04: positional
arguments read before they are filled, wide `%p`, `fmt_fp` overflow with a
huge precision), `c/stdio` getdelim and fmemopen (upstream-pending-05/06),
`c/time` ualarm and TZ rule validation (upstream-pending-07/11),
`c/regcomp` allocation failures inside regcomp (upstream-pending-08, with
malloc wrapped by `regcomp.flags`), `c/nftw` directory fd leaks
(upstream-pending-10), `c/math` links
libm, `c/pthread` + `cpp/thread` exercise threads out of static musl (the
historically fragile weak-ref territory), `c/kernelhdr` compiles against the
sysroot's linux-* UAPI headers and drives epoll/eventfd, `fortran/format`
runs libgfortran's formatted I/O and array intrinsics, and `cobol/arith`
runs packed-decimal (COMP-3) arithmetic and edited MOVEs in libgcobol.
`ada/tasks_rw` drives libgnarl tasking + protected objects out of static musl
(where glibc-only pthread symbols used to break static links — patches
0017/0019), and `ada/tracesym` guards the `_r_debug`-free symbolic-traceback
stub (patch 0018) and requires the traceback to resolve to `tracesym.adb:`
in both modes (static-PIE needs the load address from patch 0020). Ada ships for x86_64, aarch64 and riscv64; targets
without a gnatmake driver (armhf) SKIP. Note ada's link flags ride behind
`-largs` — see the special case in `../run-tests`.

Build-time-gated *capabilities* (graphite/isl, zstd debug + LTO compression,
fortify/SSP actually firing, OpenMP from C and Fortran, quadmath, gcov/PGO,
sanitizer runtime, build-path hygiene) live in `../run-caps`, not here, and
so do the linker robustness gates for binutils fixes we carry ahead of
upstream (`ld-ehframe-gap`, `ld-empty-version`: crafted input generated from
a few lines of assembly at test time, never committed as binaries).

## Every patch names its test

A patch carried for the configured component versions says in its header
which test proves it: `Test: tests/c/printf.c.`, `Test: run-caps
ld-ehframe-gap.`, or `No test: <reason>.` The test must fail on the previous
release first, then pass with the patch: write it against the shipped
toolchain, patch, re-test everything. `../tools/patch-tests` enforces the
header line (and that the named test exists); patches older than the rule
sit in `../tools/patch-tests.legacy`, which may only shrink.

## What is checked

Two things, not one:

1. **Behaviour** — the program runs (natively or under `qemu-<arch>`) and
   prints the expected output.
2. **Linkage** — the produced ELF is what the mode *promises*, inspected with
   the toolchain's own `readelf`. A binary that runs on the build host but is
   secretly half-baked is **failed** here. For `static`/`static-pie` the audit
   requires:
   - **no `PT_INTERP`** — no dynamic loader is needed;
   - **no `NEEDED` entries** — no `libc.so`, `libstdc++.so`, `libgfortran.so`,
     `libgcobol.so`, and crucially **no `libgcc_s.so`** dragged in behind a
     `-static` flag;
   - **ELF type** matches the mode (`static` → `EXEC`, `static-pie` → `DYN`);
   - **ELF machine** matches the target arch (catches a wrong-toolchain mix-up).

   The audit runs even under `--compile-only`, so a foreign target with no
   qemu is still verified to be genuinely static and the right architecture.

## Modes

The default gate runs **both** `static` and `static-pie`.

| Mode | Flag | Link flags | Result |
|------|------|-----------|--------|
| `static` | `--static` | `-static -no-pie` | Classic fully static `ET_EXEC`. Movable file, no loader. |
| `static-pie` | `--pie` | `-static-pie -fPIE` | Static **and** position-independent (`ET_DYN`, ASLR, no loader). |
| `dynamic` | `--no-static` | *(none)* | Host/native sanity only; linkage audit relaxed. |

`--all-modes` is an explicit alias for the default (`static` + `static-pie`).

> **Default-PIE note.** Because `presets/base` sets `--enable-default-pie`, a
> bare `-static` on a toolchain built from these presets produces a static
> *PIE* (`ET_DYN`, still no interp / no NEEDED) — the same clean fully-static
> binary as `static-pie`. The `static` mode therefore adds `-no-pie` to also
> exercise the classic `ET_EXEC` path, so both outputs are guarded. (A bare
> flagless compile is a *dynamic* PIE that needs the musl loader — never
> portable; use `-static` or `-static-pie` for movable binaries.)

> **static-pie needs a PIE-capable toolchain.** Every target runtime library
> (`libc.a`, `libgcc`, `libstdc++`, `libgfortran`, `libgcobol`, …) must be built
> PIE-capable, or `-static-pie` fails at link time with `relocation R_X86_64_32…
> can not be used when making a PIE object`. `presets/base` sets
> `--enable-default-pie`, so a toolchain built from these presets is static-pie
> capable and the default gate passes both modes. If you point `--toolchain` at
> an **older** build made before that flag, the `static-pie` pass will fail with
> the remediation hint — rebuild it.

## Layout

    tests/<dir>/<name>.<ext>       source
    tests/<dir>/<name>.expect      expected stdout (trailing newline ignored)
    tests/<dir>/<name>.flags       optional: extra compile flags, one line (e.g. -lm)

## Extending

- **Add a test:** drop `<name>.<ext>` + `<name>.expect` into the language dir.
  Add `<name>.flags` if it needs extra flags.
- **Add a language:** add a row to `LANGREG` in `../run-tests`
  (`key|dir|driver|ext`) and create `tests/<dir>/`. A language whose driver is
  not in the toolchain is reported SKIP, never failed.

## Running

    ./run-tests                                  # both modes, against ./output after `make install`
    ./run-tests --static                         # plain static only
    ./run-tests --pie                            # static-PIE only
    ./run-tests --toolchain dist/aarch64-linux-musl
    ./run-tests --native                         # sanity-check the host compilers
    ./run-tests --list                           # show registry + discovered tests

Foreign targets run under `qemu-<arch>` (install qemu-user); if it is missing,
the run degrades to `--compile-only` for that arch with a warning — the ELF
linkage audit still runs. Some distributions ship only the static variant as
`qemu-<arch>-static` (Arch's `qemu-user-static`); the scripts look for the
bare name, so symlink `qemu-<arch>` → `qemu-<arch>-static` into `PATH` to get
behavioural runs. Because the toolchains emit **static** musl binaries,
qemu-user needs no sysroot.
