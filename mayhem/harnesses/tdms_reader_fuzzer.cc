// TDMS file reader (apps-tools/streaming_manager/src/common_lib/tdms_lib): the streaming app's
// converter and tools read user-supplied .tdms captures through TDMS::File::ReadFile.
#include "fuzz_common.h"
#include "file.h"

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    fuzzutil::silence_cout();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string path = fuzzutil::write_temp(data, size, ".tdms");
    {
        TDMS::File f;
        auto md = f.ReadFile(path);
        f.Print(md, true, 64);
    }
    {
        // The segment-by-segment API the converter uses.
        TDMS::File f;
        auto segs = f.ReadFileWithoutClose(path);
        for (auto& s : segs) {
            auto meta = f.GetMetadata(s);
            f.Print(meta, true, 64);
        }
        // No explicit f.Close(): File::Close() deletes m_reader without clearing it, so the
        // destructor's own Close() would double-free on every input; the destructor closes.
        // Recorded in mayhem/tdms_reader_fuzzer/known-findings/file-close-double-free/.
    }
    unlink(path.c_str());
    return 0;
}
