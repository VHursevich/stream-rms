#!/bin/sh
set -eu
levels=$(printf '\000\000\000\100\000\200' | ./stream-rms 2)
test "$levels" = "$(printf '0 2 0.500000 0.353553\n2 1 1.000000 1.000000')"
if printf '\001' | ./stream-rms 3; then exit 1; fi
if ./stream-rms 0 </dev/null; then exit 1; fi
test -z "$(./stream-rms 20 </dev/null)"
