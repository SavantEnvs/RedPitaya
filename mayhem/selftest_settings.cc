// Streaming settings checks for rp_selftest (separate TU: settings_lib/enums.h and api-la's
// common/enums.h define the same macros).
#include <string>

#include "settings_lib/stream_settings.h"

void test_settings(void (*check)(const std::string&, bool, const std::string&)) {
    CStreamSettings s;
    s.setADCSamples(123456);
    std::string j = s.toJson();
    CStreamSettings s2;
    bool ok = s2.parseJson(j);
    check("settings_roundtrip", ok && s2.getADCSamples() == 123456, "ok=" + std::to_string(ok) + " samples=" + std::to_string(s2.getADCSamples()));
    CStreamSettings s3;
    check("settings_reject_garbage", !s3.parseJson("{\"adc_streaming\": "), "parsed truncated JSON");
}

