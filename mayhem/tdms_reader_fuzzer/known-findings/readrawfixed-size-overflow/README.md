# Signed overflow computing the raw-data size in `Reader::ReadRawFixed`

- **Target:** `tdms_reader_fuzzer`. Mayhem run 4 defect 3784305 (CWE-190): UBSan "signed integer
  overflow: 2 * -4702111234487228416 cannot be represented in type 'long'".
- **Reproducer:** `crash.tdms`, an `Integer32` channel with count `0x6000000000000000`.
- **Cause:** `long sizeread = DataType::GetLength(dataType) * count;` (`apps-tools/streaming_manager/src/common_lib/tdms_lib/reader.cpp:150`), where
  `count` is the file's 64-bit value count. The product overflows `long`, which is undefined
  behaviour. In practice it wraps, here to a negative value, which is then passed to
  `new uint8_t[size]` in `ReadArray`.
- **Impact:** a normal build throws an uncaught `std::bad_alloc`/`bad_array_new_length` → `abort`.
  Other counts wrap to a small positive size, and the `raw->size` recorded for the channel then no
  longer matches its count. The size check proposed in `../readarray-unchecked-size` must be
  overflow-safe for the same reason.
- **Fix:** check `count <= LONG_MAX / GetLength(dataType)` (and `count >= 0`) before multiplying, or
  use `__builtin_mul_overflow`.
