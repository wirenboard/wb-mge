# Name of test / tests group
TEST_NAME = nv_storage_test

# Project root directory
PROJ_DIR = ../..

# Unit test directory
UNITTEST_DIR = ..

# Source files to be tested
TESTED_SRC += $(PROJ_DIR)/main/nv_storage.c

# Auxiliary source files used in this test
AUX_SRC += mocks/nvs.c
AUX_SRC += $(IDF_PATH)/components/esp_common/src/esp_err_to_name.c

# Include directories
INC += mocks
INC += $(UNITTEST_DIR)
INC += $(UNITTEST_DIR)/mocks
INC += $(PROJ_DIR)/main/
INC += $(IDF_PATH)/components/esp_common/include
INC += $(IDF_PATH)/components/nvs_flash/include/
INC += $(IDF_PATH)/components/esp_partition/include
INC += $(IDF_PATH)/components/spi_flash/include

# List of tests
TEST_LIST = nv_storage_test

# Include base unit test build system
include $(PROJ_DIR)/unittests/build_unittests.mk
