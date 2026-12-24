# ckitty needs a C11 compiler and nothing else.
CC ?= cc
CFLAGS ?= -O2
PREFIX ?= /usr/local
WARN = -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow
STRICT = $(WARN) -Werror
SAN = -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer

CORE = $(filter-out src/main.c src/web.c,$(wildcard src/*.c))
WEB = $(filter-out src/main.c src/state.c src/input.c,$(wildcard src/*.c))
OBJ = $(patsubst src/%.c,build/%.o,$(CORE) src/main.c)

.PHONY: all quick check test sanitize fuzz fuzz-libfuzzer measure readable web install uninstall clean

all: ckitty

ckitty: $(OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ -lm

build/%.o: src/%.c src/ck.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -c -o $@ $<

build/test_core: tests/test_core.c $(CORE) src/ck.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(STRICT) -o $@ tests/test_core.c $(CORE) -lm

build/measure: tests/measure.c $(CORE) src/ck.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(STRICT) -o $@ tests/measure.c $(CORE) -lm

# What the installer runs: no clock, no other shells, so a busy machine passes too.
quick: ckitty build/test_core
	./build/test_core
	sh tests/test_cli.sh ./ckitty

# What you want before trusting a build. Also drives it in a pseudo terminal.
check: quick
	python3 tests/test_terminal.py ./ckitty

test: check

sanitize:
	@mkdir -p build
	$(CC) $(SAN) $(STRICT) -o build/test_core_san tests/test_core.c $(CORE) -lm
	$(CC) $(SAN) $(STRICT) -o build/ckitty_san $(CORE) src/main.c -lm
	./build/test_core_san
	sh tests/test_cli.sh ./build/ckitty_san

fuzz:
	@mkdir -p build
	$(CC) $(SAN) $(STRICT) -DFUZZ_DRIVER -o build/fuzz tests/fuzz.c $(CORE) -lm
	./build/fuzz 1000000

# Needs a clang that ships libFuzzer; Apple's does not.
fuzz-libfuzzer:
	@mkdir -p build/corpus
	clang -g -O1 -fsanitize=fuzzer,address,undefined $(WARN) -o build/fuzz_lib tests/fuzz.c $(CORE) -lm
	./build/fuzz_lib -max_len=2048 -max_total_time=60 build/corpus

# The numbers on the page and in the README: can the signals be told apart
# out of the corner of an eye? readable fails if the cat gets harder to read.
measure: build/measure
	./build/measure --json > docs/readability.json
	./build/measure

readable: build/measure
	./build/measure --check

# The page runs the same C. The result is committed, so a deploy needs no
# toolchain. Any recent emscripten will do.
web:
	emcc -Oz -flto $(WARN) --no-entry -sSTANDALONE_WASM -sMALLOC=none -sFILESYSTEM=0 \
	  -sTOTAL_STACK=65536 -sINITIAL_MEMORY=8388608 -o web/public/ckitty.wasm $(WEB)

install: ckitty
	install -d "$(DESTDIR)$(PREFIX)/bin"
	install -m 755 ckitty "$(DESTDIR)$(PREFIX)/bin/ckitty"

uninstall:
	rm -f "$(DESTDIR)$(PREFIX)/bin/ckitty"

clean:
	rm -rf build ckitty
