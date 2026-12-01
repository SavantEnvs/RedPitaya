// Arbitrary-waveform file import (rp-api/api-arb): the web UI and SCPI let a user upload a CSV or
// COE waveform, which rp_ARBGenFileCSV / rp_ARBGenFileCOE convert into the .bin signal store that
// rp_ARBLoadFiles / rp_ARBGetName / rp_ARBGetSignal / rp_ARBIsValid read back.
//
// Input layout: [mode byte][file bytes]. mode%3: 0 = upload.csv, 1 = upload.coe, 2 = a .bin
// placed directly in the signal store. The store is FILE_PATH (rp_arb.cpp's configurable
// directory, default /home/redpitaya/arb_files), pointed at a private temp dir and emptied per input.
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "fuzz_common.h"
#include "rp_arb.h"

extern std::string FILE_PATH;  // rp_arb.cpp
namespace fs = std::filesystem;

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    const char* tmp = getenv("TMPDIR");
    std::string t = std::string(tmp && *tmp ? tmp : "/tmp") + "/rparbXXXXXX";
    if (!mkdtemp(&t[0])) abort();
    FILE_PATH = t;
    return 0;
}

static void write_file(const std::string& p, const uint8_t* d, size_t n) {
    FILE* f = fopen(p.c_str(), "wb");
    if (!f) abort();
    if (n && fwrite(d, 1, n, f) != n) abort();
    fclose(f);
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1) return -1;
    for (const auto& e : fs::directory_iterator(FILE_PATH)) fs::remove_all(e.path());
    int mode = data[0] % 3;
    data++;
    size--;
    if (mode == 0) {
        write_file(FILE_PATH + "/upload.csv", data, size);
        (void)rp_ARBGenFileCSV("upload.csv");
    } else if (mode == 1) {
        write_file(FILE_PATH + "/upload.coe", data, size);
        (void)rp_ARBGenFileCOE("upload.coe");
    } else {
        write_file(FILE_PATH + "/signal.bin", data, size);
    }
    rp_ARBLoadFiles();
    uint32_t count = 0;
    rp_ARBGetCount(&count);
    static std::vector<float> buf(DAC_BUFFER_SIZE);
    for (uint32_t i = 0; i < count; i++) {
        std::string name, fname;
        rp_ARBGetName(i, &name);
        rp_ARBGetFileName(i, &fname);
        uint32_t n = 0;
        rp_ARBGetSignal(i, buf.data(), &n);
        bool valid = false;
        rp_ARBIsValid(name, &valid);
        uint32_t color = 0;
        rp_ARBGetColor(i, &color);
    }
    return 0;
}
