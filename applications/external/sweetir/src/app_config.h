#pragma once

#include <furi.h>
#include <stdbool.h>

/* Sets out_created if the user has just created a new remote. */
bool app_config_load_or_setup(FuriString* out_remote_path, bool* out_created);
bool app_config_prompt_new_remote(FuriString* out_remote_path);
bool app_config_prompt_open_remote(FuriString* out_remote_path);
