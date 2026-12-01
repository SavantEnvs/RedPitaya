// Shared helpers for the RedPitaya harnesses.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <streambuf>
#include <string>
#include <unistd.h>

namespace fuzzutil {
// The readers below print diagnostics to stdout on every input; send them nowhere.
struct NullBuf : std::streambuf {
    int overflow(int c) override { return c; }
};
inline void silence_cout() {
    static NullBuf nb;
    std::cout.rdbuf(&nb);
    // tdms DataType::PrintVector uses printf; libFuzzer reports on stderr, so stdout can go.
    if (!freopen("/dev/null", "w", stdout)) abort();
}
// Write the input to a fresh file under $TMPDIR (the readers only take a path).
inline std::string write_temp(const uint8_t* data, size_t size, const char* suffix) {
    const char* tmp = getenv("TMPDIR");
    std::string tmpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/rpfuzzXXXXXX" + suffix;
    std::string buf = tmpl;
    int fd = mkstemps(&buf[0], (int)std::string(suffix).size());
    if (fd < 0) abort();
    size_t off = 0;
    while (off < size) {
        ssize_t w = write(fd, data + off, size - off);
        if (w <= 0) abort();
        off += (size_t)w;
    }
    close(fd);
    return buf;
}
}  // namespace fuzzutil
