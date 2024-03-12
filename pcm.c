#include "pcm.h"
#include <string.h>

static uint32_t u16(const unsigned char *p) {
  return p[0] | ((uint32_t)p[1] << 8);
}
static uint32_t u32(const unsigned char *p) {
  return u16(p) | u16(p + 2) << 16;
}
static bool fail(Source *s, const char *reason) {
  s->error = reason;
  return false;
}
static bool skip(Source *s, uint32_t count) {
  unsigned char buffer[4096];
  while (count) {
    size_t take = count < sizeof(buffer) ? count : sizeof(buffer);
    if (fread(buffer, 1, take, s->in) != take)
      return fail(s, "truncated chunk");
    count -= take;
  }
  return true;
}
static bool format(Source *s, uint32_t len) {
  unsigned char fmt[40];
  if (len < 16 || fread(fmt, 1, 16, s->in) != 16)
    return fail(s, "short format chunk");
  uint32_t used = 16;
  s->channels = u16(fmt + 2);
  s->rate = u32(fmt + 4);
  s->bits = u16(fmt + 14);
  if (!s->channels || s->channels > MAX_CHANNELS || !s->rate || !s->bits ||
      s->bits > 32 || s->bits % 8 != 0)
    return fail(s, "unsupported channels, rate or sample width");
  if (u16(fmt) == 0xfffe) {
    // WAVE_FORMAT_EXTENSIBLE with integer PCM and no unused bits.
    static const unsigned char pcm_guid[] = {1,   0, 0, 0,   0, 0,  16,  0,
                                             128, 0, 0, 170, 0, 56, 155, 113};
    if (len < 40 || fread(fmt + 16, 1, 24, s->in) != 24 || u16(fmt + 16) < 22 ||
        18 + u16(fmt + 16) > len || u16(fmt + 18) != s->bits ||
        memcmp(fmt + 24, pcm_guid, 16))
      return fail(s, "unsupported extensible format");
    used = 40;
  } else if (u16(fmt) != 1)
    return fail(s, "expected integer PCM");
  unsigned stride = s->channels * (s->bits / 8);
  if (u16(fmt + 12) != stride || u32(fmt + 8) != (uint64_t)stride * s->rate)
    return fail(s, "inconsistent block alignment or byte rate");
  return skip(s, len - used);
}
bool wav_header(Source *s) {
  unsigned char h[12];
  if (fread(h, 1, 12, s->in) != 12 || memcmp(h, "RIFF", 4) ||
      memcmp(h + 8, "WAVE", 4) || u32(h + 4) < 4)
    return fail(s, "expected RIFF WAVE header");
  uint32_t remaining = u32(h + 4) - 4;
  bool have_format = false;
  while (remaining >= 8) {
    if (fread(h, 1, 8, s->in) != 8)
      return fail(s, "short chunk header");
    remaining -= 8;
    uint32_t len = u32(h + 4);
    if (len > remaining)
      return fail(s, "chunk exceeds RIFF boundary");
    if (!memcmp(h, "data", 4)) {
      if (!have_format)
        return fail(s, "data before format");
      if (len % (s->channels * (s->bits / 8)))
        return fail(s, "misaligned data chunk");
      s->remaining = len;
      s->wav = true;
      return true;
    }
    if (!memcmp(h, "fmt ", 4)) {
      if (have_format)
        return fail(s, "duplicate format chunk");
      if (!format(s, len))
        return false;
      have_format = true;
    } else if (!skip(s, len))
      return false;
    remaining -= len;
    if (len % 2) {
      if (!remaining || !skip(s, 1))
        return fail(s, "missing chunk padding");
      remaining--;
    }
  }
  return fail(s, "missing data chunk");
}
bool next_frame(Source *s, Frame *f) {
  unsigned char data[MAX_CHANNELS * 4];
  unsigned bytes = s->bits / 8;
  unsigned stride = s->channels * bytes;
  if (s->wav && !s->remaining)
    return false;
  size_t n = fread(data, 1, stride, s->in);
  if (n != stride) {
    if (ferror(s->in))
      return fail(s, "read error");
    if (s->wav || n)
      return fail(s, "incomplete PCM frame");
    return false;
  }
  if (s->wav)
    s->remaining -= stride;
  int64_t scale = INT64_C(1) << (s->bits - 1);
  for (unsigned c = 0; c < s->channels; c++) {
    int64_t value = 0;
    for (unsigned i = 0; i < bytes; i++)
      value |= (int64_t)data[c * bytes + i] << (8 * i);
    if (bytes == 1)
      value -= 128;
    else if (value >= scale)
      value -= 2 * scale;
    f->samples[c] = (double)value / scale;
    f->rail[c] = value == -scale || value == scale - 1;
  }
  return true;
}
