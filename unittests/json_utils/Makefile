# Name of test / tests group
TEST_NAME = json_utils_test

# Project root directory
PROJ_DIR = ../..

# Unit test directory
UNITTEST_DIR = ..

# Source files to be checked
TESTED_SRC += $(PROJ_DIR)/main/json_utils.c

# Auxiliary source files used in this test
AUX_SRC += mocks/*.c
AUX_SRC += $(IDF_PATH)/components/json/cJSON/cJSON.c

# The firmware sets the cJSON nesting limit build-wide (top-level CMakeLists.txt); json_utils.c
# refuses to build without it.
DEFS += CJSON_NESTING_LIMIT=16

# Include directories (mocks first to override the ESP-IDF headers)
INC += mocks
INC += $(UNITTEST_DIR)
INC += $(UNITTEST_DIR)/mocks
INC += $(PROJ_DIR)/main
INC += $(IDF_PATH)/components/json/cJSON
INC += $(IDF_PATH)/components/esp_common/include

# List of tests
TEST_LIST = json_utils_test

# Include base unit test build system
include $(PROJ_DIR)/unittests/build_unittests.mk
