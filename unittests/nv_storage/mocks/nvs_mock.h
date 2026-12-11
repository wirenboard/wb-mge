#pragma once

#include "esp_err.h"

extern int mock_nvs_readwrite_opens;
extern int mock_nvs_erase_all_calls;
extern int mock_nvs_commit_calls;
extern int mock_nvs_open_handles;
extern char mock_nvs_erased_namespace[16];
extern esp_err_t mock_nvs_erase_all_result;

void mock_nvs_reset(void);
void mock_nvs_add_namespace(const char *name);
