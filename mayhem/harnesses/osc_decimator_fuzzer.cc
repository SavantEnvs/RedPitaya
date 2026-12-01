// Fuzz the oscilloscope view decimation/interpolation (rp-api/api-app osciloscope_logic,
// CDataDecimator), driven the way osciloscopeApp.cpp's view thread drives it: precalculateOffset on
// the trigger channel, then decimate() over one ADC_BUFFER_SIZE capture into a view, an
// original-data vector and an unscaled view, with an optional valid-before/after-trigger range.
//
// Input layout (all little-endian):
//   [0]      interpolation mode (mod 5: DISABLED/LINEAR/BSPLINE/CATMULLROM/LANCZOS)
//   [1..2]   view size        -> 1 .. VIEW_SIZE_MAX
//   [3..6]   decimation factor -> 1/1024 .. ADC_BUFFER_SIZE in 1/1024 steps (zoomed-in interpolation
//            up to the whole capture in a one-point view)
//   [7..10]  trigger position in points (as posInPoints), within +-2*ADC_BUFFER_SIZE
//   [11..12] trigger level     -> int16 / 1638.4 V
//   [13]     flags: bit0 valid range set, bit1 data has trigger (precalculateOffset), bit2 channel 2
//   [14..17] validBeforeTrigger / validAfterTrigger (int16 each)
//   [18..21] scale coefficients (int16 / 256 each)
//   [22..]   ADC samples, int16 / 1638.4 V, repeated to fill the ADC_BUFFER_SIZE capture
#include <cstdint>
#include <cstring>
#include <vector>

#include "data_decimator.h"

namespace {
template <typename T>
T rd(const uint8_t* p) {
    T v;
    memcpy(&v, p, sizeof(T));
    return v;
}
constexpr size_t kHeader = 22;
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < kHeader) return -1;
    static std::vector<float> capture(ADC_BUFFER_SIZE);

    auto mode = (rpApp_osc_interpolationMode)(data[0] % 5);
    vsize_t viewSize = (vsize_t)(rd<uint16_t>(data + 1) % (VIEW_SIZE_MAX) + 1);  // VIEW_SIZE_MAX is an unparenthesized 1024 * 8
    // The ranges keep i * factor (screenToBuffer) inside int, as the app's own timebase/offset limits
    // do; outside them the int conversions overflow on any capture, which says nothing about the code.
    float factor = (float)(rd<uint32_t>(data + 3) % (ADC_BUFFER_SIZE * 1024u) + 1) / 1024.0f;
    int trigPos = rd<int32_t>(data + 7) % (2 * ADC_BUFFER_SIZE);
    float trigLevel = rd<int16_t>(data + 11) / 1638.4f;
    uint8_t flags = data[13];
    CDataDecimator::ValidRange range;
    if (flags & 1) {
        range.m_validBeforeTrigger = rd<int16_t>(data + 14);
        range.m_validAfterTrigger = rd<int16_t>(data + 16);
    }
    float c1 = rd<int16_t>(data + 18) / 256.0f;
    float c2 = rd<int16_t>(data + 20) / 256.0f;
    rp_channel_t ch = (flags & 4) ? RP_CH_2 : RP_CH_1;

    const uint8_t* s = data + kHeader;
    size_t nSamples = (size - kHeader) / 2;
    for (size_t i = 0; i < ADC_BUFFER_SIZE; ++i)
        capture[i] = nSamples ? rd<int16_t>(s + 2 * (i % nSamples)) / 1638.4f : 0.0f;

    CDataDecimator dec;
    dec.setViewSize(viewSize);
    dec.setDecimationFactor(factor);
    dec.setInterpolationMode(ch, mode);
    dec.setTriggerLevel(trigLevel);
    dec.setScaleFunction([c1, c2](rpApp_osc_source, float& k1, float& k2) -> int {
        k1 = c1;
        k2 = c2;
        return RP_OK;
    });
    dec.resetOffest();
    if (flags & 2) dec.precalculateOffset(capture.data(), ADC_BUFFER_SIZE);

    std::vector<float> view(viewSize), original, unscaled(viewSize);
    CDataDecimator::DataInfo info, rawInfo;
    dec.decimate(ch, capture.data(), ADC_BUFFER_SIZE, trigPos, &view, &original, &info, &rawInfo, range, &unscaled);
    return 0;
}
