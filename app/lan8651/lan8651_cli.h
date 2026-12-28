/** @file lan8651_cli.h  LAN8651 单会话网络诊断。 */
#ifndef APP_LAN8651_CLI_H
#define APP_LAN8651_CLI_H

#define LAN8651_CLI_PORT 23U

/** @brief 由应用在 lwIP 初始化后启动，仅处理网络诊断和文本回显。 */
void Lan8651Cli_Task(void *argument);

#endif /* APP_LAN8651_CLI_H */
