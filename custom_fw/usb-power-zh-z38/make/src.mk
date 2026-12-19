OUT_DIR += $(SRC_DIR) \
$(SRC_DIR)/patch_sdk

OBJS += \
$(OUT_PATH)$(SRC_DIR)/patch_sdk/flash.o \
$(OUT_PATH)$(SRC_DIR)/patch_sdk/flash_drv.o \
$(OUT_PATH)$(SRC_DIR)/patch_sdk/adc_drv.o \
$(OUT_PATH)$(SRC_DIR)/patch_sdk/random.o \
$(OUT_PATH)$(SRC_DIR)/patch_sdk/hw_drv.o \
$(OUT_PATH)$(SRC_DIR)/patch_sdk/cstartup_8258.o \
$(OUT_PATH)$(SRC_DIR)/main.o \
$(OUT_PATH)$(SRC_DIR)/app_ble.o \
$(OUT_PATH)$(SRC_DIR)/ble_ota.o \
$(OUT_PATH)$(SRC_DIR)/irq.o

$(OUT_PATH)$(SRC_DIR)/%.o: $(PROJECT_PATH)$(SRC_DIR)/%.c
	@echo 'Building file: $<'
	@$(TC32_PATH)tc32-elf-gcc $(GCC_FLAGS) $(INCLUDE_PATHS) -c -o"$@" "$<"

$(OUT_PATH)$(SRC_DIR)/%.o: $(PROJECT_PATH)$(SRC_DIR)/%.S
	@echo 'Building file: $<'
	@$(TC32_PATH)tc32-elf-gcc $(GCC_FLAGS) $(ASM_FLAGS) $(INCLUDE_PATHS) -c -o"$@" "$<"
