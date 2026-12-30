/**
 * @file cybergear_cli.c
 * @brief 串口助手命令语法。只识别完整命令，固定内存，避免 scanf 浮点库和隐式参数。
 */
#include "cybergear_cli.h"

#include "project_config.h"
#if (CONFIG_CYBERGEAR_ENABLE == 1)

#include <string.h>

/** @brief 命令与手册参数名都允许 ASCII 大小写混用。 */
static char Lower(char c)
{
    return ((c >= 'A') && (c <= 'Z')) ? (char)(c + ('a' - 'A')) : c;
}

static bool Equal(const char *a, const char *b)
{
    while ((*a != '\0') && (Lower(*a) == Lower(*b)))
    {
        ++a;
        ++b;
    }
    return *a == *b;
}

/** @brief 无符号十进制或显式 0x 十六进制。乘法前检查溢出，拒绝空串和多余字符。 */
static bool Number(const char *s, uint32_t *out)
{
    uint32_t base = 10U;
    uint32_t value = 0U;
    if ((s[0] == '0') && (Lower(s[1]) == 'x'))
    {
        base = 16U;
        s += 2;
    }
    if (*s == '\0')
    {
        return false;
    }
    while (*s != '\0')
    {
        const char c = Lower(*s++);
        uint32_t digit;
        if ((c >= '0') && (c <= '9'))
        {
            digit = (uint32_t)(c - '0');
        }
        else if ((base == 16U) && (c >= 'a') && (c <= 'f'))
        {
            digit = (uint32_t)(c - 'a') + 10U;
        }
        else
        {
            return false;
        }
        if (value > (UINT32_MAX - digit) / base)
        {
            return false;
        }
        value = value * base + digit;
    }
    *out = value;
    return true;
}

/** @brief 解析可带符号的普通小数。台架文本限六位整数、六位小数，不接收指数或 NaN。 */
static bool Decimal(const char *s, float *out)
{
    const bool negative = (*s == '-');
    uint32_t whole = 0U, fraction = 0U, divisor = 1U;
    bool dot = false, digit = false;
    if (negative || (*s == '+'))
    {
        ++s;
    }
    while (*s != '\0')
    {
        const char c = *s++;
        if ((c == '.') && !dot)
        {
            dot = true;
            continue;
        }
        if ((c < '0') || (c > '9'))
        {
            return false;
        }
        digit = true;
        if (dot)
        {
            if (divisor >= 1000000U)
            {
                return false;
            }
            fraction = fraction * 10U + (uint32_t)(c - '0');
            divisor *= 10U;
        }
        else
        {
            whole = whole * 10U + (uint32_t)(c - '0');
            if (whole >= 1000000U)
            {
                return false;
            }
        }
    }
    const float value = (float)whole + (float)fraction / (float)divisor;
    *out = negative ? -value : value;
    return digit;
}

/** @brief 参数名和 0x 索引共享同一字典。兼容原说明书的 imit_torque 拼写。 */
static uint16_t Index(const char *name)
{
    uint32_t id;
    if (Number(name, &id))
    {
        return ((id <= UINT16_MAX) && (CyberGear_Describe((uint16_t)id) != NULL)) ?
               (uint16_t)id : 0U;
    }
    if (Equal(name, "imit_torque"))
    {
        return CG_LIMIT_TORQUE;
    }
    const CyberGear_Parameter *p;
    for (size_t i = 0U; (p = CyberGear_At(i)) != NULL; ++i)
    {
        if (Equal(name, p->name))
        {
            return p->index;
        }
    }
    return 0U;
}

static bool Mode(const char *s, float *out)
{
    static const char *const modes[] = {"mit", "position", "speed", "current"};
    for (size_t i = 0U; i < ARRAY_SIZE(modes); ++i)
    {
        if (Equal(s, modes[i]))
        {
            *out = (float)i;
            return true;
        }
    }
    uint32_t value;
    if (!Number(s, &value) || (value > 3U))
    {
        return false;
    }
    *out = (float)value;
    return true;
}

/** @brief 将易记的控制命令转成同一条单参数写入路径，权限和模式由控制任务检查。 */
static bool Parse(char **v, size_t n, CyberGear_Command *cmd)
{
    static const struct { const char *name; CyberGear_Operation op; } simple[] = {
        {"help", CG_CMD_HELP}, {"params", CG_CMD_PARAMS}, {"status", CG_CMD_STATUS},
        {"id", CG_CMD_ID}, {"stop", CG_CMD_STOP}, {"disable", CG_CMD_STOP}
    };
    const char *verb = v[0];
    if (n == 1U)
    {
        for (size_t i = 0U; i < ARRAY_SIZE(simple); ++i)
        {
            if (Equal(verb, simple[i].name))
            {
                cmd->op = simple[i].op;
                return true;
            }
        }
    }
    if ((n == 2U) && Equal(verb, "scope"))
    {
        if (Equal(v[1], "off"))
        {
            cmd->op = CG_CMD_STOP;
            return true;
        }
        cmd->op = CG_CMD_SCOPE;
        return Equal(v[1], "on");
    }
    if (Equal(verb, "enable") && (n <= 2U))
    {
        cmd->op = CG_CMD_ENABLE;
        cmd->argument = 10000U;
        return (n == 1U) || (Number(v[1], &cmd->argument) &&
               (cmd->argument >= 100U) && (cmd->argument <= 60000U));
    }
    if ((n == 2U) && (Equal(verb, "clear") || Equal(verb, "zero")))
    {
        cmd->op = Equal(verb, "clear") ? CG_CMD_CLEAR : CG_CMD_ZERO;
        return Equal(v[1], "confirm");
    }
    if ((n == 3U) && (Equal(verb, "setid") || Equal(verb, "baud")))
    {
        cmd->op = Equal(verb, "setid") ? CG_CMD_SET_ID : CG_CMD_BAUD;
        return Equal(v[2], "confirm") && Number(v[1], &cmd->argument) &&
               (cmd->argument <= ((cmd->op == CG_CMD_SET_ID) ? CYBERGEAR_MAX_ID : 1000U));
    }
    if ((n == 2U) && Equal(verb, "target"))
    {
        cmd->op = CG_CMD_TARGET;
        return Number(v[1], &cmd->argument) && (cmd->argument <= CYBERGEAR_MAX_ID);
    }
    if ((n == 2U) && Equal(verb, "read"))
    {
        cmd->op = CG_CMD_READ;
        cmd->index = Index(v[1]);
        return cmd->index != 0U;
    }
    if ((n == 2U) && Equal(verb, "watch") && Equal(v[1], "off"))
    {
        cmd->op = CG_CMD_WATCH;
        return true;
    }
    if ((n == 3U) && Equal(verb, "watch"))
    {
        cmd->op = CG_CMD_WATCH;
        cmd->index = Index(v[1]);
        return (cmd->index != 0U) && Number(v[2], &cmd->argument) &&
               (cmd->argument >= 20U) && (cmd->argument <= 60000U);
    }
    if ((n == 6U) && Equal(verb, "mit"))
    {
        cmd->op = CG_CMD_MIT;
        return Decimal(v[1], &cmd->motion.position) && Decimal(v[2], &cmd->motion.velocity) &&
               Decimal(v[3], &cmd->motion.kp) && Decimal(v[4], &cmd->motion.kd) &&
               Decimal(v[5], &cmd->motion.torque);
    }
    cmd->op = CG_CMD_WRITE;
    if ((n == 3U) && Equal(verb, "write"))
    {
        cmd->index = Index(v[1]);
    }
    else if (n == 2U)
    {
        if (Equal(verb, "speed"))         { cmd->index = CG_SPD_REF; }
        else if (Equal(verb, "current"))  { cmd->index = CG_IQ_REF; }
        else if (Equal(verb, "position")) { cmd->index = CG_LOC_REF; }
        else if (Equal(verb, "mode"))     { cmd->index = CG_RUN_MODE; }
    }
    if (cmd->index == CG_RUN_MODE)
    {
        return Mode(v[n - 1U], &cmd->value);
    }
    if ((cmd->index == CG_ROTATION) && (strchr(v[n - 1U], '.') != NULL))
    {
        return false;
    }
    return (cmd->index != 0U) && Decimal(v[n - 1U], &cmd->value);
}

CyberGear_ParseResult CyberGear_ParseByte(CyberGear_Line *line, uint8_t byte, CyberGear_Command *cmd)
{
    if ((byte != '\r') && (byte != '\n'))
    {
        if ((line->used >= sizeof(line->text) - 1U) ||
            ((byte != '\t') && ((byte < 32U) || (byte > 126U))))
        {
            line->discard = true;
        }
        else if (!line->discard)
        {
            line->text[line->used++] = (char)byte;
        }
        return CG_PARTIAL;
    }
    line->text[line->used] = '\0';
    line->used = 0U;
    if (line->discard)
    {
        line->discard = false;
        return CG_INVALID;
    }

    /* 原地分词，不保存 UART DMA 的地址，不依赖 strtok 全局状态。 */
    char *tokens[6];
    size_t count = 0U;
    bool start = true;
    for (char *p = line->text; *p != '\0'; ++p)
    {
        if ((*p == ' ') || (*p == '\t'))
        {
            *p = '\0';
            start = true;
        }
        else if (start)
        {
            if (count == ARRAY_SIZE(tokens))
            {
                return CG_INVALID;
            }
            tokens[count++] = p;
            start = false;
        }
    }
    if (count == 0U)
    {
        return CG_PARTIAL;
    }
    *cmd = (CyberGear_Command){0};
    return Parse(tokens, count, cmd) ? CG_COMPLETE : CG_INVALID;
}
#endif /* CONFIG_CYBERGEAR_ENABLE */
