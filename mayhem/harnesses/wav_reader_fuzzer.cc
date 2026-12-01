// WAV reader (apps-tools/streaming_manager/src/common_lib/wav_lib): the DAC streaming client
// plays user-supplied .wav files through CWaveReader::openFile + getBuffers.
#include "fuzz_common.h"
#include "wav_reader.h"

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    fuzzutil::silence_cout();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string path = fuzzutil::write_temp(data, size, ".wav");
    {
        CWaveReader wr;
        if (wr.openFile(path)) {
            (void)wr.getHeader();
            (void)wr.getDataSize();
            // Same loop as the DAC streaming client: read until both channels come back empty.
            for (int i = 0; i < 64; i++) {
                uint8_t* ch1 = nullptr;
                uint8_t* ch2 = nullptr;
                size_t s1 = 0, s2 = 0;
                uint8_t bits = 0;
                bool ok = wr.getBuffers(&ch1, &s1, &ch2, &s2, &bits);
                delete[] ch1;
                delete[] ch2;
                if (!ok || (s1 == 0 && s2 == 0)) break;
            }
        }
    }
    unlink(path.c_str());
    return 0;
}
