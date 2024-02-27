# PCM level meter

Read mono signed 16-bit little-endian PCM. One output row covers one non-overlapping window, including a partial last window. Fields are sample offset, length, normalized peak and RMS amplitude.

```sh
cc -std=c11 levels.c -o stream-rms -lm
printf '\000\000\000\100\000\200' | ./stream-rms 2
sh check.sh
```

For 48 kHz mono input, a 960-sample window spans 20 ms. Strip container headers before piping samples in. Values are linear fractions of 32768, so −32768 maps exactly to −1. An unmatched trailing byte is an error.
