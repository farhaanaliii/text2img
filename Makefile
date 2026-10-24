CC ?= cc
CFLAGS ?= -std=c17 -O2 -Wall -Wextra -Wpedantic
LDFLAGS ?= -lm

SRC := src/main.c src/core.c src/hash.c src/noise.c src/png.c
BIN := build/text2img

all: $(BIN)

$(BIN): $(SRC) src/text2img.h src/hash.h src/noise.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDFLAGS)

test: $(BIN)
	./tests/run.sh

clean:
	rm -rf build out

.PHONY: all test clean
