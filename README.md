# stream-rms

A pipe-friendly meter for integer PCM. Use it to find a dead input, a stereo polarity reversal or a long gap before transcribing a recording. The C11 executable reads standard input once and keeps only per-channel accumulators.

```sh
make
./stream-rms --wav --summary < recording.wav
./stream-rms --wav --csv 960 < recording.wav > levels.csv
./stream-rms --wav --quiet -48 --hold 350 960 < recording.wav > gaps.csv
```

A window counts **frames**, each with one sample per channel. At 48 kHz, 960 frames span 20 ms. Windows do not overlap. The last one can be shorter. Summary mode covers the entire stream and takes no window argument.

## Reading a meter row

For a quick check without a file, feed three little-endian 16-bit samples to the original mono meter.

```sh
printf '\000\000\000\100\000\200' | ./stream-rms 2
```

```text
0 2 0.500000 0.353553
2 1 1.000000 1.000000
```

The columns are frame offset, count, peak and RMS. In CSV and summary modes each channel gets a separate row with a one-based channel number and the start time in seconds.

| Measurement | Interpretation |
| --- | --- |
| `rms_dbfs` | 20 log₁₀ of normalized RMS. Zero amplitude prints as `-inf`. |
| `dc` and `ac_rms` | Arithmetic mean and population standard deviation. A stuck input can have high RMS and zero AC. |
| `rail_samples` | Samples at either integer endpoint. Repeated hits are worth inspecting for clipping. |
| `correlation` | Stereo Pearson correlation with the mean removed, repeated on both rows. A value near −1 warns of cancellation when mixing to mono. Blank for zero variance or other channel counts. |

Peak measures discrete samples. The meter makes no intersample peak or perceptual loudness estimate.

## Finding gaps

`--quiet -48` opens a candidate gap when **all** channels are at or below −48 dBFS RMS. The default 3 dB hysteresis keeps it open until one exceeds −45. `--hold 350` drops gaps shorter than 350 ms. The summary of gaps lists half-open intervals in frames and seconds. At EOF the last partial window contributes its actual duration.

Use integer dB thresholds and keep threshold plus hysteresis below zero. The minimum defaults to 200 ms. Set `--hysteresis 0` for one switching level. A DC offset counts toward the threshold.

## Input contract

* Raw PCM defaults to mono, 48 kHz, signed 16-bit. Override with `--rate`, `--channels` (1–32) and `--bits` (8, 16, 24 or 32). Eight-bit samples are unsigned, wider samples are signed little-endian. Use interleaved frames.
* `--wav` reads RIFF/WAVE, including extensible integer PCM with all bits valid. It skips padded metadata before the first data chunk. Reading stops at the declared end of that chunk. Float, RF64 and compressed formats are unsupported.
* Exit 1 indicates an input or output error. A broken stream can produce valid rows before the error. Exit 2 indicates invalid arguments.

`make check` runs the original shell cases and Python standard-library tests against synthetic data, including odd chunk lengths, opposite polarity, a quiet tail and malformed frames.
