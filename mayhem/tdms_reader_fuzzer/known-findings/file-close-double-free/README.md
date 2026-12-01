# Double free: `TDMS::File::Close()` does not clear `m_reader`

- **Target:** `tdms_reader_fuzzer` does not fuzz this; it avoids `Close()` on purpose (see below).
  The bug was found while writing the harness.
- **Reproducer:** `empty.tdms`, a 0-byte file. That is the in-tree trigger: `ReadSegment` only
  returns `nullptr` when `offset >= m_fileSize` (it does not check the `TDSm` tag), so only an empty
  file yields no segments. With an explicit `Close()`, any input double-frees.
- **Cause:** `File::Close()` (`apps-tools/streaming_manager/src/common_lib/tdms_lib/file.cpp:88-91`) runs `delete m_reader;` but does not set
  `m_reader = nullptr`. `File::~File()` (`file.cpp:12-13`) calls `Close()` again, so an
  explicit `Close()` followed by destruction frees the `Reader` twice. ASan reports
  "attempting double-free" at `file.cpp:91`, called from `~File` (`file.cpp:13`).
- **Impact:** this is reachable in-tree. `CReaderController::openTDMS`
  (`reader_controller.cpp:192-196`) calls `ReadFileWithoutClose`, which always allocates
  `m_reader`. When the file yields no segments, it runs `m_tdmsFile->Close(); delete m_tdmsFile;`.
  So asking the DAC streaming app to play an empty `.tdms` file is a double free (heap
  corruption). ASan confirms it on `empty.tdms` with exactly that call sequence.
- **Why the harness avoids it:** the fuzzer would hit this on every input and never get past it.
  It calls `ReadFileWithoutClose` and `GetMetadata`, the same calls `CReaderController` makes, and
  lets the destructor close the file.
- **Fix (one line):** add `m_reader = nullptr;` after `delete m_reader;` in `File::Close()`.
