cmake_minimum_required(VERSION 3.20)
project(ring_buffer_test LANGUAGES C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# 主机独立构建，确保通用组件不需要板级配置、芯片头文件或 RTOS。
set(ring_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../data_struct/ringbuffer")
add_executable(ring_buffer_test test_ring_buffer.c "${ring_dir}/ring_buffer.c")
target_include_directories(ring_buffer_test PRIVATE "${ring_dir}")
if(MSVC AND CMAKE_C_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(ring_buffer_test PRIVATE /experimental:c11atomics /utf-8 /W4 /WX)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(ring_buffer_test PRIVATE -Wall -Wextra -Wconversion -Wshadow -Werror)
endif()

# 没有 C11 线程库的主机仍可执行边界与 FIFO 对照测试。
find_package(Threads QUIET)
if(Threads_FOUND)
    include(CheckCSourceCompiles)
    set(CMAKE_REQUIRED_LIBRARIES Threads::Threads)
    check_c_source_compiles("#include <threads.h>
        int main(void) { thrd_yield(); return 0; }" HAVE_C11_THREADS)
    unset(CMAKE_REQUIRED_LIBRARIES)
    if(HAVE_C11_THREADS)
        target_link_libraries(ring_buffer_test PRIVATE Threads::Threads)
        target_compile_definitions(ring_buffer_test PRIVATE RING_TEST_THREADS)
    endif()
endif()

enable_testing()
add_test(NAME ring_buffer COMMAND ring_buffer_test)
set_tests_properties(ring_buffer PROPERTIES TIMEOUT 30)
