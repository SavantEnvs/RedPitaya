// Fuzz the calibration EEPROM decoder: rp_CalibConvertEEPROM (rp-api/api-hw-calib), the public call
// that turns a raw EEPROM calibration image (any pack version V1..V6, fixed-layout or the universal
// item list) into rp_calib_params_t; calib_Init feeds it what it reads from the board's EEPROM.
//
// Input: [0] board model (mod STEM_MODEL_COUNT) reported by the board-identity mock
// (calib_board_stub.cc), [1..] the EEPROM image, copied to an exact-size heap buffer.
#include <cstdint>
#include <cstring>
#include <vector>

#include "rp_hw_calib.h"
#include "rp_hw-profiles.h"

extern rp_HPeModels_t g_fuzz_board_model;  // calib_board_stub.cc

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    // calib_ConvertEEPROM reads the pack id at data[0], and its size parameter is a uint16_t.
    if (size < 2 || size - 1 > 0xFFFF) return -1;
    g_fuzz_board_model = (rp_HPeModels_t)(data[0] % STEM_MODEL_COUNT);
    std::vector<uint8_t> img(data + 1, data + size);
    rp_calib_params_t out;
    memset(&out, 0, sizeof(out));
    rp_CalibConvertEEPROM(img.data(), (uint16_t)img.size(), &out);
    return 0;
}
