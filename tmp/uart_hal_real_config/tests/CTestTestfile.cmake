# CMake generated Testfile for 
# Source directory: C:/Users/wuzihao/Desktop/Empty_UART/test/s32k396_uart
# Build directory: C:/Users/wuzihao/Desktop/Empty_UART/tmp/uart_hal_real_config/tests
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test([=[s32k396_uart_registers]=] "D:/pythom_312/python.exe" "-B" "C:/Users/wuzihao/Desktop/Empty_UART/test/s32k396_uart/run.py" "D:/CubeCLT/STM32CubeCLT_1.19.0/GNU-tools-for-STM32/bin/arm-none-eabi-objcopy.exe" "D:/CubeCLT/STM32CubeCLT_1.19.0/GNU-tools-for-STM32/bin/arm-none-eabi-nm.exe" "C:/Users/wuzihao/Desktop/Empty_UART/tmp/uart_hal_real_config/tests/uart_probe" "smoke.py")
set_tests_properties([=[s32k396_uart_registers]=] PROPERTIES  _BACKTRACE_TRIPLES "C:/Users/wuzihao/Desktop/Empty_UART/test/s32k396_uart/CMakeLists.txt;21;add_test;C:/Users/wuzihao/Desktop/Empty_UART/test/s32k396_uart/CMakeLists.txt;0;")
add_test([=[s32k396_uart_freertos]=] "D:/pythom_312/python.exe" "-B" "C:/Users/wuzihao/Desktop/Empty_UART/test/s32k396_uart/run.py" "D:/CubeCLT/STM32CubeCLT_1.19.0/GNU-tools-for-STM32/bin/arm-none-eabi-objcopy.exe" "D:/CubeCLT/STM32CubeCLT_1.19.0/GNU-tools-for-STM32/bin/arm-none-eabi-nm.exe" "C:/Users/wuzihao/Desktop/Empty_UART/tmp/uart_hal_real_config/tests/uart_integration" "check_init.py")
set_tests_properties([=[s32k396_uart_freertos]=] PROPERTIES  _BACKTRACE_TRIPLES "C:/Users/wuzihao/Desktop/Empty_UART/test/s32k396_uart/CMakeLists.txt;23;add_test;C:/Users/wuzihao/Desktop/Empty_UART/test/s32k396_uart/CMakeLists.txt;0;")
