CFLAGS ?= -O2 -Wall -Wextra -pedantic -std=c11
stream-rms: levels.c meter.c meter.h pcm.c pcm.h
	$(CC) $(CFLAGS) levels.c meter.c pcm.c -o $@ -lm
.PHONY: check clean
check: stream-rms
	sh check.sh
	python3 test_meter.py
clean:
	rm -f stream-rms
