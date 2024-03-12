#ifndef METER_H
#define METER_H
#include "pcm.h"

typedef struct {
  double mean, m2, peak;
  uint64_t rails;
} Channel;
typedef struct {
  uint64_t count;
  Channel ch[MAX_CHANNELS];
  double covariance;
} Meter;
typedef struct {
  double threshold, release;
  uint64_t minimum, start;
  bool active;
} Quiet;

void measure(Meter *m, const Frame *frame, unsigned channels);
double rms(const Meter *m, unsigned channel);
void csv_rows(const Source *s, const Meter *m, uint64_t offset);
void quiet_window(Quiet *q, const Source *s, const Meter *m, uint64_t offset);
void close_quiet(Quiet *q, unsigned rate, uint64_t end);
#endif
