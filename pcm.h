#ifndef PCM_H
#define PCM_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define MAX_CHANNELS 32

typedef struct {
  FILE *in;
  unsigned rate, channels, bits;
  bool wav;
  uint64_t remaining;
  const char *error;
} Source;

typedef struct {
  double samples[MAX_CHANNELS];
  bool rail[MAX_CHANNELS];
} Frame;

bool wav_header(Source *s);
bool next_frame(Source *s, Frame *f);
#endif
