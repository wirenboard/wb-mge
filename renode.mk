#######################################
# Renode targets
#######################################

# The Renode build is the QEMU build - its defaults chain, the OpenETH sources that CONFIG_ETH_USE_OPENETH selects and
# the IDF patches of qemu-apply-idf-patches - with sdkconfig.renode.extra on top. It has a build directory and an
# sdkconfig of its own, so neither build reconfigures the other's.
RENODE_BUILD_DIR := build/renode
RENODE_SDKCONFIG := sdkconfig.renode_build
RENODE_IDF_PY = CONFIG_ETH_USE_OPENETH=1 $(IDF_PY) -B $(RENODE_BUILD_DIR) -DSDKCONFIG=$(RENODE_SDKCONFIG) \
    -DSDKCONFIG_DEFAULTS="sdkconfig.qemu.minimal;sdkconfig.qemu.extra;sdkconfig.renode.extra"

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

# Virtual seconds renode-boot runs the firmware for.
RENODE_BOOT_SECONDS ?= 20

# The firmware embeds the built frontend (EMBED_TXTFILES in main/CMakeLists.txt): a clean checkout builds it first.
RENODE_FRONTEND := main/frontend/dist/index.html.gz

$(RENODE_FRONTEND):
	@$(MAKE) --no-print-directory build-frontend

build-idf-project-renode: check-idf-pins qemu-apply-idf-patches | $(RENODE_FRONTEND)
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

$(RENODE_PORTABLE_BIN):
	@mkdir -p $(RENODE_DOWNLOADS)
	@curl -fL --retry 3 -o $(RENODE_DOWNLOADS)/renode.tar.gz \
	    https://github.com/renode/renode/releases/download/v$(RENODE_VERSION)/renode-$(RENODE_VERSION).linux-portable.tar.gz
	@tar -xzf $(RENODE_DOWNLOADS)/renode.tar.gz -C $(RENODE_DOWNLOADS)
	@rm -f $(RENODE_DOWNLOADS)/renode.tar.gz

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

.PHONY: build-idf-project-renode renode-create-flash-image renode-create-efuse-image renode-boot
