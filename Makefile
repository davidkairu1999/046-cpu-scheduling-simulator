CC = clang
PYTHON ?= python3
BUILD ?= build
CFLAGS ?= -std=c17 -O2 -g -Wall -Wextra -Wpedantic -Werror
CPPFLAGS = -Iinclude
LDFLAGS ?=

.PHONY: all debug test asan ubsan coverage demo clean
all: $(BUILD)/sched-sim

$(BUILD):
	mkdir -p $@

$(BUILD)/sched-sim: src/main.c src/scheduler.c include/scheduler.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/main.c src/scheduler.c $(LDFLAGS) -o $@

$(BUILD)/scheduler_faults.o: src/scheduler.c include/scheduler.h tests/faults.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DP100_FAULT_WRAP -include tests/faults.h -c src/scheduler.c -o $@

$(BUILD)/test_scheduler: tests/test_scheduler.c tests/faults.c tests/faults.h $(BUILD)/scheduler_faults.o
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_scheduler.c tests/faults.c $(BUILD)/scheduler_faults.o $(LDFLAGS) -o $@

debug:
	$(MAKE) BUILD=build/debug CFLAGS='-std=c17 -O0 -g3 -Wall -Wextra -Wpedantic -Werror' all

test: $(BUILD)/sched-sim $(BUILD)/test_scheduler
	$(PYTHON) -c 'import subprocess; subprocess.run(["$(BUILD)/test_scheduler"], check=True, timeout=30)'
	SCHED_BIN=$(abspath $(BUILD)/sched-sim) $(PYTHON) -m unittest discover -s tests -p 'test_integration.py' -v

asan:
	$(MAKE) BUILD=build/asan CFLAGS='-std=c17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fno-omit-frame-pointer -fsanitize=address' LDFLAGS=-fsanitize=address test

ubsan:
	$(MAKE) BUILD=build/ubsan CFLAGS='-std=c17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all' LDFLAGS=-fsanitize=undefined test

coverage:
	$(PYTHON) scripts/coverage.py

demo: all
	$(BUILD)/sched-sim --demo

clean:
	rm -rf build
