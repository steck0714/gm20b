# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 steck0714
# Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
# Host-side build and test (no hardware needed). Plain C99, no OS dependency.
#   make core   compiles only the MIT part (include/, src/) and proves it does not need power/
#   make test   builds everything, including the GPL-2.0-only power/ module, and runs the fake-hardware test
CC      ?= cc
CFLAGS  ?= -std=c99 -Wall -Wextra -Wpedantic -O2
CORE_SRC = src/gpu.c src/privring.c src/falcon.c src/selftest.c src/dump.c
POWER_SRC = power/power_erista.c

.PHONY: core test clean
core: $(CORE_SRC) include/gm20b.h include/gm20b_regs.h
	@mkdir -p build
	@for f in $(CORE_SRC); do $(CC) $(CFLAGS) -Iinclude -c $$f -o build/$$(basename $$f .c).o || exit 1; done
	@echo "core (MIT) builds without power/"

test: core build/test_host
	./build/test_host

build/test_host: tests/test_host.c $(CORE_SRC) $(POWER_SRC) tools/gm20b_tool.c tools/gm20b_mmio.c $(wildcard include/*.h power/*.h tools/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) -Iinclude -Ipower -Itools -o $@ tests/test_host.c $(CORE_SRC) $(POWER_SRC) tools/gm20b_tool.c tools/gm20b_mmio.c

clean:
	rm -rf build

# ---- front ends (GPL-2.0-only: they link power/ and tools/) ----
TOOL_SRC = tools/gm20b_tool.c tools/gm20b_mmio.c platform/tegra_i2c.c
INC      = -Iinclude -Ipower -Iplatform -Itools
.PHONY: linux
linux: build/gm20b_linux            ## needs root and /dev/mem to RUN; building is harmless
build/gm20b_linux: platform/linux/gm20b_linux.c $(CORE_SRC) $(POWER_SRC) $(TOOL_SRC) $(wildcard include/*.h power/*.h tools/*.h platform/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) $(INC) -o $@ platform/linux/gm20b_linux.c $(CORE_SRC) $(POWER_SRC) $(TOOL_SRC)

# ---- porting template: must compile and run on any host without touching hardware ----
.PHONY: template
template: build/template_stub
	./build/template_stub; test $$? -eq 3 && echo "template ok (stub stops at WRONG_SOC, as it should)"
build/template_stub: platform/template/gm20b_port_template.c $(CORE_SRC) $(POWER_SRC) $(TOOL_SRC) $(wildcard include/*.h power/*.h tools/*.h platform/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) -DGM20B_PORT_STUB $(INC) -o $@ platform/template/gm20b_port_template.c $(CORE_SRC) $(POWER_SRC) $(TOOL_SRC)
