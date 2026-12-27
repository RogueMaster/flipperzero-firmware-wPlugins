#pragma once

#include <furi.h>
#include <stdbool.h>

bool app_config_load_or_setup(FuriString* out_remote_path);
bool app_config_prompt_new_remote(FuriString* out_remote_path);
bool app_config_prompt_open_remote(FuriString* out_remote_path);
