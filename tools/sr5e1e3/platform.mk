include driver_code/platform.mk

$(PARENT_APP_OBJS): private C_DEFS += CONFIG_SENSOR_REPORT_ENABLE=1

# 台架统计任务剩余栈空间，内核与调用者应使用相同的 FreeRTOS 配置。
$(TARGET_BUILD_DIR)/FreeRTOS/Source/tasks.o $(TARGET_BUILD_DIR)/app/labs/lab_test.o: private C_DEFS += INCLUDE_uxTaskGetStackHighWaterMark=1
$(TARGET_BUILD_DIR)/FreeRTOS/Source/tasks.o: $(PLATFORM_MK)

# 仅运行核 1。启动时会清零两块 SRAM，启用独立核 2 固件前须重新分区。
ifeq ($(CONFIG_TARGET_CORE),core1)
SR5E1_LINK_DIR := $(COMMON_ROOT)/tools/sr5e1e3
LINKER_SCRIPT_INCS := $(SR5E1_LINK_DIR) $(LINKER_SCRIPT_INCS)
LINKER_SCRIPT_DEFS := $(filter-out EMBED_RAM=%,$(LINKER_SCRIPT_DEFS)) EMBED_RAM=single_core_ram
$(TARGET_BUILD_DIR)/$(LINKER_SCRIPT_NAME): $(PLATFORM_MK) $(LINKER_SCRIPT_SOURCE) \
    $(SR5E1_LINK_DIR)/memory_map.ld $(PROJECT_COMMON_DIR)/rsc/$(CONFIG_DEVICE)/memory_map.ld
endif

# 两层平台配置的修改都触发增量编译。
$(PARENT_PORT_OBJS) $(SDK_DMA_OBJ) $(addprefix $(TARGET_BUILD_DIR)/,$(PLATFORM_SRCS:.c=.o) $(PORTABLE_SRCS:.c=.o)): driver_code/platform.mk
