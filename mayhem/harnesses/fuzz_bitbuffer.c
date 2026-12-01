// libFuzzer target: pulse_slicer_string() (include/pulse_slicer.h), the exported
// entry that parses an rtl_433 bit-code string ("{25}fb2dd58 ..." rows, see
// bitbuffer_parse()) and hands the bitbuffer to a decoder's decode_fn, then the
// JSON output path. Reaches decoder logic past the slicers' timing constraints.
// Input: bytes 0-1 (LE) pick the registered decoder (modulo the count, OOK list
// then FSK list); the rest, NUL-terminated, is the code string.
#include "rtl_harness.h"

static void sink(char *msg) { (void)strlen(msg); }

int LLVMFuzzerInitialize(int *argc, char ***argv) {
  (void)argc; (void)argv;
  rtl_setup(RTL_MODE_OOK | RTL_MODE_FSK);
  rtl_on_message = sink;
  return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  list_t *devs = &rtl_cfg.demod->r_devs;
  if (size < 2 || devs->len == 0)
    return -1;
  size_t which = (size_t)(data[0] | (data[1] << 8)) % devs->len;
  char *code = malloc(size - 1);
  if (!code)
    return 0;
  memcpy(code, data + 2, size - 2);
  code[size - 2] = '\0';
  memset(&rtl_cfg.demod->pulse_data, 0, sizeof(rtl_cfg.demod->pulse_data));
  pulse_slicer_string(code, (r_device *)devs->elems[which]);
  free(code);
  return 0;
}
