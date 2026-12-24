/**
 * @file can_bench.h
 * @brief S32K396 单核 CAN0 台架应用，状态通过 UART1 的周期报告发布。
 */
#ifndef APP_CAN_BENCH_H
#define APP_CAN_BENCH_H

#include <stddef.h>

/** @brief 在调度器启动前注册三个订阅者和验收任务，失败时保留串口诊断。 */
void CanBench_Init(void);

/**
 * @brief 在任务中取一次收发、分发和异常统计。
 * @param[out] text 存放含 CRLF 的状态行。
 * @param[in] size 可写字节数，包含末尾的空字符。
 * @return 成功返回不含空字符的字节数，格式化失败或缓冲区不足返回 0。
 */
size_t CanBench_Format(char *text, size_t size);

#endif /* APP_CAN_BENCH_H */
