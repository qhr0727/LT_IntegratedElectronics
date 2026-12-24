/**
 * @file s32k396_can_frame.c
 * @brief FlexCAN 的 DLC、标准/扩展 ID、帧属性与消息 RAM 字节序。
 */
#include "s32k396_can_frame.h"

#define CS_RTR (1UL << 20)
#define CS_SRR (1UL << 22)
#define CS_ESI (1UL << 29)
#define CS_BRS (1UL << 30)
#define CS_FD  (1UL << 31)

static const uint8_t s_bytes[16] = {0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U,
                                    8U, 12U, 16U, 20U, 24U, 32U, 48U, 64U};

hal_status_t S32_CanEncode(const hal_can_frame_t *frame, hal_can_protocol_t protocol,
                           uint8_t capacity, uint32_t *cs)
{
    if ((frame == NULL) || (frame->len > capacity) ||
        ((frame->id_type != HAL_CAN_ID_STANDARD) && (frame->id_type != HAL_CAN_ID_EXTENDED)) ||
        (frame->id > ((frame->id_type == HAL_CAN_ID_STANDARD) ? HAL_CAN_STD_ID_MAX : HAL_CAN_EXT_ID_MAX)))
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    uint32_t control = S32_CAN_CODE(12U);
    if (frame->id_type == HAL_CAN_ID_EXTENDED)
    {
        control |= S32_CAN_IDE | CS_SRR;
    }
    switch (frame->type)
    {
        case HAL_CAN_FRAME_CLASSIC_REMOTE:
            /* RTR 发送完成后原 TX MB 自动切换为应答接收 MB，不能保证既有路由。 */
            return (frame->len <= 8U) ? HAL_STATUS_NOT_SUPPORTED : HAL_STATUS_INVALID_PARAM;
        case HAL_CAN_FRAME_CLASSIC_DATA:
            if (frame->len > 8U) { return HAL_STATUS_INVALID_PARAM; }
            break;
        case HAL_CAN_FRAME_FD:
        case HAL_CAN_FRAME_FD_BRS:
            if ((protocol == HAL_CAN_CLASSIC) ||
                ((frame->type == HAL_CAN_FRAME_FD_BRS) && (protocol != HAL_CAN_FD_BRS)))
            {
                return HAL_STATUS_INVALID_PARAM;
            }
            control |= CS_FD;
            if (frame->type == HAL_CAN_FRAME_FD_BRS) { control |= CS_BRS; }
            break;
        default:
            return HAL_STATUS_INVALID_PARAM;
    }
    for (uint32_t dlc = 0U; dlc < 16U; ++dlc)
    {
        if (frame->len == s_bytes[dlc])
        {
            *cs = control | (dlc << 16);
            return HAL_STATUS_OK;
        }
    }
    return HAL_STATUS_INVALID_PARAM;
}

void S32_CanLoadTx(volatile uint32_t *mb, const hal_can_frame_t *frame, uint32_t cs)
{
    mb[0] = S32_CAN_TX_IDLE;
    mb[1] = ((cs & S32_CAN_IDE) != 0U) ? frame->id : (frame->id << 18);
    /* 一个数据字的首字节位于 31:24。尾字只读取有效字节。 */
    for (uint32_t i = 0U; i < frame->len; i += 4U)
    {
        uint32_t word = 0U;
        for (uint32_t j = 0U; (j < 4U) && (i + j < frame->len); ++j)
        {
            word |= (uint32_t)frame->data[i + j] << (24U - 8U * j);
        }
        mb[2U + i / 4U] = word;
    }
    mb[0] = cs;
}

hal_status_t S32_CanDecode(uint32_t cs, uint32_t id, volatile const uint32_t *data,
                           uint8_t capacity, bool timestamp, hal_can_frame_t *frame)
{
    const bool fd = (cs & CS_FD) != 0U;
    const bool remote = (cs & CS_RTR) != 0U;
    const uint32_t dlc = (cs >> 16) & 15U;
    const uint8_t length = (!fd && (dlc > 8U)) ? 8U : s_bytes[dlc];
    if ((length > capacity) || (fd && remote))
    {
        return HAL_STATUS_ERROR;
    }

    hal_can_frame_t result = {0};
    result.id_type = ((cs & S32_CAN_IDE) != 0U) ? HAL_CAN_ID_EXTENDED : HAL_CAN_ID_STANDARD;
    result.id = (result.id_type == HAL_CAN_ID_STANDARD)
              ? ((id >> 18) & HAL_CAN_STD_ID_MAX) : (id & HAL_CAN_EXT_ID_MAX);
    result.len = length;
    result.esi = fd && ((cs & CS_ESI) != 0U);
    result.timestamp_valid = timestamp;
    result.timestamp = timestamp ? (cs & 0xFFFFU) : 0U;
    if (fd)
    {
        result.type = ((cs & CS_BRS) != 0U) ? HAL_CAN_FRAME_FD_BRS : HAL_CAN_FRAME_FD;
    }
    else
    {
        result.type = remote ? HAL_CAN_FRAME_CLASSIC_REMOTE : HAL_CAN_FRAME_CLASSIC_DATA;
    }
    if (!remote)
    {
        for (uint32_t i = 0U; i < length; i += 4U)
        {
            const uint32_t word = data[i / 4U];
            for (uint32_t j = 0U; (j < 4U) && (i + j < length); ++j)
            {
                result.data[i + j] = (uint8_t)(word >> (24U - 8U * j));
            }
        }
    }
    *frame = result;
    return HAL_STATUS_OK;
}
