// Oscilloscope decimator checks for rp_selftest (separate TU: the api-app headers pull rpApp.h/rp.h
// declarations that the other self-test units don't need).
#include <cmath>
#include <string>
#include <vector>

#include "data_decimator.h"

namespace {
// A capture whose value at buffer index k is its signed distance from the trigger (index 0):
// k for the post-trigger half, k - ADC_BUFFER_SIZE for the pre-trigger half.
std::vector<float> ramp() {
    std::vector<float> d(ADC_BUFFER_SIZE);
    for (int k = 0; k < ADC_BUFFER_SIZE; ++k) d[k] = k < ADC_BUFFER_SIZE / 2 ? k : k - ADC_BUFFER_SIZE;
    return d;
}
bool same(const std::vector<float>& a, const std::vector<float>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::fabs(a[i] - b[i]) > 1e-4f) return false;
    return true;
}
std::string show(const std::vector<float>& v) {
    std::string s;
    for (float x : v) s += std::to_string(x) + " ";
    return s;
}
}  // namespace

void test_decimator(void (*check)(const std::string&, bool, const std::string&)) {
    auto cap = ramp();
    {
        // factor 2: every other sample, scaled by 2*y + 1, view centred on the trigger.
        CDataDecimator dec;
        dec.setViewSize(8);
        dec.setDecimationFactor(2);
        dec.setInterpolationMode(RP_CH_1, LINEAR);
        dec.setScaleFunction([](rpApp_osc_source, float& k1, float& k2) { k1 = 2; k2 = 1; return (int)RP_OK; });
        std::vector<float> view(8), orig, unscaled(8);
        CDataDecimator::DataInfo info, raw;
        bool ok = dec.decimate(RP_CH_1, cap.data(), ADC_BUFFER_SIZE, 0, &view, &orig, &info, &raw, CDataDecimator::ValidRange(), &unscaled);
        check("decimator_factor2_unscaled", ok && same(unscaled, {-9, -7, -5, -3, -1, 1, 3, 5}), show(unscaled));
        check("decimator_factor2_scaled", ok && same(view, {-17, -13, -9, -5, -1, 3, 7, 11}) && std::fabs(info.m_mean + 3) < 1e-4f,
              show(view) + "mean=" + std::to_string(info.m_mean));
        check("decimator_factor2_original", orig.size() == 17 && orig.front() == -9 && orig.back() == 7,
              "size=" + std::to_string(orig.size()));
    }
    {
        // factor 0.5 with linear interpolation: half-sample steps between neighbours.
        CDataDecimator dec;
        dec.setViewSize(8);
        dec.setDecimationFactor(0.5f);
        dec.setInterpolationMode(RP_CH_1, LINEAR);
        dec.setScaleFunction([](rpApp_osc_source, float& k1, float& k2) { k1 = 1; k2 = 0; return (int)RP_OK; });
        std::vector<float> view(8), orig, unscaled(8);
        CDataDecimator::DataInfo info, raw;
        bool ok = dec.decimate(RP_CH_1, cap.data(), ADC_BUFFER_SIZE, 0, &view, &orig, &info, &raw, CDataDecimator::ValidRange(), &unscaled);
        check("decimator_linear_interp", ok && same(view, {-3, -2.5f, -2, -1.5f, -1, -0.5f, 0, 0.5f}), show(view));
    }
}
