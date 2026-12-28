/*
 * oa_tc6_port.c
 *
 * libtc6 协议层胶水实现
 * SPI 回调采用同步模式: 传输完成立即 TC6_SpiBufferDone (官方文档允许)
 * 服务泵在互斥锁内执行 回调均在泵调用栈内触发 同步封装无死锁
 */

#include "oa_tc6_port.h"
#include "tc6-conf.h"

#include <string.h>
#include <stdio.h>

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/tcpip.h"

/* TC6 服务期间可能已经处于 tcpip 线程，接收必须投递消息，不能同步重入 linkoutput。 */
_Static_assert(LWIP_TCPIP_CORE_LOCKING_INPUT == 0, "TC6 requires queued tcpip_input");
_Static_assert(ETH_PAD_SIZE == 0, "TC6 frames start with the Ethernet header");

/*------------------------------------------------------------------*/
/* 端口状态                                                          */
/*------------------------------------------------------------------*/
static const oa_tc6_spi_ops_t *port_ops;
static TC6_t *port_inst;
static uint8_t port_ready;

static SemaphoreHandle_t port_mutex;                                        // 保护服务泵与入队
static SemaphoreHandle_t port_irq_sem;                                      // IRQ 回调释放

static volatile uint8_t port_need_service;                                  // OnNeedService 置位

/* TC6 分片直接写入 lwIP 接收池。同时只持有一帧，由 port_mutex 保护。 */
static struct netif *port_netif;
static struct pbuf *port_rx;
static uint16_t port_rx_len;
static TickType_t port_rx_tick;

/* TX 同步发送 */
static uint8_t port_tx_buf[OA_TC6_MAX_FRAME_SIZE];
static volatile uint8_t port_tx_busy;                                       // libtc6 仍持有缓冲引用
static volatile uint8_t port_tx_done;

/* 同步寄存器操作 (互斥锁串行化 单静态上下文) */
static volatile uint8_t port_reg_done;
static uint8_t  port_reg_ok;
static uint32_t port_reg_value;

/* 统计 */
static uint32_t port_tx_frames;
static uint32_t port_rx_frames;
static uint32_t port_rx_errors;
static uint32_t port_rx_drops;
static uint32_t port_spi_errors;                                            // libtc6 释放发送缓冲早于 SPI 完成

static void discard_rx(void)
{
    if(port_rx != NULL)
    {
        pbuf_free(port_rx);
        port_rx = NULL;
        ++port_rx_drops;
    }
    port_rx_len = 0U;
}

/*------------------------------------------------------------------*/
/* 服务泵 须持锁调用，限制持续收包时单次占用互斥锁的时间。             */
/*------------------------------------------------------------------*/
enum { PORT_SERVICE_LIMIT = 16U };

static void port_pump (uint32_t guard)
{
    const uint32_t errors = port_spi_errors;
    /* 丢失帧尾时回收半帧，避免长期占用接收池。 */
    if(port_rx && ((xTaskGetTickCount() - port_rx_tick) >= pdMS_TO_TICKS(100U)))
    {
        discard_rx();
    }
    /* 中断只负责唤醒。超时轮询也必须采样 IRQ，低电平时 libtc6 才会主动读取首块。 */
    bool irq_level = port_ops->irq_level();

    do
    {
        port_need_service = 0;
        if(TC6_Service(port_inst, irq_level))
        {
            /* 本次中断已服务，继续处理队列和剩余接收块，避免 IRQ 常低时重复发送空块。 */
            irq_level = true;
        }
        TC6Regs_CheckTimers();                                              // 驱动初始化重试/PLCA 变更/扩展状态解锁
    } while(port_need_service && (errors == port_spi_errors) && (--guard));
}

/*------------------------------------------------------------------*/
/* libtc6 强制回调                                                   */
/*------------------------------------------------------------------*/
bool TC6_CB_OnSpiTransaction (uint8_t tc6instance, uint8_t *pTx, uint8_t *pRx, uint16_t len, void *pGlobalTag)
{
    int ok;

    (void)pGlobalTag;
    if((NULL == port_ops) || (NULL == port_ops->spi_xfer))
    {
        return false;
    }
    ok = port_ops->spi_xfer(pTx, pRx, len);                                 // 阻塞传输 含片选
    if(0 != ok)
    {
        /* libtc6 在失败时仍处理 RX 缓冲，清除残留数据，避免重复解析旧帧或寄存器值。 */
        memset(pRx, 0, len);
        port_spi_errors ++;
    }
    /* 已接受的同步事务必须完成一次。返回 false 会使 libtc6 回退已经完成的队列。 */
    TC6_SpiBufferDone(tc6instance, (0 == ok));
    return true;
}

void TC6_CB_OnNeedService (TC6_t *pInst, void *pGlobalTag)
{
    (void)pInst; (void)pGlobalTag;
    port_need_service = 1;                                                  // 禁止回调内调 TC6_Service
}

void TC6_CB_OnRxEthernetSlice (TC6_t *pInst, const uint8_t *pRx, uint16_t offset, uint16_t len, void *pGlobalTag)
{
    (void)pInst; (void)pGlobalTag;
    /* TC6 初始化也可能收帧，在 lwIP 完成初始化并绑定网卡前不操作其内存池。 */
    if(port_netif == NULL) { return; }
    if(offset == 0U)
    {
        discard_rx();
        port_rx = pbuf_alloc(PBUF_RAW, OA_TC6_MAX_FRAME_SIZE, PBUF_POOL);
        if(port_rx == NULL) { ++port_rx_drops; }
    }
    /* 首片申请失败或中途丢帧时，忽略后续分片直到下一个帧头。 */
    if(port_rx == NULL) { return; }
    if((pRx == NULL) || (len == 0U) || (offset != port_rx_len) ||
       (((uint32_t)offset + len) > OA_TC6_MAX_FRAME_SIZE) ||
       (pbuf_take_at(port_rx, pRx, len, offset) != ERR_OK))
    {
        ++port_rx_errors;
        discard_rx();
        return;
    }
    port_rx_len += len;
    port_rx_tick = xTaskGetTickCount();
}

void TC6_CB_OnRxEthernetPacket (TC6_t *pInst, bool success, uint16_t len, uint64_t *rxTimestamp, void *pGlobalTag)
{
    (void)pInst; (void)rxTimestamp; (void)pGlobalTag;
    if(port_rx == NULL) { return; }
    if(!success || (len == 0U) || (len != port_rx_len) || (port_netif == NULL))
    {
        ++port_rx_errors;
        discard_rx();
        return;
    }

    /* tcpip_input 成功后 lwIP 接管引用，失败时仍由这里释放。 */
    struct pbuf *frame = port_rx;
    port_rx = NULL;
    port_rx_len = 0U;
    pbuf_realloc(frame, len);
    if(tcpip_input(frame, port_netif) == ERR_OK)
    {
        ++port_rx_frames;
    }
    else
    {
        pbuf_free(frame);
        ++port_rx_drops;
    }
}

void TC6_CB_OnError (TC6_t *pInst, TC6_Error_t err, void *pGlobalTag)
{
    (void)pInst; (void)pGlobalTag;
    port_rx_errors ++;
    discard_rx();
    printf("[TC6] err: %s\r\n", TC6_GetErrorStr(err));
}

/* TC6_CB_OnExtendedStatus 由 tc6-regs.c 实现 此处不定义 */

uint32_t TC6Regs_CB_GetTicksMs (void)
{
    return (uint32_t)pdTICKS_TO_MS(xTaskGetTickCount());
}

void TC6Regs_CB_OnEvent (TC6_t *pInst, TC6Regs_Event_t event, void *pTag)
{
    (void)pInst; (void)pTag;
    printf("[TC6] event: %s\r\n", TC6Regs_GetEventStr(event));
}

/*------------------------------------------------------------------*/
/* 发送/寄存器完成回调 (泵调用栈内触发)                               */
/*------------------------------------------------------------------*/
static void port_on_tx_done (TC6_t *pInst, const uint8_t *pTx, uint16_t len, void *pTag, void *pGlobalTag)
{
    (void)pInst; (void)pTx; (void)len; (void)pTag; (void)pGlobalTag;
    port_tx_done = 1;
    port_tx_busy = 0;                                                       // 缓冲引用释放
}

static void port_on_reg_done (TC6_t *pInst, bool success, uint32_t addr, uint32_t value, void *pTag, void *pGlobalTag)
{
    (void)pInst; (void)addr; (void)pTag; (void)pGlobalTag;
    port_reg_value = value;
    port_reg_ok = success ? 1 : 0;
    port_reg_done = 1;
}

/*------------------------------------------------------------------*/
/* 端口 API                                                          */
/*------------------------------------------------------------------*/
int oa_tc6_port_init (const oa_tc6_spi_ops_t *ops)
{
    if(port_ready)
    {
        return 0;
    }
    if((NULL == ops) || (NULL == ops->spi_xfer) || (NULL == ops->delay_ms) ||
       (NULL == ops->irq_level))
    {
        return -1;
    }
    port_ops = ops;

    if(NULL == port_mutex)
    {
        port_mutex = xSemaphoreCreateMutex();
    }
    if(NULL == port_irq_sem)
    {
        port_irq_sem = xSemaphoreCreateBinary();
    }
    /* 可重试的内存分配完成后，再占用唯一一个 TC6 实例。 */
    if((NULL == port_mutex) || (NULL == port_irq_sem))
    {
        return -1;
    }
    port_inst = TC6_Init(NULL);
    if(NULL == port_inst)
    {
        return -1;
    }
    port_ready = 1;
    return 0;
}

int oa_tc6_regs_init (const uint8_t mac[6], uint8_t plca_enable, uint8_t node_id, uint8_t node_count)
{
    bool ok;
    uint32_t errors;

    if(!port_ready)
    {
        return -1;
    }
    xSemaphoreTake(port_mutex, portMAX_DELAY);
    errors = port_spi_errors;
    /* 硬复位已经清掉芯片配置，不能沿用上次的就绪状态和未收完的帧。 */
    TC6Regs_Reinit(port_inst);
    discard_rx();
    /* TC6Regs_Init 内部同步泵服务 完成软复位/ID校验/AN1760校准/MAC/PLCA/收发使能 */
    ok = TC6Regs_Init(port_inst, NULL, mac, plca_enable ? true : false,
                      node_id, node_count,
                      0, 0x80,                                              // burstCount=0 burstTimer=0x80
                      false, false, false, false);                          // 非混杂 非直通 关时间戳
    if(ok && (errors == port_spi_errors))
    {
        /* 允许整个控制队列依次读改写，最后再处理一次 OnInitDone 回调。 */
        port_pump(2U * REG_OP_ARRAY_SIZE + 1U);
    }
    if((errors != port_spi_errors) || !TC6Regs_GetInitDone(port_inst))
    {
        TC6Regs_Reinit(port_inst);
        ok = false;
    }
    xSemaphoreGive(port_mutex);
    return ok ? 0 : -1;
}

void oa_tc6_set_netif (struct netif *netif)
{
    if(!port_ready) { return; }
    xSemaphoreTake(port_mutex, portMAX_DELAY);
    discard_rx();
    port_netif = netif;
    xSemaphoreGive(port_mutex);
}

int oa_tc6_transmit (const struct pbuf *frame)
{
    uint32_t errors;
    uint8_t sent;

    if(!port_ready || (NULL == frame) || (frame->tot_len == 0U) ||
       (frame->tot_len > OA_TC6_MAX_FRAME_SIZE))
    {
        return -1;
    }
    const uint16_t len = frame->tot_len;
    const TickType_t start = xTaskGetTickCount();
    xSemaphoreTake(port_mutex, portMAX_DELAY);
    if((port_netif == NULL) || port_tx_busy ||
       (pbuf_copy_partial(frame, port_tx_buf, len, 0U) != len))
    {
        xSemaphoreGive(port_mutex);
        return -1;
    }
    errors = port_spi_errors;
    port_tx_busy = 1;
    port_tx_done = 0;
    if(!TC6_SendRawEthernetPacket(port_inst, port_tx_buf, len, 0, port_on_tx_done, NULL))
    {
        port_tx_busy = 0;
        xSemaphoreGive(port_mutex);
        return -1;
    }
    while(!port_tx_done && (errors == port_spi_errors) &&
          ((xTaskGetTickCount() - start) < pdMS_TO_TICKS(1000U)))
    {
        port_pump(PORT_SERVICE_LIMIT);
        if(!port_tx_done && (errors == port_spi_errors))
        {
            xSemaphoreGive(port_mutex);                                     // 锁不跨阻塞等待
            port_ops->delay_ms(1);
            xSemaphoreTake(port_mutex, portMAX_DELAY);
        }
    }
    sent = port_tx_done && (errors == port_spi_errors);
    if(sent)
    {
        port_tx_frames ++;
    }
    xSemaphoreGive(port_mutex);
    return sent ? 0 : -1;                                                   // 超时保持 busy 防缓冲复用
}

bool oa_tc6_set_plca (bool enable, uint8_t node_id, uint8_t node_count)
{
    if(!port_ready) { return false; }
    xSemaphoreTake(port_mutex, portMAX_DELAY);
    const uint32_t errors = port_spi_errors;
    bool ok = TC6Regs_GetInitDone(port_inst) &&
              TC6Regs_SetPlca(port_inst, enable, node_id, node_count);
    if(ok)
    {
        port_pump(PORT_SERVICE_LIMIT);
        ok = (errors == port_spi_errors) && TC6Regs_GetInitDone(port_inst);
    }
    xSemaphoreGive(port_mutex);
    return ok;
}

int oa_tc6_wait_event (uint32_t timeout_ms)
{
    BaseType_t got;

    if(!port_ready)
    {
        return -1;
    }
    got = xSemaphoreTake(port_irq_sem, pdMS_TO_TICKS(timeout_ms));
    xSemaphoreTake(port_mutex, portMAX_DELAY);
    port_pump(PORT_SERVICE_LIMIT);
    xSemaphoreGive(port_mutex);
    return (pdTRUE == got) ? 0 : -1;
}

/*------------------------------------------------------------------*/
/* 同步寄存器访问 回调在泵栈内触发 纯泵循环无需延时                   */
/*------------------------------------------------------------------*/
static int port_reg_sync (uint8_t write, uint32_t addr, uint32_t value, uint32_t *out)
{
    uint32_t guard = 10000;
    uint8_t ok;

    if(!port_ready)
    {
        return -1;
    }
    xSemaphoreTake(port_mutex, portMAX_DELAY);
    const uint32_t errors = port_spi_errors;
    port_reg_done = 0;
    ok = write
        ? TC6_WriteRegister(port_inst, addr, value, true, port_on_reg_done, NULL)
        : TC6_ReadRegister(port_inst, addr, true, port_on_reg_done, NULL);
    if(ok)
    {
        while(!port_reg_done && (--guard))
        {
            port_need_service = 0;
            TC6_Service(port_inst, port_ops->irq_level());
            TC6Regs_CheckTimers();
            if(!port_need_service && !port_reg_done)
            {
                break;                                                      // 无进展可能 防死循环
            }
        }
    }
    ok = (ok && port_reg_done && port_reg_ok && (errors == port_spi_errors));
    if(ok && (NULL != out))
    {
        *out = port_reg_value;
    }
    xSemaphoreGive(port_mutex);
    return ok ? 0 : -1;
}

int oa_tc6_read_reg (uint32_t addr, uint32_t *value)
{
    return port_reg_sync(0, addr, 0, value);
}

int oa_tc6_write_reg (uint32_t addr, uint32_t value)
{
    return port_reg_sync(1, addr, value, NULL);
}

void oa_tc6_get_stats (uint32_t *tx_frames, uint32_t *rx_frames, uint32_t *rx_errors, uint32_t *rx_drops)
{
    taskENTER_CRITICAL();
    if(NULL != tx_frames)  *tx_frames = port_tx_frames;
    if(NULL != rx_frames)  *rx_frames = port_rx_frames;
    if(NULL != rx_errors)  *rx_errors = port_rx_errors;
    if(NULL != rx_drops)   *rx_drops = port_rx_drops;
    taskEXIT_CRITICAL();
}

void oa_tc6_irq_notify (void)
{
    BaseType_t woken = pdFALSE;

    if(NULL != port_irq_sem)
    {
        xSemaphoreGiveFromISR(port_irq_sem, &woken);
        portYIELD_FROM_ISR(woken);
    }
}
