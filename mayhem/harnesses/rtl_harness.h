// Shared host-side setup for the rtl_433_ESP harnesses.
//
// Mirrors rtlSetup() / rtl_433_DecoderTask() in src/signalDecoder.cpp without the
// Arduino/FreeRTOS/RadioLib glue: the same r_init_cfg + add_log_output + CONVERT_SI
// configuration, the same OOK (233) / FSK (157) decoder lists (generated at build
// time from the fragment in src/signalDecoder.cpp into device_lists.h), the same
// "register only decoders whose disabled <= 0" rule, and the same JSON callback
// (cfg->callback / messageBuffer) that data_acquired_handler() feeds.
#ifndef RTL_HARNESS_H
#define RTL_HARNESS_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "rtl_433.h"
#include "r_private.h"
#include "r_api.h"
#include "rtl_433_devices.h"
#include "pulse_data.h"
#include "pulse_slicer.h"
#include "list.h"

// Platform hooks the ESP glue normally provides (src/rtl_433_ESP.cpp / src/tools).
// rtl_433_millis() feeds the "time_ms" JSON field; a constant keeps output reproducible.
unsigned long rtl_433_millis(void) { return 0; }
// rfraw.c was not ported to this library: only pulse_data_load() (the .ook file
// reader, not used by the library) references these, so link-only stubs.
int rfraw_check(char const *p) { (void)p; return 0; }
int rfraw_parse(pulse_data_t *d, char const *p) { (void)d; (void)p; return 0; }

#include "device_lists.h" // generated: rtl_ook_devices[], rtl_fsk_devices[]

#define RTL_MODE_OOK 1
#define RTL_MODE_FSK 2

static r_cfg_t rtl_cfg;
static char rtl_msg[4096]; // the ESP library's default message buffer size order
static void (*rtl_on_message)(char *msg);

static void rtl_callback(char *msg) {
  if (rtl_on_message)
    rtl_on_message(msg);
}

static void rtl_add_devices(r_device *const *list, int n, int *idx) {
  for (int i = 0; i < n; i++, (*idx)++) {
    memcpy(&rtl_cfg.devices[*idx], list[i], sizeof(r_device));
    rtl_cfg.devices[*idx].protocol_num = *idx;
  }
}

// modes: RTL_MODE_OOK, RTL_MODE_FSK, or both (the bitbuffer harness).
static void rtl_setup(int modes) {
  r_cfg_t *cfg = &rtl_cfg;
  r_init_cfg(cfg);
  add_log_output(cfg, NULL);
  cfg->conversion_mode = CONVERT_SI;
  int n = 0;
  if (modes & RTL_MODE_OOK)
    n += RTL_NUM_OOK;
  if (modes & RTL_MODE_FSK)
    n += RTL_NUM_FSK;
  cfg->num_r_devices = n;
  cfg->devices = calloc(n, sizeof(r_device));
  if (!cfg->devices)
    abort();
  int idx = 0;
  if (modes & RTL_MODE_OOK)
    rtl_add_devices(rtl_ook_devices, RTL_NUM_OOK, &idx);
  if (modes & RTL_MODE_FSK)
    rtl_add_devices(rtl_fsk_devices, RTL_NUM_FSK, &idx);
  cfg->verbosity = 0;
  for (int i = 0; i < n; i++) {
    if (cfg->devices[i].disabled <= 0)
      register_protocol(cfg, &cfg->devices[i], NULL);
  }
  cfg->callback = rtl_callback;
  cfg->messageBuffer = rtl_msg;
  cfg->bufferSize = sizeof(rtl_msg);
}

// Decode one captured pulse train the way rtl_433_DecoderTask() does.
static int rtl_decode(pulse_data_t *pd, int fsk) {
  pd->sample_rate = 1.0e6;
  rtl_cfg.demod->pulse_data = *pd;
  return fsk ? run_fsk_demods(&rtl_cfg.demod->r_devs, pd)
             : run_ook_demods(&rtl_cfg.demod->r_devs, pd);
}

// Fuzz input layout: 4 bytes per pulse, little-endian u16 pulse width then u16
// gap width, in microseconds (the capture ISR records µs at sample_rate 1e6).
// Trailing bytes that do not make a whole pulse are ignored; at most
// PD_MAX_PULSES pulses, the capacity of pulse_data_t.
static void rtl_pulses_from_bytes(pulse_data_t *pd, const uint8_t *data, size_t size) {
  memset(pd, 0, sizeof(*pd));
  size_t n = size / 4;
  if (n > PD_MAX_PULSES)
    n = PD_MAX_PULSES;
  unsigned long dur = 0;
  for (size_t i = 0; i < n; i++) {
    pd->pulse[i] = data[4 * i] | (data[4 * i + 1] << 8);
    pd->gap[i] = data[4 * i + 2] | (data[4 * i + 3] << 8);
    dur += pd->pulse[i] + pd->gap[i];
  }
  pd->num_pulses = n;
  pd->signalDuration = dur;
  pd->signalRssi = -50;
}

#endif
