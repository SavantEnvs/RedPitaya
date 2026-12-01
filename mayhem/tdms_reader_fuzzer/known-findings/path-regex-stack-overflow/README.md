# Stack overflow in `std::regex` over the object path

- **Target:** `tdms_reader_fuzzer`. Mayhem run 4 reported 8 CWE-400 defects with this cause:
  3783052, 3783053, 3783062, 3783066, 3783071, 3783221, 3783473 and 3783502. Each backtrace is
  hundreds of `std::__detail::_Executor::_M_dfs`/`_M_handle_*` frames.
- **Reproducer:** `crash.tdms`, one segment holding one object whose path is `'` + 200000 × `a` + `'`.
- **Cause:** `Reader::ReadMetadata` (`apps-tools/streaming_manager/src/common_lib/tdms_lib/reader.cpp:78`) runs `std::regex r("'(.*?)'")` over
  `PathStr`, the length-prefixed object path read from the file. libstdc++'s regex executor is a
  backtracking DFS that recurses at least once per input character, so a path of a few tens of kB
  exhausts the 8 MB stack. `reader.cpp:78` is the only `std::regex` in `tdms_lib`, and the
  harness links nothing else that uses one.
- **Impact:** opening a crafted `.tdms` file in the DAC streaming app (`CReaderController` →
  `checkTDMSFile` → `GetMetadata`) crashes the process. A build with no sanitizers dies with SIGSEGV.
- **Fix:** split the path on `'` with `std::string::find` instead of a regex, or reject paths longer
  than a sane bound (for example 4 KiB) before matching.
