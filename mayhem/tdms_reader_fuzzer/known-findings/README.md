# tdms_reader_fuzzer known findings

The TDMS reader (`apps-tools/streaming_manager/src/common_lib/tdms_lib`) trusts every length and count it reads from the file. Mayhem run 4
reported 15 defects; they reduce to four root causes in the parser, plus one API bug found while
writing the harness. Every root cause is hit by the path the DAC streaming app uses for user
`.tdms` files: `CReaderController`'s constructor calls `openTDMS()` (`ReadFileWithoutClose`,
`reader_controller.cpp:192`) and then `checkFile()` → `checkTDMSFile()` → `File::GetMetadata`
(`reader_controller.cpp:611`) → `Reader::ReadMetadata`, with no `try` around it.

| Root cause | Site | Mayhem run 4 defects |
|---|---|---|
| [`path-regex-stack-overflow`](path-regex-stack-overflow/) | `reader.cpp:78` | 3783052, 3783053, 3783062, 3783066, 3783071, 3783221, 3783473, 3783502 (CWE-400) |
| [`readstring-unchecked-length`](readstring-unchecked-length/) | `binary_stream.cpp:15` | 3783045, 3783254, 3783499 (CWE-789) |
| [`readarray-unchecked-size`](readarray-unchecked-size/) | `binary_stream.cpp:70`, `:79` | 3783046, 3783063, 3787603 (CWE-789) |
| [`readrawfixed-size-overflow`](readrawfixed-size-overflow/) | `reader.cpp:150` | 3784305 (CWE-190) |
| [`file-close-double-free`](file-close-double-free/) | `file.cpp:88-91` | not fuzzed (the harness avoids it; see its README) |

**Not artifacts of libFuzzer's limits.** Three of the six CWE-789 reports are ASan's "requested
allocation size exceeds maximum supported size" (sizes 0xffffffffffffffff, 0x24d200000014da and
0xbe2f000000080000), which does not depend on `-malloc_limit_mb`/`-rss_limit_mb`. The other three
(a 283 GB `malloc`, and 2.1/2.3 GB RSS after a ~1 GB string is read and then copied) are reported
by libFuzzer's default 2048 MB limits. Their sizes come from the same unchecked fields. Every
reproducer here also crashes these builds:
- `/mayhem/tdms_reader_fuzzer-standalone`: ASan, but no libFuzzer and so no malloc/RSS limit.
- A build of the harness with no sanitizers: uncaught `std::bad_alloc` → `abort`, or SIGSEGV for
  the regex.

The harness filters none of these inputs.

Reproduce any of them with `/mayhem/tdms_reader_fuzzer <dir>/crash*.tdms`.
