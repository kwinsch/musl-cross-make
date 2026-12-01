// libstdc++ bounds fixes carried since r6 (patches/gcc-16.2.0/0028, 0029,
// 0032). Each case crashed or misbehaved on r5:
//  * from_chars(long double) copied "inf"/"nan" with a strlen and read past
//    `last` (CVE-2026-115456): the input sits against a PROT_NONE page here,
//    so an over-read faults;
//  * vector<bool>(SIZE_MAX) wrapped the word count to 0 and "succeeded"
//    with no storage instead of throwing (CVE-2026-114691);
//  * wide-stream extraction into bitset<256> wrote 256 wchar_t into a
//    256-byte alloca (CVE-2026-115455; SSP aborts).
#include <bitset>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <sys/mman.h>
#include <unistd.h>

static bool from_chars_ok()
{
    long pg = sysconf(_SC_PAGESIZE);
    char *m = static_cast<char *>(mmap(nullptr, 2 * pg, PROT_READ | PROT_WRITE,
                                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (m == MAP_FAILED || mprotect(m + pg, pg, PROT_NONE) != 0)
        return false;
    char *end = m + pg;

    char *p = end - 3;
    std::memcpy(p, "inf", 3);
    long double v = 0;
    auto r = std::from_chars(p, end, v);
    bool ok = r.ec == std::errc{} && r.ptr == end && std::isinf(v);

    p = end - 1;
    *p = '-';
    r = std::from_chars(p, end, v);
    ok = ok && r.ec == std::errc::invalid_argument;

    munmap(m, 2 * pg);
    return ok;
}

static bool vector_bool_ok()
{
    try {
        std::vector<bool> v(static_cast<std::size_t>(-1));
    } catch (const std::length_error &) {
        return true;
    }
    return false;
}

static bool bitset_ok()
{
    std::wistringstream in(std::wstring(256, L'1'));
    std::bitset<256> b;
    in >> b;
    return b.all();
}

int main()
{
    if (!from_chars_ok()) { std::puts("cpp bounds: FAIL (from_chars)"); return 1; }
    if (!vector_bool_ok()) { std::puts("cpp bounds: FAIL (vector<bool>)"); return 1; }
    if (!bitset_ok()) { std::puts("cpp bounds: FAIL (bitset)"); return 1; }
    std::puts("cpp bounds: ok");
    return 0;
}
