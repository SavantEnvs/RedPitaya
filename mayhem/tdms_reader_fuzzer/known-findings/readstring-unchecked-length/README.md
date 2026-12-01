# Unchecked string length in `BinaryStream::ReadString`

- **Target:** `tdms_reader_fuzzer`. Mayhem run 4 reported three CWE-789 defects with this cause:
  - 3783045: ASan allocation-size-too-big, 0xffffffffffffffff, at `binary_stream.cpp:15`.
  - 3783499: libFuzzer RSS 2319 MB, in `DataType::GetDataString` (`data_type.cpp:435`) from
    `reader.cpp:120`.
  - 3783254: libFuzzer RSS 2151 MB, at `reader.cpp:122`.
- **Reproducer:** `crash.tdms`. Its first object path has length prefix `0xffffffff`.
- **Cause:** `BinaryStream::Read(String)` (`apps-tools/streaming_manager/src/common_lib/tdms_lib/binary_stream.cpp:56-58`) reads a `uint32` length
  from the file and passes it to `ReadString(iostream&, int length)`.
  - `ReadString` then does `new uint8_t[length]` (`:15`) with no check against the bytes left in
    the file. `0xffffffff` becomes `int` −1, which becomes a 2^64−1 allocation.
  - A length of about 1 GB succeeds, and then `GetDataString` copies it into a `std::string`
    (`data_type.cpp:435`), so a 20-byte file costs 2 GB or more. That is the two RSS reports.
  - The same function reads object paths (`reader.cpp:76`), property keys (`:120`) and string
    property values (`:121`).
- **Impact:** in a normal build, `new` throws `std::bad_alloc`. Nothing on the
  `CReaderController` → `checkTDMSFile` → `GetMetadata` path catches it, so the process aborts. On
  the board (32-bit ARM, ≤1 GB RAM), the ~1 GB variant fails the same way.
- **Fix:** reject the string unless `length <= m_fileSize - tellg()`. Take `length` as `uint32_t`,
  not `int`.
