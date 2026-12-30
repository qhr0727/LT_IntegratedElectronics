cmake_minimum_required(VERSION 3.20)

# 独立构建时使用 ARM GCC。已有固件可在配置好交叉工具链后 add_subdirectory。
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_SYSTEM_NAME Generic)
    set(CMAKE_SYSTEM_PROCESSOR arm)
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
    if(NOT CMAKE_C_COMPILER)
        set(CMAKE_C_COMPILER arm-none-eabi-gcc)
    endif()
    project(s32k396_uart LANGUAGES C)
endif()

get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(S32K396_BOARD_DIR "${root}/S32K396" CACHE PATH "S32K396 单板仓目录")
set(board "${S32K396_BOARD_DIR}")
set(S32K3_RTD_ROOT "$ENV{S32K3_RTD_ROOT}" CACHE PATH "可选的外部 RTD 7.0.1 设备头目录")
set(device "${board}/RTD/BaseNXP/header")
if(S32K3_RTD_ROOT)
    set(device "${S32K3_RTD_ROOT}/BaseNXP_TS_T40D34M70I1R0/header")
endif()
if(NOT EXISTS "${device}/S32K39_LPSPI.h" OR NOT EXISTS "${board}/FreeRTOS/Source/tasks.c")
    message(FATAL_ERROR "请先在主仓同步 S32K396 单板或指定 S32K396_BOARD_DIR")
endif()

set(hal "${root}/bsp/hal/s32k3/s32k396")
set(os "${board}/FreeRTOS/Source")
set(cpu "${os}/portable/GCC/ARM_CM7/r0p1")
set(driver "${root}/drivers/uart")

add_library(s32k396_cpu INTERFACE)
target_compile_features(s32k396_cpu INTERFACE c_std_11)
target_compile_options(s32k396_cpu INTERFACE
    -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard -ffunction-sections -fdata-sections)
target_link_options(s32k396_cpu INTERFACE -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard)
target_compile_definitions(s32k396_cpu INTERFACE CPU_S32K396)

add_library(s32k396_hal STATIC
    ${hal}/s32k396_port.c
    ${hal}/s32k396_can_platform.c
    ${hal}/s32k396_can_frame.c
    ${hal}/s32k396_can_fifo.c
    ${hal}/hal_can.c
    ${hal}/hal_can_config.c
    ${hal}/hal_can_transfer.c
    ${hal}/hal_can_events.c
    ${hal}/hal_can_irq.c
    ${hal}/hal_dma.c
    ${hal}/hal_gpio.c
    ${hal}/hal_spi_config.c
    ${hal}/hal_spi_transfer.c
    ${hal}/hal_uart_config.c
    ${hal}/hal_uart_manual.c
    ${hal}/hal_uart_poll.c
    ${hal}/hal_uart_transfer.c)
target_include_directories(s32k396_hal PUBLIC ${root}/bsp/hal/include)
target_include_directories(s32k396_hal SYSTEM PRIVATE ${device})
target_link_libraries(s32k396_hal PUBLIC s32k396_cpu)

add_library(s32k396_freertos STATIC
    ${os}/tasks.c ${os}/queue.c ${os}/list.c ${os}/timers.c
    ${os}/croutine.c ${os}/event_groups.c ${os}/stream_buffer.c
    ${cpu}/port.c ${cpu}/mpu_wrappers.c ${cpu}/mru_smp.c
    ${os}/portable/MemMang/heap_4.c ${root}/app/app_freertos/app_freertos.c)
target_include_directories(s32k396_freertos SYSTEM PUBLIC ${root}/app/app_freertos ${board}/generate/include ${os}/include ${cpu})
target_link_libraries(s32k396_freertos PUBLIC s32k396_cpu)

# Empty 的字节环为纯头文件。保留原版窄索引运算，驱动自身仍启用严格转换检查。
add_library(s32k396_ringbuffer INTERFACE)
target_include_directories(s32k396_ringbuffer SYSTEM INTERFACE ${root}/data_struct/ringbuffer)
target_include_directories(s32k396_ringbuffer INTERFACE ${root}/common)

add_library(s32k396_uart STATIC
    ${driver}/uart_hw.c ${driver}/uart_callbacks.c ${driver}/uart_registry.c
    ${driver}/rx/uart_rx.c ${driver}/rx/uart_rx_frontend.c ${driver}/rx/uart_rx_backend.c
    ${driver}/tx/uart_tx.c)
target_include_directories(s32k396_uart PUBLIC ${root}/drivers/include
    PRIVATE ${driver} ${root}/bsp/board/include ${root}/bsp/board/s32k396_empty)
target_link_libraries(s32k396_uart PUBLIC s32k396_freertos s32k396_ringbuffer PRIVATE s32k396_hal)
# 缓冲区宏由调用方展开，链接段属性必须随目标一起传递。
target_compile_definitions(s32k396_uart PUBLIC "UART_DMA_STORAGE=__attribute__((section(\".mcal_bss_no_cacheable\")))")

# 公开帧布局必须由库及其调用者共同选择。板表仍独立决定每条总线允许的协议。
option(CAN_ENABLE_FD "允许 CAN Drivers 使用 64 字节数据区" OFF)
add_library(s32k396_can STATIC
    ${root}/drivers/can/can.c ${root}/drivers/can/can_hw.c
    ${root}/drivers/can/can_callbacks.c ${root}/drivers/can/can_rx.c ${root}/drivers/can/can_tx.c)
target_include_directories(s32k396_can PUBLIC ${root}/drivers/include ${root}/common
    PRIVATE ${root}/bsp/board/include ${root}/bsp/board/s32k396_empty)
target_link_libraries(s32k396_can PUBLIC s32k396_freertos PRIVATE s32k396_hal)
if(CAN_ENABLE_FD)
    target_compile_definitions(s32k396_can PUBLIC CAN_ENABLE_FD=1)
endif()

add_library(s32k396_gpio STATIC ${root}/drivers/gpio/gpio_hw.c)
add_library(s32k396_spi STATIC
    ${root}/drivers/spi/spi.c ${root}/drivers/spi/spi_hw.c ${root}/drivers/spi/spi_callbacks.c)
foreach(t IN ITEMS s32k396_gpio s32k396_spi)
    target_include_directories(${t} PUBLIC ${root}/drivers/include
        PRIVATE ${root}/bsp/board/include ${root}/bsp/board/s32k396_empty)
    target_link_libraries(${t} PUBLIC s32k396_freertos PRIVATE s32k396_hal)
endforeach()

foreach(t IN ITEMS s32k396_hal s32k396_uart s32k396_can s32k396_spi s32k396_gpio)
    target_compile_options(${t} PRIVATE -Wall -Wextra -Wconversion -Wshadow -Wstrict-prototypes -Wmissing-prototypes -Werror)
endforeach()

option(S32K396_UART_TESTS "构建仅用于 Cortex-M7 寄存器模拟的测试程序" OFF)
if(S32K396_UART_TESTS)
    enable_testing()
    add_subdirectory(${root}/test/s32k396_uart tests)
endif()

option(S32K396_LAN_TESTS "构建 SPI 和 GPIO 的 Cortex-M7 寄存器测试" OFF)
if(S32K396_LAN_TESTS)
    enable_testing()
    find_program(HOST_PYTHON NAMES python python3 REQUIRED NO_CMAKE_FIND_ROOT_PATH)
    add_subdirectory(${root}/test/s32k396_lan8651 lan_tests)
endif()

option(S32K396_LAN_FIRMWARE "链接 S32K396 Empty 主仓应用与 LAN8651 Flash 固件" OFF)
if(S32K396_LAN_FIRMWARE)
    set(CMAKE_ASM_COMPILER "${CMAKE_C_COMPILER}")
    enable_language(ASM)
    include(firmware.cmake)
    if(S32K396_LAN_TESTS)
        add_test(NAME s32k396_lan8651_firmware COMMAND ${HOST_PYTHON} -B
            ${root}/test/s32k396_lan8651/network.py ${CMAKE_NM} $<TARGET_FILE:s32k396_lan8651>)
        add_test(NAME s32k396_combined_apps COMMAND ${HOST_PYTHON} -B
            ${root}/test/s32k396_lan8651/combined_apps.py ${CMAKE_NM} $<TARGET_FILE:s32k396_lan8651>)
    endif()
endif()
