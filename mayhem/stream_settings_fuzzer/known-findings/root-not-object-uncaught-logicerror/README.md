# Uncaught `Json::LogicError` when the settings JSON root is not an object

- **Target:** `stream_settings_fuzzer` (Mayhem defect #3783024, CWE-248, found in run 1)
- **Reproducer:** `crash-root-number.json`, the 1-byte document `5`. Any valid JSON whose root is
  not an object (`5`, `[]`, `"x"`, `true`) triggers it.
- **Cause:** `CStreamSettings::parseJson`
  (`apps-tools/streaming_manager/src/common_lib/settings_lib/stream_settings.cpp`) calls
  `root.isMember("adc_streaming")` before its `try` block. jsoncpp throws `Json::LogicError`
  ("Json::Value::find(begin, end): requires objectValue or nullValue") on a non-object value, and
  nothing catches it, so `std::terminate` aborts the process.
- **Impact:** the streaming server passes client-supplied config straight to `parseJson`
  (`ServerNetConfigManager::receiveConfig`, `config_net_lib/server_net_config_manager.cpp`) with no
  `try`, so one malformed config message from a network client terminates the server (remote DoS).
  The same happens through `readFromFile` on a corrupt config file.
- **Fix (one line):** after `parseFromStream` succeeds, add
  `if (!root.isObject()) return false;` (or move the `isMember` checks inside the existing `try`).
- **Reproduce:** `/mayhem/stream_settings_fuzzer mayhem/stream_settings_fuzzer/known-findings/root-not-object-uncaught-logicerror/crash-root-number.json`
