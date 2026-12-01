// Board-identity mock for calib_eeprom_fuzzer and the self-test. On a Red Pitaya, rp_HPGetModel
// (api-hw-profiles) reports the model string read from the board EEPROM at
// /sys/bus/i2c/devices/0-0050/eeprom, which a container doesn't have; the V5/V6 universal
// calibration layouts are decoded per model. This stands in for that device read only.
#include "rp_hw-profiles.h"

rp_HPeModels_t g_fuzz_board_model = STEM_125_14_v1_1;

int rp_HPGetModel(rp_HPeModels_t* value) {
    *value = g_fuzz_board_model;
    return RP_HP_OK;
}
