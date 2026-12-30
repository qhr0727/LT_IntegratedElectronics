# 只选用单板仓中的启动代码、时钟与 FreeRTOS，外设均由主仓 HAL 接管。
set(rtd "${board}/RTD")
set(start "${board}/Project_Settings/Startup_Code")
set(ld "${board}/Project_Settings/Linker_Files/linker_flash_s32k396.ld")
set(lan "${root}/app/lan8651")
set(tc6 "${lan}/oa_tc6")
set(lwip "${lan}/lwip")

# 复用应用维护的 lwIP C 文件清单，包括自带的 FreeRTOS sys_arch。
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${lwip}/lwip.mk")
file(STRINGS "${lwip}/lwip.mk" lwip_lines REGEX "^[ \t]*(port|src)/")
string(REGEX MATCHALL "(port|src)/[a-zA-Z0-9_/]+[.]c" lwip_src "${lwip_lines}")
list(TRANSFORM lwip_src PREPEND "${lwip}/")

target_compile_definitions(s32k396_freertos PUBLIC S32K396_LAN_HEAP_BYTES=98304U)
file(GLOB clock_src CONFIGURE_DEPENDS "${rtd}/src/Clock_Ip*.c")
add_executable(s32k396_lan8651
    ${start}/startup_cm7.s ${start}/Vector_Table.s
    ${start}/startup.c ${start}/system.c ${start}/exceptions.c ${start}/nvic.c
    ${clock_src} ${rtd}/src/SchM_Mcu.c ${rtd}/src/Det.c
    ${rtd}/src/OsIf_Interrupts.c ${rtd}/src/OsIf_Timer.c
    ${rtd}/src/OsIf_Timer_System.c ${rtd}/src/OsIf_Timer_System_Internal_Systick.c
    ${board}/generate/src/Clock_Ip_Cfg.c ${board}/generate/src/OsIf_Cfg.c
    ${hal}/hal_platform.c ${root}/src/main.c
    ${root}/app/protocol/board_can.c
    ${root}/app/button/button.c ${root}/app/labs/sensor_report.c
    ${root}/app/jy901s/jy901s.c ${root}/app/jy901s/jy901s_parse.c ${root}/app/jy901s/jy901s_protocol.c
    ${root}/app/sbus/sbus.c ${root}/app/sbus/sbus_parse.c ${root}/app/sbus/sbus_protocol.c
    ${root}/app/cybergear/cybergear.c ${root}/app/cybergear/cybergear_app.c
    ${root}/app/cybergear/cybergear_cli.c
    ${lan}/lan8651_app.c ${lan}/lan8651_cli.c ${lan}/lan8651_protocol.c
    ${tc6}/oa_tc6_port.c ${tc6}/libtc6/tc6.c ${tc6}/libtc6/tc6-regs.c
    ${lwip_src})
set_target_properties(s32k396_lan8651 PROPERTIES SUFFIX ".elf" LINK_DEPENDS "${ld}")
option(S32K396_LAN_DCACHE "为 S32K396 LAN8651 固件开启 M7 数据缓存" ON)
target_compile_definitions(s32k396_lan8651 PRIVATE
    GCC CPU_CORTEX_M7 ENABLE_FPU MPU_ENABLE I_CACHE_ENABLE CONFIG_SENSOR_REPORT_ENABLE=1
    $<$<BOOL:${S32K396_LAN_DCACHE}>:D_CACHE_ENABLE>)
target_compile_options(s32k396_lan8651 PRIVATE
    "$<$<COMPILE_LANGUAGE:ASM>:-x;assembler-with-cpp>"
    "$<$<COMPILE_LANGUAGE:C>:-Wall;-Wextra;-Werror=implicit-function-declaration>")
target_include_directories(s32k396_lan8651 PRIVATE
    ${root}/app/jy901s ${root}/app/sbus
    ${root}/app ${root}/common ${tc6} ${tc6}/libtc6 ${lwip}/port ${lwip}/src/include
    ${board}/board ${board}/generate/include ${rtd}/include ${rtd}/BaseNXP/header
    ${rtd}/BaseNXP/include ${rtd}/Platform/include ${rtd}/Platform/startup/include)
target_link_libraries(s32k396_lan8651 PRIVATE
    s32k396_uart s32k396_can s32k396_gpio s32k396_spi s32k396_hal s32k396_freertos m)
target_link_options(s32k396_lan8651 PRIVATE -nostartfiles --specs=nano.specs --specs=nosys.specs
    -T "${ld}" -Wl,--gc-sections,--print-memory-usage,-Map,s32k396_lan8651.map)
add_custom_command(TARGET s32k396_lan8651 POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:s32k396_lan8651> s32k396_lan8651.hex
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:s32k396_lan8651> s32k396_lan8651.bin
    VERBATIM)
