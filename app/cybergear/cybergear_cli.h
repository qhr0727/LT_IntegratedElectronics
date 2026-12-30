/**
 * @file cybergear_cli.h
 * @brief UART 文本分行和语法解析。解析器不持有硬件资源，不发送 CAN。
 */
#ifndef CYBERGEAR_CLI_H
#define CYBERGEAR_CLI_H

#include "cybergear.h"

typedef enum
{
    CG_CMD_HELP, CG_CMD_PARAMS, CG_CMD_STATUS, CG_CMD_TARGET, CG_CMD_ID,
    CG_CMD_STOP, CG_CMD_CLEAR, CG_CMD_ZERO, CG_CMD_SET_ID, CG_CMD_BAUD,
    CG_CMD_READ, CG_CMD_WRITE, CG_CMD_ENABLE, CG_CMD_MIT, CG_CMD_WATCH, CG_CMD_SCOPE
} CyberGear_Operation;

typedef struct
{
    CyberGear_Operation op;
    uint16_t index;                /**< 请求参数，0 用于关闭 watch。 */
    uint32_t argument;             /**< 目标地址、kbit/s 或时间 ms，由 op 决定。 */
    float value;
    CyberGear_Motion motion;
} CyberGear_Command;

typedef struct
{
    char text[96];
    size_t used;
    bool discard;
} CyberGear_Line;

typedef enum { CG_PARTIAL, CG_COMPLETE, CG_INVALID } CyberGear_ParseResult;

/**
 * @brief 消费一个字节。line 初始清零，跨 UART DMA 分段保留。
 * @return 只在 CR/LF 完成一行时报告成功或错误。空行及 CRLF 的第二个分隔符跳过。
 * @note 仅 CG_COMPLETE 时 cmd 有效。二进制和超长输入丢弃整行，禁止执行截断后的前缀。
 */
CyberGear_ParseResult CyberGear_ParseByte(CyberGear_Line *line, uint8_t byte, CyberGear_Command *cmd);

#endif /* CYBERGEAR_CLI_H */
