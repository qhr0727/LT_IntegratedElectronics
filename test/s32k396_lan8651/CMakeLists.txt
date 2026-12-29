# 复用 UART 模型的 Thumb 装载器、NVIC 和模拟链接脚本。
set(sim_ld "${root}/test/s32k396_uart/sim.ld")
add_executable(lan8651_probe probe.c)
target_include_directories(lan8651_probe PRIVATE ${root}/app)
target_link_libraries(lan8651_probe PRIVATE
    s32k396_spi s32k396_gpio s32k396_hal s32k396_freertos)
target_link_options(lan8651_probe PRIVATE -nostartfiles -T ${sim_ld}
    -Wl,--gc-sections -Wl,-e,probe_init)
set_property(TARGET lan8651_probe APPEND PROPERTY LINK_DEPENDS "${sim_ld}")

# 这些公开函数由模拟器从符号表调用。
foreach(api IN ITEMS hal_platform_get_reset_flags hal_platform_reset
        Spi_GetBaudrate Spi_SetBaudrate Spi_GetStats Spi_GetState
        Spi_Transfer Spi_TransferAsync Spi_Wait Spi_Abort Spi_DeinitHardware
        Gpio_Read Gpio_Write Gpio_DisableInterrupt Gpio_EnableInterrupt Gpio_DeinitHardware)
    target_link_options(lan8651_probe PRIVATE -Wl,-u,${api})
endforeach()
add_test(NAME s32k396_lan8651_registers COMMAND ${HOST_PYTHON} -B
    ${CMAKE_CURRENT_SOURCE_DIR}/run.py ${CMAKE_OBJCOPY} ${CMAKE_NM} $<TARGET_FILE:lan8651_probe>)
