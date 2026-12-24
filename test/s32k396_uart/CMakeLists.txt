# 使用交叉编译的正式库生成仅用于仿真的 ELF。所有测试入口均不属于正式 HAL。
find_program(HOST_PYTHON NAMES python python3 REQUIRED NO_CMAKE_FIND_ROOT_PATH)

add_executable(uart_probe probe.c)
target_include_directories(uart_probe PRIVATE ${root}/bsp/board/include ${root}/bsp/board/s32k396_empty)
target_link_libraries(uart_probe PRIVATE s32k396_hal)
target_link_options(uart_probe PRIVATE -Wl,-e,probe)

add_executable(uart_integration integration.c)
target_link_libraries(uart_integration PRIVATE s32k396_uart)
# 保留仅由仿真器直接调用的函数，避免 --gc-sections 在链接时剔除。
target_link_options(uart_integration PRIVATE -Wl,-e,check_init -Wl,-u,vTaskStartScheduler
    -Wl,-u,UartRx_Stop -Wl,-u,UartTx_Submit -Wl,-u,Uart_GetStats)

foreach(t IN ITEMS uart_probe uart_integration)
    target_link_options(${t} PRIVATE -nostartfiles -T ${CMAKE_CURRENT_SOURCE_DIR}/sim.ld
        -Wl,--gc-sections)
    set_property(TARGET ${t} APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/sim.ld")
endforeach()

add_test(NAME s32k396_uart_registers COMMAND ${HOST_PYTHON} -B ${CMAKE_CURRENT_SOURCE_DIR}/run.py
    ${CMAKE_OBJCOPY} ${CMAKE_NM} $<TARGET_FILE:uart_probe> smoke.py)
add_test(NAME s32k396_uart_freertos COMMAND ${HOST_PYTHON} -B ${CMAKE_CURRENT_SOURCE_DIR}/run.py
    ${CMAKE_OBJCOPY} ${CMAKE_NM} $<TARGET_FILE:uart_integration> check_init.py)
