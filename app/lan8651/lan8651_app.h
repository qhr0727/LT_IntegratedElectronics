/** @file lan8651_app.h  LAN8651 10BASE-T1S 网络应用。 */
#ifndef APP_LAN8651_APP_H
#define APP_LAN8651_APP_H

#include <stdbool.h>
#include <stdint.h>
#include "FreeRTOS.h"

typedef struct
{
    uint8_t ip[4];
    uint32_t deviceId;
    uint32_t rxFrames;   /**< 成功交给 lwIP 的帧数。 */
    uint32_t txFrames;   /**< 经 TC6 提交的帧数。 */
    uint32_t rxErrors;   /**< TC6 错误和接收格式错误。 */
    uint32_t rxDrops;    /**< 池耗尽、未完成帧、投递失败等丢帧数。 */
    bool ready;          /**< MAC-PHY 已初始化，网络接口已启动。 */
    bool linkUp;         /**< 最近读取的 PHY 链路状态。 */
    bool plcaSynced;
} Lan8651Status;

/** 调度器启动前调用一次。pdPASS 表示 SPI 绑定成功且网络任务已创建。 */
BaseType_t Lan8651App_Init(void);

/** 任务上下文获取状态，不触发 SPI 操作。 */
void Lan8651App_GetStatus(Lan8651Status *out);

#endif /* APP_LAN8651_APP_H */
