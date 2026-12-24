/**
 * @file mock_can.h
 * @brief 仅供主机测试使用的 FreeRTOS 与 RTD 接口替身。目标固件使用工程内真实头文件。
 * @note 保留驱动访问的字段和状态语义，结构布局不用于验证硬件寄存器或 ABI。
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <assert.h>

#define ALIGNED(n) __declspec(align(n))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define BUILD_ASSERT(e, msg) _Static_assert(e, msg)
#define configNUMBER_OF_CORES 1
#define configMAX_PRIORITIES 20U
#define taskSCHEDULER_NOT_STARTED 0
#define taskSCHEDULER_RUNNING 2
#define portMAX_DELAY UINT32_MAX
#define pdMS_TO_TICKS(ms) (ms)
#define pdFALSE 0
#define pdPASS 1
#define pdFAIL 0
#define portYIELD_FROM_ISR(x) ((void)(x))
#define taskENTER_CRITICAL() ((void)++critical)
#define taskEXIT_CRITICAL() ((void)assert(critical-- > 0))

typedef int BaseType_t;
typedef uint32_t UBaseType_t, TickType_t, StackType_t;
/** @brief 静态队列替身，按元素大小复制接收帧。 */
typedef struct
{
    uint8_t *data;
    size_t capacity, size, first, used;
} StaticQueue_t, *QueueHandle_t;
/** @brief 计数信号量替身，检查任务和中断上下文及容量归还。 */
typedef struct { uint32_t max, count; } StaticSemaphore_t, *SemaphoreHandle_t;
SemaphoreHandle_t xSemaphoreCreateCountingStatic(uint32_t max, uint32_t count, StaticSemaphore_t *s);
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t ticks);
BaseType_t xSemaphoreGive(SemaphoreHandle_t s);
BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t s, BaseType_t *woken);
#define uxSemaphoreGetCount(s) ((s)->count)
#define vSemaphoreDelete(s) ((s)->max = 0U)
/** @brief 用纤程保存阻塞点，使测试能够继续执行同一任务的读取循环。 */
typedef struct
{
    void (*entry)(void *);
    void *arg;
    void *fiber;
} StaticTask_t, *TaskHandle_t;
extern int critical, scheduler, inIsr;
extern TaskHandle_t currentTask;
#define xTaskGetSchedulerState() (scheduler)
#define xPortIsInsideInterrupt() (inIsr)
#define xTaskGetCurrentTaskHandle() (currentTask)
TaskHandle_t xTaskCreateStatic(void (*fn)(void *), const char *name, size_t depth,
                              void *arg, UBaseType_t priority, StackType_t *stack, StaticTask_t *task);
void vTaskDelete(TaskHandle_t task);
void vTaskSuspend(TaskHandle_t task);
void vTaskDelay(TickType_t ticks);
QueueHandle_t xQueueCreateStatic(size_t count, size_t size, uint8_t *data, StaticQueue_t *q);
BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t ticks);
BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t ticks);
BaseType_t xQueueSendFromISR(QueueHandle_t q, const void *item, BaseType_t *woken);
void vQueueDelete(QueueHandle_t q);

#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
typedef uint8_t uint8;
typedef uint32_t uint32;
typedef struct {
    struct { void *pMBmessage; bool isPolling; } enhancedFifoOutput;
} Flexcan_Ip_StateType;
typedef enum {
    FLEXCAN_EVENT_ENHANCED_RXFIFO_COMPLETE, FLEXCAN_EVENT_ENHANCED_RXFIFO_WATERMARK,
    FLEXCAN_EVENT_ENHANCED_RXFIFO_OVERFLOW, FLEXCAN_EVENT_ENHANCED_RXFIFO_UNDERFLOW,
    FLEXCAN_EVENT_TX_COMPLETE, FLEXCAN_EVENT_BUSOFF, FLEXCAN_EVENT_ERROR
} Flexcan_Ip_EventType;
typedef enum { FLEXCAN_STATUS_SUCCESS, FLEXCAN_STATUS_BUSY, FLEXCAN_STATUS_ERROR } Flexcan_Ip_StatusType;
enum { FLEXCAN_MSG_ID_STD, FLEXCAN_MSG_ID_EXT };
enum { FLEXCAN_IP_INT_BUSOFF, FLEXCAN_IP_INT_ERR, FLEXCAN_IP_INT_RX_WARNING, FLEXCAN_IP_INT_TX_WARNING };
enum { FLEXCAN_NORMAL_MODE, FLEXCAN_RXFIFO_USING_INTERRUPTS, FLEXCAN_IP_ENHANCED_RX_FIFO_ONE_ID_FILTER };
enum { FlexCAN0_0_IRQn, FlexCAN0_1_IRQn };
#define FLEXCAN_IP_BUSOFF_RECOVERY_U32 4U
#define FLEXCAN_IP_MB_EDL_MASK 0x80000000U
#define FLEXCAN_IP_CS_IDE_MASK 0x200000U
#define FLEXCAN_IP_CS_RTR_MASK 0x100000U
#define FLEXCAN_IP_ESR1_FLTCONF_BUS_OFF 0x20U
typedef struct {
    uint32_t max_num_mb, num_enhanced_std_id_filters, num_enhanced_ext_id_filters, ctrlOptions;
    bool fd_enable, is_rx_fifo_needed, is_enhanced_rx_fifo_needed;
    int transfer_type, flexcanMode;
    void (*Callback)(uint8, Flexcan_Ip_EventType, uint32, const Flexcan_Ip_StateType *);
    void (*ErrorCallback)(uint8, Flexcan_Ip_EventType, uint32, const Flexcan_Ip_StateType *);
} Flexcan_Ip_ConfigType;
typedef struct {
    int filterType;
    bool isExtendedFrame, rtr1, rtr2;
    uint32_t id1, id2;
} Flexcan_Ip_EnhancedIdTableType;
typedef struct {
    int msg_id_type;
    uint8_t data_length;
    bool is_remote, is_polling;
} Flexcan_Ip_DataInfoType;
typedef struct { uint32_t cs, msgId; uint8_t data[64], dataLen; } Flexcan_Ip_MsgBuffType;
/* 测试可修改模拟 CT 配置以覆盖配置不一致的路径，正式工程中的配置由 CT 生成。 */
extern Flexcan_Ip_ConfigType FlexCAN_Config0;
extern Flexcan_Ip_StateType FlexCAN_State0;
void IntCtrl_Ip_DisableIrq(int irq);
void IntCtrl_Ip_EnableIrq(int irq);
void IntCtrl_Ip_ClearPending(int irq);
int FlexCAN_Ip_Init(uint8 instance, Flexcan_Ip_StateType *state, const Flexcan_Ip_ConfigType *config);
int FlexCAN_Ip_ConfigEnhancedRxFifo(uint8 instance, const Flexcan_Ip_EnhancedIdTableType *table);
int FlexCAN_Ip_SetErrorInt(uint8 instance, int type, bool enable);
int FlexCAN_Ip_RxFifo(uint8 instance, Flexcan_Ip_MsgBuffType *buffer);
int FlexCAN_Ip_SetStartMode(uint8 instance);
int FlexCAN_Ip_DisableInterrupts(uint8 instance);
int FlexCAN_Ip_Deinit(uint8 instance);
uint32_t FlexCAN_Ip_GetErrorStatus(uint8 instance);
Flexcan_Ip_StatusType FlexCAN_Ip_Send(uint8 instance, uint8 mb, const Flexcan_Ip_DataInfoType *info,
                                      uint32_t id, const uint8_t *data);
int FlexCAN_Ip_GetTransferStatus(uint8 instance, uint8 mb);
