// libFuzzer target: one received OOK pulse train -> pulse slicers -> every OOK
// decoder the ESP firmware registers in OOK mode -> data_make/JSON output.
// Entry point is run_ook_demods(), exactly as rtl_433_DecoderTask() calls it.
// Input: 4 bytes per pulse (u16 LE pulse µs, u16 LE gap µs); see rtl_harness.h.
#include "rtl_harness.h"

static void sink(char *msg) { (void)strlen(msg); }

int LLVMFuzzerInitialize(int *argc, char ***argv) {
  (void)argc; (void)argv;
  rtl_setup(RTL_MODE_OOK);
  rtl_on_message = sink;
  return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  static pulse_data_t pd; // ~10 KB, keep off the stack
  rtl_pulses_from_bytes(&pd, data, size);
  rtl_decode(&pd, 0);
  return 0;
}
