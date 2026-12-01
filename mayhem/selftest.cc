// Known-answer functional checks for the code the fuzzers reach (built with normal flags by
// mayhem/build.sh, run by mayhem/test.sh). Usage: rp_selftest <repo root>
// Prints one "PASS <name>" / "FAIL <name>: why" line per check.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "XMLDocument.h"
#include "XMLReader.h"
#include "decoders/uart_decoder.h"
#include "file.h"
#include "rp_la.h"
#include "wav_reader.h"
#include "rp_arb.h"

extern std::string FILE_PATH;  // rp_arb.cpp

// Golden values for the committed sample inputs.
#define UART_EXPECTED_REPEATS 4
#define WAV_EXPECTED_CH 2
#define WAV_EXPECTED_BITS 16
#define WAV_EXPECTED_RATE 16384
#define WAV_EXPECTED_S1 512
#define WAV_EXPECTED_SUM 64058
#define XML_EXPECTED_REGS 14

static int g_pass = 0, g_fail = 0;
static void check(const std::string& name, bool ok, const std::string& why) {
    if (ok) { g_pass++; printf("PASS %s\n", name.c_str()); }
    else { g_fail++; printf("FAIL %s: %s\n", name.c_str(), why.c_str()); }
}
static std::string slurp(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf(); return ss.str();
}

static void test_uart(const std::string& root) {
    std::string d = root + "/rp-api/api-la/tests-decoder/uart/hello_world_7e1_115200/";
    std::string bin = slurp(d + "hello_world_7e1_115200.bin");
    // The case's settings.json predates the named-enum settings format; same values, current format.
    std::string js = R"({"acq_speed": 1000000, "baudrate": 115200, "bitOrder": "LsbFirst", "invert": "No",
        "num_data_bits": "Bits7", "num_stop_bits": "Stop_Bit_10", "parity": "Even", "rx": "DIN0", "tx": "None"})";
    uart::UARTDecoder dec(rp_la::LA_DECODER_UART);
    dec.setParametersInJSON(js);
    dec.decode((const uint8_t*)bin.data(), bin.size());
    std::string text; int starts = 0, stops = 0, parity = 0;
    for (auto& p : dec.getSignal()) {
        if (p.control == uart::DATA) text += (char)p.data;
        if (p.control == uart::START_BIT) starts++;
        if (p.control == uart::STOP_BIT) stops++;
        if (p.control == uart::PARITY_BIT) parity++;
    }
    std::string rep;
    for (int i = 0; i < UART_EXPECTED_REPEATS; i++) rep += "Hello World!\r\n";
    check("uart_hello_world_text", text == rep, "got " + std::to_string(text.size()) + " bytes '" + text + "'");
    check("uart_hello_world_framing", starts == (int)text.size() && stops == (int)text.size() && parity == (int)text.size(),
          "starts=" + std::to_string(starts) + " stops=" + std::to_string(stops) + " parity=" + std::to_string(parity));
}

static void test_tdms(const std::string& out) {
    using namespace TDMS;
    std::string path = out + "/selftest.tdms";
    {
        File f; WriterSegment seg; vector<shared_ptr<Metadata>> data;
        auto root = seg.GenerateRoot();
        root->TableOfContents.HasMetaData = true;
        root->TableOfContents.HasRawData = true;
        data.push_back(root);
        data.push_back(seg.GenerateGroup("Group"));
        auto ch = seg.GenerateChannel("Group", "ch1");
        data.push_back(ch);
        std::shared_ptr<uint8_t[]> raw(new uint8_t[10]);
        uint16_t vals[5] = {5, 4, 3, 2, 1000};
        memcpy(raw.get(), vals, 10);
        seg.AddRaw(ch, TDMSType::UnsignedInteger16, 5, raw);
        seg.LoadMetadata(data);
        f.WriteFile(path, seg, false);
    }
    File f;
    auto md = f.ReadFile(path);
    bool found = false; std::string got;
    for (auto& m : md) {
        if (m->RawData.Count == 5) {
            found = true;
            std::string vals;
            for (auto& r : m->RawData.DataType.GetRawVector()) {
                const uint16_t* v = (const uint16_t*)r->data.get();
                for (size_t i = 0; i < r->size / 2; i++) vals += std::to_string(v[i]) + ",";
            }
            got = m->PathStr + "|" + m->RawData.DataType.ToTypeString() + "|" + vals;
        }
    }
    check("tdms_roundtrip_channel", found && md.size() == 2, "metadata=" + std::to_string(md.size()));
    check("tdms_roundtrip_values", got == "/'Group'/'ch1'|UInteger16|5,4,3,2,1000,", "got '" + got + "'");
}

static void test_wav(const std::string& root) {
    CWaveReader wr;
    bool ok = wr.openFile(root + "/apps-tools/streaming_manager/src/tests/server_dac_test/test_small.wav");
    check("wav_open", ok, "");
    if (!ok) return;
    auto h = wr.getHeader();
    check("wav_header", h.NumOfChan == WAV_EXPECTED_CH && h.bitsPerSample == WAV_EXPECTED_BITS && h.SamplesPerSec == WAV_EXPECTED_RATE,
          "ch=" + std::to_string(h.NumOfChan) + " bits=" + std::to_string(h.bitsPerSample) + " rate=" + std::to_string(h.SamplesPerSec));
    uint8_t *c1 = nullptr, *c2 = nullptr; size_t s1 = 0, s2 = 0; uint8_t bits = 0;
    wr.getBuffers(&c1, &s1, &c2, &s2, &bits);
    unsigned long sum = 0;
    for (size_t i = 0; c1 && i < s1; i++) sum += c1[i];
    check("wav_samples", s1 == WAV_EXPECTED_S1 && sum == WAV_EXPECTED_SUM, "s1=" + std::to_string(s1) + " sum=" + std::to_string(sum));
    delete[] c1; delete[] c2;
}

void test_settings(void (*check)(const std::string&, bool, const std::string&));  // selftest_settings.cc

static void test_xml(const std::string& root) {
    using namespace XML;
    std::string x = slurp(root + "/rp-api/api-250-12/configs/SI571.xml");
    XMLReader r;
    XMLDocument* doc = r.XMLReadString(&x[0], (int)x.size());
    bool ok = doc && r.GetErrorList().empty();
    check("xml_parse", ok, "");
    if (!ok) { delete doc; return; }
    XMLString bus("bus_name"), dev("device_on_bus"), addr("address"), regset("reg_set");
    XMLNode* b = doc->FindFirstNodeByName(bus);
    std::string busname = b ? XMLString::toString(b->GetInnerText()) : "";
    check("xml_bus_name", busname == "/dev/i2c-0", "got '" + busname + "'");
    XMLNode* d = doc->FindFirstNodeByName(dev);
    XMLAttribute* a = d ? d->GetAttributesByName(addr) : nullptr;
    std::string av = a ? a->ValueString() : "";
    check("xml_device_address", av == "0x55", "got '" + av + "'");
    XMLNode* rs = doc->FindFirstNodeByName(regset);
    size_t n = rs && rs->GetChildNodes() ? rs->GetChildNodes()->size() : 0;
    check("xml_register_count", n == XML_EXPECTED_REGS, "got " + std::to_string(n));
    delete doc;
}

static void test_arb(const std::string& scratch) {
    FILE_PATH = scratch + "/arb";
    std::string cmd = "mkdir -p '" + FILE_PATH + "'";
    if (system(cmd.c_str()) != 0) { check("arb_dir", false, "mkdir"); return; }
    { std::ofstream f(FILE_PATH + "/wave.csv"); f << "0.5\n-0.25\n\n1\n"; }
    int rc = rp_ARBGenFileCSV("wave.csv");
    rp_ARBLoadFiles();
    uint32_t count = 0;
    rp_ARBGetCount(&count);
    std::string name;
    rp_ARBGetName(0, &name);
    std::vector<float> buf(DAC_BUFFER_SIZE);
    uint32_t n = 0;
    rp_ARBGetSignal(0, buf.data(), &n);
    check("arb_csv_import", rc == RP_ARB_FILE_OK && count == 1 && name == "ARB_1",
          "rc=" + std::to_string(rc) + " count=" + std::to_string(count) + " name=" + name);
    check("arb_csv_values", n == 3 && buf[0] == 0.5f && buf[1] == -0.25f && buf[2] == 1.0f, "n=" + std::to_string(n));
    { std::ofstream f(FILE_PATH + "/bad.csv"); f << "0.5\nabc\n"; }
    check("arb_csv_reject", rp_ARBGenFileCSV("bad.csv") == RP_ARB_FILE_PARSE_ERR, "accepted garbage");
}

void test_decimator(void (*check)(const std::string&, bool, const std::string&));  // selftest_decimator.cc

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s <repo root> <scratch dir>\n", argv[0]); return 2; }
    std::string root = argv[1];
    test_uart(root);
    test_tdms(argv[2]);
    test_wav(root);
    test_settings(check);
    test_xml(root);
    test_arb(argv[2]);
    test_decimator(check);
    printf("RESULT passed=%d failed=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
