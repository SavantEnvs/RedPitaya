// Calibration EEPROM decoding checks: rp_selftest_calib, a separate binary because it links the
// board-identity mock (calib_board_stub.cc) in place of api-hw-profiles, which rp_selftest links for api-arb.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "rp_hw_calib.h"

static int g_fail = 0;
static void check(const std::string& name, bool ok, const std::string& why) {
    if (ok) printf("PASS %s\n", name.c_str());
    else { g_fail++; printf("FAIL %s: %s\n", name.c_str(), why.c_str()); }
}

int main() {
    // A universal (V5) image: time stamp item 102, commit hash items 100 (low) / 101 (high), and the
    // 125-14 DAC channel 1 gain (item 1). calib_board_stub.cc reports STEM_125_14_v1_1.
    const struct { uint16_t id; int32_t v; } items[] = {{1, 123456}, {100, 0x0badf00d}, {101, 0x42}, {102, 987654}};
    std::vector<uint8_t> img = {RP_HW_PACK_ID_V5, 0, (uint8_t)std::size(items), 0, 0, 0, 0, 0};
    for (auto& it : items) {
        uint8_t b[6];
        memcpy(b, &it.id, 2);
        memcpy(b + 2, &it.v, 4);
        img.insert(img.end(), b, b + 6);
    }
    rp_calib_params_t out;
    memset(&out, 0, sizeof(out));
    auto rc = rp_CalibConvertEEPROM(img.data(), (uint16_t)img.size(), &out);
    check("calib_universal_header", rc == RP_HW_CALIB_OK && out.dataStructureId == RP_HW_PACK_ID_V5 && out.timeStamp == 987654 &&
          out.hash_commit == ((uint64_t)0x42 << 32 | 0x0badf00d),
          "rc=" + std::to_string(rc) + " ts=" + std::to_string(out.timeStamp));
    check("calib_universal_dac_gain", rc == RP_HW_CALIB_OK && out.fast_dac_count_x1 == 2 && out.fast_dac_x1[0].calibValue == 123456,
          "dac_count=" + std::to_string(out.fast_dac_count_x1) + " cal=" + std::to_string(out.fast_dac_x1[0].calibValue));
    // A universal image whose item count runs past the buffer must be rejected.
    img[2] = 200;
    check("calib_universal_reject_short", rp_CalibConvertEEPROM(img.data(), (uint16_t)img.size(), &out) != RP_HW_CALIB_OK, "accepted");
    return g_fail ? 1 : 0;
}
