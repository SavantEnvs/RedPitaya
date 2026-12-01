// Streaming-app settings (apps-tools/streaming_manager/src/common_lib/settings_lib): the JSON the
// streaming server receives from clients over its config protocol and reads from its config file,
// parsed by CStreamSettings::parseJson, then serialized back (toJson / toString).
#include <cstdint>
#include <string>

#include "settings_lib/stream_settings.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string in((const char*)data, size);
    CStreamSettings s;
    if (s.parseJson(in)) {
        std::string j = s.toJson();
        (void)s.toString();
        // Round trip: what we emit must parse again.
        CStreamSettings s2;
        (void)s2.parseJson(j);
    }
    return 0;
}
