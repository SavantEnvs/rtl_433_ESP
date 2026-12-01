// Host decode tool used by mayhem/test.sh (built with normal flags, not a fuzz
// target). Reads lines from stdin:
//   OOK <+pulse-gap...>   decode a pulse train (µs) with the OOK decoder set
//   FSK <+pulse-gap...>   same, FSK decoder set
//   CODE <index> <bitcode>   pulse_slicer_string() on registered decoder <index>
//                            (the order fuzz_bitbuffer uses; see LIST)
//   LIST                     print "DEV <index> <name>" for every registered decoder
// and prints every JSON message the decoders emit as "MSG <json>", then
// "EVENTS <n>" per line.
#include <stdio.h>
#include "rtl_harness.h"

static void print_msg(char *msg) { printf("MSG %s\n", msg); }

static void parse_train(const char *s, pulse_data_t *pd) {
  memset(pd, 0, sizeof(*pd));
  unsigned long dur = 0;
  while (*s && pd->num_pulses < PD_MAX_PULSES) {
    while (*s == ' ') s++;
    if (*s != '+') break;
    char *end;
    long p = strtol(s + 1, &end, 10);
    if (*end != '-') break;
    long g = strtol(end + 1, &end, 10);
    pd->pulse[pd->num_pulses] = (int)p;
    pd->gap[pd->num_pulses] = (int)g;
    pd->num_pulses++;
    dur += p + g;
    s = end;
  }
  pd->signalDuration = dur;
  pd->signalRssi = -50;
}

int main(void) {
  rtl_setup(RTL_MODE_OOK | RTL_MODE_FSK);
  rtl_on_message = print_msg;
  static char line[1 << 16];
  static pulse_data_t pd;
  list_t *devs = &rtl_cfg.demod->r_devs;
  while (fgets(line, sizeof line, stdin)) {
    line[strcspn(line, "\r\n")] = 0;
    int ev = -1;
    if (!strncmp(line, "OOK ", 4) || !strncmp(line, "FSK ", 4)) {
      parse_train(line + 4, &pd);
      ev = rtl_decode(&pd, line[0] == 'F');
    } else if (!strncmp(line, "CODE ", 5)) {
      char *sp;
      unsigned long i = strtoul(line + 5, &sp, 10);
      if (*sp == ' ' && i < devs->len) { // else EVENTS -1
        memset(&rtl_cfg.demod->pulse_data, 0, sizeof(rtl_cfg.demod->pulse_data));
        ev = pulse_slicer_string(sp + 1, devs->elems[i]);
      }
    } else if (!strcmp(line, "LIST")) {
      for (size_t i = 0; i < devs->len; i++)
        printf("DEV %zu %s\n", i, ((r_device *)devs->elems[i])->name);
      continue;
    } else {
      continue;
    }
    printf("EVENTS %d\n", ev);
    fflush(stdout);
  }
  return 0;
}
