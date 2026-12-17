# Name of test / tests group
TEST_NAME = http_peer_test

# Project root directory
PROJ_DIR = ../..

# Unit test directory
UNITTEST_DIR = ..

# Source files to be checked
TESTED_SRC += $(PROJ_DIR)/main/http_peer.c

# Include directories (order matters: mocks first, so that <sys/socket.h> and <netinet/in.h> are the
# lwIP-shaped stubs and not the headers of the host)
INC += mocks
INC += $(UNITTEST_DIR)
INC += $(UNITTEST_DIR)/mocks
INC += $(PROJ_DIR)/main
INC += $(IDF_PATH)/components/esp_common/include

# List of tests
TEST_LIST = http_peer_test

# Include base unit test build system
include $(PROJ_DIR)/unittests/build_unittests.mk
