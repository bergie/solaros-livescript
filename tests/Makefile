# Host tests, no device required:
#   make -C tests test
CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Werror
SOLAROS_FIRMWARE_PROJECT_DIR ?= ../../solar_os
TESTS := plumb_test plumb_dispatch_test

.PHONY: all test clean

all: $(TESTS)

plumb_test: plumb_test.c ../adapter/plumb.h $(wildcard $(SOLAROS_FIRMWARE_PROJECT_DIR)/include/solar_os_*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -idirafter "$(SOLAROS_FIRMWARE_PROJECT_DIR)/include" $< -o $@

plumb_dispatch_test: plumb_dispatch_test.c ../adapter/plumb.h $(SOLAROS_FIRMWARE_PROJECT_DIR)/src/services/solar_os_plumb.c $(SOLAROS_FIRMWARE_PROJECT_DIR)/src/services/solar_os_plumb.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -I"$(SOLAROS_FIRMWARE_PROJECT_DIR)/src/services" -idirafter "$(SOLAROS_FIRMWARE_PROJECT_DIR)/include" $< $(SOLAROS_FIRMWARE_PROJECT_DIR)/src/services/solar_os_plumb.c -o $@

test: all
	./plumb_test
	./plumb_dispatch_test

clean:
	rm -f $(TESTS)
