#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: stream-rms WINDOW\n");
    return 2;
  }
  char *end = NULL;
  long width = strtol(argv[1], &end, 10);
  if (*end || width <= 0 || width > 10000000)
    return 2;
  unsigned long long offset = 0;
  for (;;) {
    double peak = 0, sum = 0;
    long n = 0;
    while (n < width) {
      int lo = getchar();
      if (lo == EOF)
        break;
      int hi = getchar();
      if (hi == EOF) {
        fprintf(stderr, "incomplete sample\n");
        return 1;
      }
      int raw = (hi << 8) | lo;
      if (raw >= 32768)
        raw -= 65536;
      double v = raw / 32768.;
      if (fabs(v) > peak)
        peak = fabs(v);
      sum += v * v;
      n++;
    }
    if (!n)
      break;
    printf("%llu %ld %.6f %.6f\n", offset, n, peak, sqrt(sum / n));
    offset += (unsigned long long)n;
  }
  return ferror(stdin) || ferror(stdout);
}
