#######################################
# Renode targets
#######################################

# The Renode build is the QEMU build - its defaults chain, the sources and the QEMU_BUILD define that
# CONFIG_ETH_USE_OPENETH=1 in the environment selects in the CMakeLists, the IDF patches of qemu-apply-idf-patches -
# with sdkconfig.renode.extra on top, which takes the device's partition table and turns OpenETH off for the device's
# Ethernet. With OpenETH off the build also leaves out the QEMU build's mock of the Wi-Fi driver (main/CMakeLists.txt):
# Renode models the ESP32's Wi-Fi, and ESP-IDF's driver runs on it. It has a build directory and an sdkconfig of its
# own, so neither build reconfigures the other's.
RENODE_BUILD_DIR := build/renode
RENODE_SDKCONFIG := sdkconfig.renode_build
RENODE_SDKCONFIG_DEFAULTS := sdkconfig.qemu.minimal sdkconfig.qemu.extra sdkconfig.renode.extra
RENODE_EMPTY :=
RENODE_SPACE := $(RENODE_EMPTY) $(RENODE_EMPTY)
RENODE_IDF_PY = CONFIG_ETH_USE_OPENETH=1 $(IDF_PY) -B $(RENODE_BUILD_DIR) -DSDKCONFIG=$(RENODE_SDKCONFIG) \
    -DSDKCONFIG_DEFAULTS="$(subst $(RENODE_SPACE),;,$(RENODE_SDKCONFIG_DEFAULTS))"

RENODE_FLASH_IMAGE := $(CURDIR)/$(RENODE_BUILD_DIR)/flash.bin
RENODE_EFUSE_IMAGE := $(CURDIR)/$(RENODE_BUILD_DIR)/efuse.bin
RENODE_UART0_LOG := $(CURDIR)/$(RENODE_BUILD_DIR)/uart0.log
RENODE_LOG := $(CURDIR)/$(RENODE_BUILD_DIR)/renode.log

# The factory MAC of the eFuse image: a locally administered unicast address, so it can't clash with a real device.
RENODE_MAC := 02:00:00:00:4d:01

# What renode-boot and renode-run download. Not under build/: build-idf-project-qemu runs idf.py fullclean, which
# empties build/, after a hardware build.
RENODE_DOWNLOADS := $(CURDIR)/.renode

# The ESP32 mask ROM (rev. 3) the boot starts from, as Antmicro publishes it for Renode; the same image as the
# esp32-v3-rom.bin of Espressif's QEMU.
RENODE_ROM := $(RENODE_DOWNLOADS)/esp32-v3-rom.bin
RENODE_ROM_SHA1 := c76e96d5bbab3cf190dbecd777fe84b75256da9e
RENODE_ROM_URL := https://dl.antmicro.com/projects/renode/esp32-v3-rom.bin-s_455722-$(RENODE_ROM_SHA1)

# Renode itself: RENODE_BIN, or the portable release wb-mcu-simulator pins, downloaded (Linux x86_64).
SIMULATOR_ROOT := $(CURDIR)/wb-mcu-simulator/src/wb_mcu_simulator
RENODE_VERSION = $(shell $(SED) -n 's/^RENODE_VERSION = "\(.*\)"$$/\1/p' $(SIMULATOR_ROOT)/runner.py 2>/dev/null)
RENODE_PORTABLE_BIN = $(RENODE_DOWNLOADS)/renode_$(RENODE_VERSION)-portable/renode
RENODE_BIN ?= $(RENODE_PORTABLE_BIN)

# The portable release's Xtensa translation library has no translators for the ESP32's floating-point instructions,
# which Espressif's libphy executes: the firmware takes IllegalInstruction in the PHY initialisation. The library is
# built instead from the sources Renode 1.17.1 pins - renode-infrastructure at RENODE_INFRASTRUCTURE_COMMIT and its tlib
# at RENODE_TLIB_COMMIT - with the one line of simulation/tlib-esp32-fpu.patch, which gives the esp32 core the FPU
# opcode translators, and put into the portable Renode. The build takes git, cmake, make and a host gcc. The rule goes
# away with a Renode release that has antmicro/tlib#49.
RENODE_INFRASTRUCTURE_COMMIT := 137582ff0564c25f0bf3ea24870018c87a66f88c
RENODE_TLIB_COMMIT := c04522a9c886ba743c77a86b0c879103a2ef46d0
RENODE_TLIB_PATCH := $(CURDIR)/simulation/tlib-esp32-fpu.patch
RENODE_XTENSA_DIR := $(RENODE_DOWNLOADS)/xtensa-$(RENODE_INFRASTRUCTURE_COMMIT)
RENODE_XTENSA_LIB := $(RENODE_XTENSA_DIR)/translate-xtensa-le.so
RENODE_CORES_DIR := $(RENODE_XTENSA_DIR)/renode-infrastructure/src/Emulator/Cores

# gvproxy, the user-mode network stack renode-run puts the machine's Ethernet on (containers/gvisor-tap-vsock), Linux
# x86_64.
GVPROXY_VERSION := v0.9.1
GVPROXY_SHA256 := 57130c0ca7f7d26e6980a8065afb097b7081bda81f866c87357b3eb614b8b4e3
GVPROXY_URL := https://github.com/containers/gvisor-tap-vsock/releases/download/$(GVPROXY_VERSION)/gvproxy-linux-amd64
GVPROXY := $(RENODE_DOWNLOADS)/gvproxy-$(GVPROXY_VERSION)

# Virtual seconds renode-boot runs the firmware for.
RENODE_BOOT_SECONDS ?= 20

# The firmware embeds the built frontend (EMBED_TXTFILES in main/CMakeLists.txt): a clean checkout builds it first.
RENODE_FRONTEND := main/frontend/dist/index.html.gz

$(RENODE_FRONTEND):
	@$(MAKE) --no-print-directory build-frontend

# An option that the sdkconfig already has keeps its value whatever the defaults files say: a change of one of them
# reaches the build through a new sdkconfig.
$(RENODE_SDKCONFIG): $(RENODE_SDKCONFIG_DEFAULTS)
	@rm -f $@

build-idf-project-renode: check-idf-pins qemu-apply-idf-patches $(RENODE_SDKCONFIG) | $(RENODE_FRONTEND)
	@echo "Building for Renode (the QEMU build without PSRAM)"
	@$(EIM_ACTIVATE) && $(RENODE_IDF_PY) $(addprefix -D, $(DEFS)) build

renode-create-flash-image: build-idf-project-renode
	@echo "Generating Renode flash image..."
	@$(EIM_ACTIVATE) && cd $(RENODE_BUILD_DIR) && python -m esptool --chip=esp32 merge_bin \
	    --output=$(RENODE_FLASH_IMAGE) --fill-flash-size=4MB @flash_args

renode-create-efuse-image:
	@mkdir -p $(RENODE_BUILD_DIR)
	@python3 $(SIMULATOR_ROOT)/esp32_efuse.py --mac $(RENODE_MAC) $(RENODE_EFUSE_IMAGE)

$(RENODE_ROM):
	@mkdir -p $(dir $@)
	@curl -fL --retry 3 --speed-limit 1024 --speed-time 60 -o $@.tmp $(RENODE_ROM_URL)
	@python3 -c "import hashlib, sys; sys.exit(hashlib.sha1(open('$@.tmp', 'rb').read()).hexdigest() != '$(RENODE_ROM_SHA1)')" \
	    || { rm -f $@.tmp; echo "ERROR: $(RENODE_ROM_URL) is not the ROM of sha1 $(RENODE_ROM_SHA1)"; exit 1; }
	@mv $@.tmp $@

$(GVPROXY):
	@mkdir -p $(dir $@)
	@curl -fL --retry 3 -o $@.tmp $(GVPROXY_URL)
	@python3 -c "import hashlib, sys; sys.exit(hashlib.sha256(open('$@.tmp', 'rb').read()).hexdigest() != '$(GVPROXY_SHA256)')" \
	    || { rm -f $@.tmp; echo "ERROR: $(GVPROXY_URL) is not the gvproxy of sha256 $(GVPROXY_SHA256)"; exit 1; }
	@chmod +x $@.tmp
	@mv $@.tmp $@

$(RENODE_XTENSA_LIB): $(RENODE_TLIB_PATCH)
	@echo "Building Renode's Xtensa translation library with the ESP32 FPU..."
	@rm -rf $(RENODE_XTENSA_DIR)
	@git clone -q --filter=blob:none --no-checkout https://github.com/renode/renode-infrastructure \
	    $(RENODE_XTENSA_DIR)/renode-infrastructure
	@git -C $(RENODE_XTENSA_DIR)/renode-infrastructure sparse-checkout set src/Emulator/Cores
	@git -C $(RENODE_XTENSA_DIR)/renode-infrastructure checkout -q $(RENODE_INFRASTRUCTURE_COMMIT)
	@git clone -q https://github.com/antmicro/tlib $(RENODE_CORES_DIR)/tlib
	@git -C $(RENODE_CORES_DIR)/tlib checkout -q $(RENODE_TLIB_COMMIT)
	@git -C $(RENODE_CORES_DIR)/tlib apply $(RENODE_TLIB_PATCH)
	@$(EIM_ACTIVATE) && cmake -G"Unix Makefiles" -S $(RENODE_CORES_DIR) -B $(RENODE_XTENSA_DIR)/build \
	    -DTARGET_ARCH=xtensa -DTARGET_WORD_SIZE=32 -DHOST_ARCH=i386 -DCMAKE_BUILD_TYPE=Release
	@$(EIM_ACTIVATE) && cmake --build $(RENODE_XTENSA_DIR)/build -j $$(nproc)
	@cp $(RENODE_XTENSA_DIR)/build/tlib/translate-xtensa-le.so $@

# The portable Renode with that library in place of its own. A tree whose Renode is older than the library unpacks the
# release anew.
$(RENODE_PORTABLE_BIN): $(RENODE_XTENSA_LIB)
	@mkdir -p $(RENODE_DOWNLOADS)
	@curl -fL --retry 3 -o $(RENODE_DOWNLOADS)/renode.tar.gz \
	    https://github.com/renode/renode/releases/download/v$(RENODE_VERSION)/renode-$(RENODE_VERSION).linux-portable.tar.gz
	@tar -xzf $(RENODE_DOWNLOADS)/renode.tar.gz -C $(RENODE_DOWNLOADS)
	@rm -f $(RENODE_DOWNLOADS)/renode.tar.gz
	@cp $(RENODE_XTENSA_LIB) $(@D)/platform-lib/linux-x64/translate-xtensa-le.so
	@touch $@

# Boot the Renode build in Renode headless for RENODE_BOOT_SECONDS of virtual time: ROM, the 2nd-stage bootloader and
# the application, with UART0 written to $(RENODE_UART0_LOG) and Renode's own log to $(RENODE_LOG).
renode-boot: renode-create-flash-image renode-create-efuse-image $(RENODE_ROM) $(RENODE_BIN)
	@rm -f $(RENODE_UART0_LOG) $(RENODE_LOG)
	@echo "Booting $(RENODE_FLASH_IMAGE) in Renode for $(RENODE_BOOT_SECONDS) s of virtual time..."
	@$(RENODE_BIN) --disable-gui --plain --port -1 --hide-log \
	    -e 'logFile @$(RENODE_LOG)' \
	    -e '$$rom=@$(RENODE_ROM)' -e '$$flash=@$(RENODE_FLASH_IMAGE)' \
	    -e '$$efuse=@$(RENODE_EFUSE_IMAGE)' -e '$$uart0=@$(RENODE_UART0_LOG)' \
	    -e 'include @$(CURDIR)/simulation/mge.resc' \
	    -e 'emulation RunFor "$(RENODE_BOOT_SECONDS)"' \
	    -e 'quit'
	@echo "UART0: $(RENODE_UART0_LOG)"

# What the machine runs from: the images of the Renode build, the ROM, Renode and gvproxy
renode-prepare: renode-create-flash-image renode-create-efuse-image $(RENODE_ROM) $(RENODE_BIN) $(GVPROXY)

# The command that runs the Renode build in Renode until it is stopped, its Ethernet on a gvproxy network: the firmware
# takes its address by DHCP, the slot's host ports of api_tests/qemu_ports.py on 127.0.0.1 lead to its ports (the web
# interface at HTTP_HOST_PORT). UART0 is shown and written to $(RENODE_UART0_LOG); see simulation/renode_run.py.
# renode-run runs it; api_tests/conftest.py (--renode) reads it from renode-run-command and runs it itself.
RENODE_RUN_COMMAND = python3 $(CURDIR)/simulation/renode_run.py --renode $(RENODE_BIN) --gvproxy $(GVPROXY) \
    --rom $(RENODE_ROM) --flash $(RENODE_FLASH_IMAGE) --efuse $(RENODE_EFUSE_IMAGE) --uart0 $(RENODE_UART0_LOG) \
    --log $(RENODE_LOG) --workdir $(CURDIR)/$(RENODE_BUILD_DIR)

renode-run: renode-prepare
	@$(RENODE_RUN_COMMAND)

renode-run-command:
	@echo '$(RENODE_RUN_COMMAND)'

# Run the API tests (api_tests/) against the Renode build in Renode, as qemu-test runs them against QEMU: one machine
# for the session, which conftest starts with renode-run-command and stops at the end (--renode). PYTEST_ARGS reaches
# pytest. It holds the same lock on this working tree as qemu-test, for the build and the run: one e2e run per tree,
# whichever emulator. The JUnit report: $(RENODE_BUILD_DIR)/test_report.xml.
renode-test:
	$(call run_locked,$(MAKE) --no-print-directory renode-test-locked)

renode-test-locked: renode-prepare
	cd api_tests && $(PYTEST_PYTHON) -m pytest --renode --renode-skip-build \
	    --junitxml=$(CURDIR)/$(RENODE_BUILD_DIR)/test_report.xml $(PYTEST_ARGS)

.PHONY: build-idf-project-renode renode-create-flash-image renode-create-efuse-image renode-boot renode-prepare \
    renode-run renode-run-command renode-test renode-test-locked
