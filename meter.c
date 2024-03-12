#include "meter.h"
#include <inttypes.h>
#include <math.h>

void measure(Meter *m, const Frame *frame, unsigned channels) {
  // Welford updates keep the AC estimate stable on a long DC-biased stream.
  double dx = frame->samples[0] - m->ch[0].mean;
  m->count++;
  for (unsigned c = 0; c < channels; c++) {
    double sample = frame->samples[c];
    Channel *ch = &m->ch[c];
    double delta = sample - ch->mean;
    ch->mean += delta / m->count;
    ch->m2 += delta * (sample - ch->mean);
    ch->peak = fmax(ch->peak, fabs(sample));
    ch->rails += frame->rail[c];
  }
  if (channels == 2)
    m->covariance += dx * (frame->samples[1] - m->ch[1].mean);
}

double rms(const Meter *m, unsigned c) {
  const Channel *ch = &m->ch[c];
  return hypot(ch->mean, sqrt(ch->m2 / m->count));
}

void csv_rows(const Source *s, const Meter *m, uint64_t offset) {
  for (unsigned c = 0; c < s->channels; c++) {
    const Channel *ch = &m->ch[c];
    double level = rms(m, c);
    printf("%" PRIu64 ",%" PRIu64 ",%.9f,%u,%.10g,%.10g,", offset, m->count,
           (double)offset / s->rate, c + 1, ch->peak, level);
    if (level > 0)
      printf("%.5f", 20 * log10(level));
    else
      printf("-inf");
    printf(",%.10g,%.10g,%" PRIu64 ",", ch->mean, sqrt(ch->m2 / m->count),
           ch->rails);
    if (s->channels == 2 && m->ch[0].m2 > 0 && m->ch[1].m2 > 0)
      printf("%.9f", m->covariance / sqrt(m->ch[0].m2 * m->ch[1].m2));
    putchar('\n');
  }
}

void close_quiet(Quiet *q, unsigned rate, uint64_t end) {
  if (q->active && end - q->start >= q->minimum)
    printf("%" PRIu64 ",%" PRIu64 ",%.9f,%.9f\n", q->start, end,
           (double)q->start / rate, (double)end / rate);
  q->active = false;
}

void quiet_window(Quiet *q, const Source *s, const Meter *m, uint64_t offset) {
  double max_level = 0;
  for (unsigned c = 0; c < s->channels; c++)
    max_level = fmax(max_level, rms(m, c));
  if (!q->active && max_level <= q->threshold) {
    q->active = true;
    q->start = offset;
  } else if (q->active && max_level > q->release)
    close_quiet(q, s->rate, offset);
}
