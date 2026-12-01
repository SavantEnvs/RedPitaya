# Unchecked raw-data size in `BinaryStream::ReadArray`

- **Target:** `tdms_reader_fuzzer`. Mayhem run 4 reported three CWE-789 defects with this cause:
  - 3783046: ASan, 0x24d200000014da, at `binary_stream.cpp:70` via `ReadRawFixed`.
  - 3787603: libFuzzer `malloc(283467841536)`, at the same site.
  - 3783063: ASan, 0xbe2f000000080000, at `binary_stream.cpp:79` via `ReadRawInterleaved`.
- **Reproducers:**
  - `crash.tdms`: contiguous `Integer32` channel with count 2^46, giving a 256 TiB buffer at `:70`.
  - `crash-interleaved.tdms`: the same channel in an interleaved segment (ToC bit 5), giving
    `dataSize * Count` at `:79`.
- **Cause:** `Reader::ReadMetadata` (`apps-tools/streaming_manager/src/common_lib/tdms_lib/reader.cpp:99`) takes the 64-bit value count from the
  file. `ReadRawFixed` (`reader.cpp:150-151`) and `ReadRawInterleaved` (`:163-164`) then allocate
  `GetLength(type) * count` bytes with `new uint8_t[size]` (`binary_stream.cpp:70` / `:79`),
  without comparing the size with the segment's raw-data length or the file size.
- **Impact:** in a normal build this is an uncaught `std::bad_alloc` → `abort` when the DAC streaming
  app opens the file (`CReaderController` → `checkTDMSFile` → `GetMetadata`). Sizes that do fit in
  memory pin gigabytes for a tiny file.
- **Fix:** reject `count` unless `count * GetLength(type)` (computed with an overflow check) is no
  larger than `NextSegmentOffset - RawData.Offset` (or `m_fileSize - RawData.Offset` for the last
  segment).
