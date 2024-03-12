#include "meter.h"
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static void usage(FILE *out) {
  fprintf(
      out,
      "stream-rms [--wav | --rate HZ --channels N --bits B]\n"
      "           [--csv | --quiet DBFS [--hold MS] [--hysteresis "
      "DB]] WINDOW | --summary\n"
      "Read PCM from stdin. WINDOW counts frames. Raw defaults: 48000 Hz mono "
      "16-bit.\n"
      "Quiet intervals default to 200 ms minimum with 3 dB of hysteresis.\n");
}

static long integer(const char *text, long lo, long hi) {
  char *end = NULL;
  errno = 0;
  long n = strtol(text, &end, 10);
  if (*text && !*end && !errno && n >= lo && n <= hi)
    return n;
  fprintf(stderr, "expected integer in [%ld,%ld]\n", lo, hi);
  exit(2);
}

int main(int argc, char **argv) {
  Source s = {.in = stdin, .rate = 48000, .channels = 1, .bits = 16};
  enum { PLAIN, CSV, SUMMARY, GAPS } mode = PLAIN;
  bool wav = false, raw = false, gap_options = false;
  long width = 0, threshold = -50, hold = 200, hysteresis = 3;
  for (int i = 1; i < argc; i++) {
    const char *arg = argv[i];
    if (!strcmp(arg, "--help")) {
      usage(stdout);
      return 0;
    }
    if (!strcmp(arg, "--wav")) {
      wav = true;
      continue;
    }
    if (!strcmp(arg, "--csv") || !strcmp(arg, "--summary") ||
        !strcmp(arg, "--quiet")) {
      if (mode != PLAIN)
        goto invalid;
      if (!strcmp(arg, "--csv"))
        mode = CSV;
      else if (!strcmp(arg, "--summary"))
        mode = SUMMARY;
      else {
        mode = GAPS;
        if (++i == argc)
          goto invalid;
        threshold = integer(argv[i], -200, 0);
      }
    } else if (!strncmp(arg, "--", 2)) {
      if (++i == argc)
        goto invalid;
      if (!strcmp(arg, "--hold")) {
        hold = integer(argv[i], 0, 3600000);
        gap_options = true;
      } else if (!strcmp(arg, "--hysteresis")) {
        hysteresis = integer(argv[i], 0, 30);
        gap_options = true;
      } else {
        raw = true;
        if (!strcmp(arg, "--rate"))
          s.rate = integer(argv[i], 1, 10000000);
        else if (!strcmp(arg, "--channels"))
          s.channels = integer(argv[i], 1, MAX_CHANNELS);
        else if (!strcmp(arg, "--bits"))
          s.bits = integer(argv[i], 8, 32);
        else
          goto invalid;
      }
    } else if (!width)
      width = integer(arg, 1, 10000000);
    else
      goto invalid;
  }
  if ((mode == SUMMARY ? width != 0 : width == 0) || (wav && raw) ||
      (gap_options && mode != GAPS) ||
      (mode == GAPS && threshold + hysteresis >= 0) || s.bits % 8)
    goto invalid;
  if (wav && !wav_header(&s))
    goto read_error;
  if (mode == PLAIN && s.channels != 1) {
    fprintf(stderr,
            "select --csv, --summary or --quiet for multichannel audio\n");
    return 2;
  }
  Quiet gate = {.threshold = pow(10., threshold / 20.),
                .release = pow(10., (threshold + hysteresis) / 20.),
                .minimum = ((uint64_t)hold * s.rate + 999) / 1000};
  uint64_t offset = 0;
  if (mode == CSV || mode == SUMMARY)
    puts("offset,frames,start_s,channel,peak,rms,rms_dbfs,dc,ac_rms,rail_"
         "samples,correlation");
  if (mode == GAPS)
    puts("start_frame,end_frame,start_s,end_s");
  for (;;) {
    Meter window = {0};
    Frame frame;
    while ((mode == SUMMARY || window.count < (uint64_t)width) &&
           next_frame(&s, &frame))
      measure(&window, &frame, s.channels);
    if (s.error)
      goto read_error;
    if (window.count == 0)
      break;
    if (mode == PLAIN)
      printf("%" PRIu64 " %" PRIu64 " %.6f %.6f\n", offset, window.count,
             window.ch[0].peak, rms(&window, 0));
    else if (mode == GAPS)
      quiet_window(&gate, &s, &window, offset);
    else
      csv_rows(&s, &window, offset);
    offset += window.count;
    if (mode == SUMMARY || ferror(stdout))
      break;
  }
  if (mode == GAPS)
    close_quiet(&gate, s.rate, offset);
  return fflush(stdout) == EOF || ferror(stdout);
invalid:
  usage(stderr);
  return 2;
read_error:
  fprintf(stderr, "%s\n", s.error);
  return 1;
}
