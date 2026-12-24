cmake_minimum_required(VERSION 3.20)
project(uart_drivers_test LANGUAGES C)

# 只替换 OS 和底层硬件。公共 HAL 头、驱动、板表和字节环均来自当前源码。
get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(driver "${root}/drivers/uart")
set(ring "${root}/data_struct/ringbuffer")
file(GLOB sources CONFIGURE_DEPENDS "${driver}/*.c" "${driver}/rx/*.c" "${driver}/tx/*.c")

enable_testing()
function(add_uart_tests name board)
    set(target "uart_${name}")
    add_executable(${target} test_uart.c mock_hal.c ${sources} "${ring}/ring_buffer.c")
    target_compile_features(${target} PRIVATE c_std_11)
    target_include_directories(${target} PRIVATE os "${root}/drivers/include"
        "${driver}" "${ring}" "${root}/bsp/hal/include" "${root}/bsp/board/include" "${board}")
    target_compile_definitions(${target} PRIVATE ${ARGN})
    if(CMAKE_C_COMPILER_ID STREQUAL "MSVC")
        target_compile_options(${target} PRIVATE /experimental:c11atomics /utf-8 /W4 /WX)
    elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wconversion -Wshadow -Werror)
    endif()

    # 每个场景在新进程注册，避免为测试给驱动增加清空静态对象的接口。
    set(cases rx_stream rx_stop rx_error rx_rollback rx_probe_error rx_idle rx_active tx_queue tx_busy tx_not_ready
              tx_finish tx_abort tx_release tx_duplicate)
    if(NOT name STREQUAL "board_b")
        list(APPEND cases rx_irq tx_pool tx_queue_control tx_queue_storage)
    endif()
    foreach(scenario IN LISTS cases)
        add_test(NAME "${name}.${scenario}" COMMAND ${target} "${scenario}")
        set_tests_properties("${name}.${scenario}" PROPERTIES TIMEOUT 10)
    endforeach()
endfunction()

add_uart_tests(board_a "${root}/bsp/board/board_a" HAS_IRQ_PORT)
add_uart_tests(board_b "${root}/bsp/board/board_b" USE_BOARD_B)
add_uart_tests(seven "${CMAKE_CURRENT_SOURCE_DIR}/seven" HAS_IRQ_PORT SEVEN_BITS)
