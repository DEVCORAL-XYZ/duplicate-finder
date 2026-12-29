CFLAGS ?= -O2 -Wall -Wextra

duplicate-finder: duplicate-finder.c
	$(CC) -std=c11 $(CFLAGS) -o $@ $<

.PHONY: test clean

test: duplicate-finder
	sh test.sh

clean:
	rm -f duplicate-finder
