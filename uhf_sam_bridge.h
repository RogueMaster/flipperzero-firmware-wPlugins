#pragma once

#include <stdbool.h>

typedef struct Seader Seader;
typedef struct I2CCommand I2CCommand_t;

bool seader_uhf_plugin_handle_i2c_command(Seader* seader, const I2CCommand_t* i2c_command);
