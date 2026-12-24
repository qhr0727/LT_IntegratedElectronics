/**
 * @file byteorder.h
 * @brief 提供未对齐字节缓冲区的大小端整数读写和主机字节序转换。
 *
 * @par API调用示例
 * @code
 * uint8_t packet[8];
 * uint32_t sequence;
 * uint16_t payload_length;
 *
 * sys_put_le32(sequence, &packet[0]);
 * sys_put_be16(payload_length, &packet[4]);
 *
 * sequence = sys_get_le32(&packet[0]);
 * payload_length = sys_get_be16(&packet[4]);
 * @endcode
 *
 * @par 使用约束
 * - get接口的输入缓冲区必须至少包含函数名所对应的字节数量。
 * - put接口的输出缓冲区必须至少保留函数名所对应的可写空间。
 * - sys_get/sys_put适合协议Buffer和持久化数据，不要求地址自然对齐。
 * - cpu_to和to_cpu接口用于整数变量的字节序转换，不用于直接访问未对齐Buffer。
 */

#ifndef HORIZONTAL_COMMON_BYTEORDER_H_
#define HORIZONTAL_COMMON_BYTEORDER_H_

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/

#include <stdint.h>

/*==================================================================================================
*                               SOURCE FILE VERSION INFORMATION
==================================================================================================*/

/*==================================================================================================
*                                      FILE VERSION CHECKS
==================================================================================================*/

/*==================================================================================================
*                                           CONSTANT-LIKE DEFINES
==================================================================================================*/

/*==================================================================================================
*                                             ENUMS
==================================================================================================*/

/*==================================================================================================
*                                 STRUCTURES AND OTHER TYPEDEFS
==================================================================================================*/

/*==================================================================================================
*                                 GLOBAL VARIABLE DECLARATIONS
==================================================================================================*/

/*==================================================================================================
*                                     FUNCTION PROTOTYPES
==================================================================================================*/

/*==================================================================================================
*                                         INLINE FUNCTIONS
==================================================================================================*/

/**
 * @brief 交换16位整数的字节顺序。
 * @param value 输入值。
 * @return 字节顺序交换后的值。
 */
static inline uint16_t sys_bswap16(uint16_t value)
{
    return __builtin_bswap16(value);
}

/**
 * @brief 交换32位整数的字节顺序。
 * @param value 输入值。
 * @return 字节顺序交换后的值。
 */
static inline uint32_t sys_bswap32(uint32_t value)
{
    return __builtin_bswap32(value);
}

/**
 * @brief 交换64位整数的字节顺序。
 * @param value 输入值。
 * @return 字节顺序交换后的值。
 */
static inline uint64_t sys_bswap64(uint64_t value)
{
    return __builtin_bswap64(value);
}

/**
 * @brief 从可能未对齐的地址读取小端16位整数。
 * @param src 至少包含2字节的输入缓冲区。
 * @return 转换为主机字节序的16位整数。
 */
static inline uint16_t sys_get_le16(const uint8_t src[2])
{
    return ((uint16_t)src[1] << 8) | src[0];
}

/**
 * @brief 从可能未对齐的地址读取小端24位整数。
 * @param src 至少包含3字节的输入缓冲区。
 * @return 转换为主机字节序并存入低24位的整数。
 */
static inline uint32_t sys_get_le24(const uint8_t src[3])
{
    return ((uint32_t)src[2] << 16) | sys_get_le16(src);
}

/**
 * @brief 从可能未对齐的地址读取小端32位整数。
 * @param src 至少包含4字节的输入缓冲区。
 * @return 转换为主机字节序的32位整数。
 */
static inline uint32_t sys_get_le32(const uint8_t src[4])
{
    return ((uint32_t)sys_get_le16(&src[2]) << 16) | sys_get_le16(src);
}

/**
 * @brief 从可能未对齐的地址读取小端40位整数。
 * @param src 至少包含5字节的输入缓冲区。
 * @return 转换为主机字节序并存入低40位的整数。
 */
static inline uint64_t sys_get_le40(const uint8_t src[5])
{
    return ((uint64_t)src[4] << 32) | sys_get_le32(src);
}

/**
 * @brief 从可能未对齐的地址读取小端48位整数。
 * @param src 至少包含6字节的输入缓冲区。
 * @return 转换为主机字节序并存入低48位的整数。
 */
static inline uint64_t sys_get_le48(const uint8_t src[6])
{
    return ((uint64_t)sys_get_le16(&src[4]) << 32) | sys_get_le32(src);
}

/**
 * @brief 从可能未对齐的地址读取小端64位整数。
 * @param src 至少包含8字节的输入缓冲区。
 * @return 转换为主机字节序的64位整数。
 */
static inline uint64_t sys_get_le64(const uint8_t src[8])
{
    return ((uint64_t)sys_get_le32(&src[4]) << 32) | sys_get_le32(src);
}

/**
 * @brief 从可能未对齐的地址读取大端16位整数。
 * @param src 至少包含2字节的输入缓冲区。
 * @return 转换为主机字节序的16位整数。
 */
static inline uint16_t sys_get_be16(const uint8_t src[2])
{
    return ((uint16_t)src[0] << 8) | src[1];
}

/**
 * @brief 从可能未对齐的地址读取大端24位整数。
 * @param src 至少包含3字节的输入缓冲区。
 * @return 转换为主机字节序并存入低24位的整数。
 */
static inline uint32_t sys_get_be24(const uint8_t src[3])
{
    return ((uint32_t)src[0] << 16) | sys_get_be16(&src[1]);
}

/**
 * @brief 从可能未对齐的地址读取大端32位整数。
 * @param src 至少包含4字节的输入缓冲区。
 * @return 转换为主机字节序的32位整数。
 */
static inline uint32_t sys_get_be32(const uint8_t src[4])
{
    return ((uint32_t)sys_get_be16(src) << 16) | sys_get_be16(&src[2]);
}

/**
 * @brief 从可能未对齐的地址读取大端40位整数。
 * @param src 至少包含5字节的输入缓冲区。
 * @return 转换为主机字节序并存入低40位的整数。
 */
static inline uint64_t sys_get_be40(const uint8_t src[5])
{
    return ((uint64_t)src[0] << 32) | sys_get_be32(&src[1]);
}

/**
 * @brief 从可能未对齐的地址读取大端48位整数。
 * @param src 至少包含6字节的输入缓冲区。
 * @return 转换为主机字节序并存入低48位的整数。
 */
static inline uint64_t sys_get_be48(const uint8_t src[6])
{
    return ((uint64_t)sys_get_be16(src) << 32) | sys_get_be32(&src[2]);
}

/**
 * @brief 从可能未对齐的地址读取大端64位整数。
 * @param src 至少包含8字节的输入缓冲区。
 * @return 转换为主机字节序的64位整数。
 */
static inline uint64_t sys_get_be64(const uint8_t src[8])
{
    return ((uint64_t)sys_get_be32(src) << 32) | sys_get_be32(&src[4]);
}

/**
 * @brief 将16位整数按小端格式写入可能未对齐的地址。
 * @param value 主机字节序输入值。
 * @param dst 至少包含2字节的输出缓冲区。
 */
static inline void sys_put_le16(uint16_t value, uint8_t dst[2])
{
    dst[0] = (uint8_t)value;
    dst[1] = (uint8_t)(value >> 8);
}

/**
 * @brief 将低24位按小端格式写入可能未对齐的地址。
 * @param value 仅低24位有效的主机字节序输入值。
 * @param dst 至少包含3字节的输出缓冲区。
 */
static inline void sys_put_le24(uint32_t value, uint8_t dst[3])
{
    sys_put_le16((uint16_t)value, dst);
    dst[2] = (uint8_t)(value >> 16);
}

/**
 * @brief 将32位整数按小端格式写入可能未对齐的地址。
 * @param value 主机字节序输入值。
 * @param dst 至少包含4字节的输出缓冲区。
 */
static inline void sys_put_le32(uint32_t value, uint8_t dst[4])
{
    sys_put_le16((uint16_t)value, dst);
    sys_put_le16((uint16_t)(value >> 16), &dst[2]);
}

/**
 * @brief 将低40位按小端格式写入可能未对齐的地址。
 * @param value 仅低40位有效的主机字节序输入值。
 * @param dst 至少包含5字节的输出缓冲区。
 */
static inline void sys_put_le40(uint64_t value, uint8_t dst[5])
{
    sys_put_le32((uint32_t)value, dst);
    dst[4] = (uint8_t)(value >> 32);
}

/**
 * @brief 将低48位按小端格式写入可能未对齐的地址。
 * @param value 仅低48位有效的主机字节序输入值。
 * @param dst 至少包含6字节的输出缓冲区。
 */
static inline void sys_put_le48(uint64_t value, uint8_t dst[6])
{
    sys_put_le32((uint32_t)value, dst);
    sys_put_le16((uint16_t)(value >> 32), &dst[4]);
}

/**
 * @brief 将64位整数按小端格式写入可能未对齐的地址。
 * @param value 主机字节序输入值。
 * @param dst 至少包含8字节的输出缓冲区。
 */
static inline void sys_put_le64(uint64_t value, uint8_t dst[8])
{
    sys_put_le32((uint32_t)value, dst);
    sys_put_le32((uint32_t)(value >> 32), &dst[4]);
}

/**
 * @brief 将16位整数按大端格式写入可能未对齐的地址。
 * @param value 主机字节序输入值。
 * @param dst 至少包含2字节的输出缓冲区。
 */
static inline void sys_put_be16(uint16_t value, uint8_t dst[2])
{
    dst[0] = (uint8_t)(value >> 8);
    dst[1] = (uint8_t)value;
}

/**
 * @brief 将低24位按大端格式写入可能未对齐的地址。
 * @param value 仅低24位有效的主机字节序输入值。
 * @param dst 至少包含3字节的输出缓冲区。
 */
static inline void sys_put_be24(uint32_t value, uint8_t dst[3])
{
    dst[0] = (uint8_t)(value >> 16);
    sys_put_be16((uint16_t)value, &dst[1]);
}

/**
 * @brief 将32位整数按大端格式写入可能未对齐的地址。
 * @param value 主机字节序输入值。
 * @param dst 至少包含4字节的输出缓冲区。
 */
static inline void sys_put_be32(uint32_t value, uint8_t dst[4])
{
    sys_put_be16((uint16_t)(value >> 16), dst);
    sys_put_be16((uint16_t)value, &dst[2]);
}

/**
 * @brief 将低40位按大端格式写入可能未对齐的地址。
 * @param value 仅低40位有效的主机字节序输入值。
 * @param dst 至少包含5字节的输出缓冲区。
 */
static inline void sys_put_be40(uint64_t value, uint8_t dst[5])
{
    dst[0] = (uint8_t)(value >> 32);
    sys_put_be32((uint32_t)value, &dst[1]);
}

/**
 * @brief 将低48位按大端格式写入可能未对齐的地址。
 * @param value 仅低48位有效的主机字节序输入值。
 * @param dst 至少包含6字节的输出缓冲区。
 */
static inline void sys_put_be48(uint64_t value, uint8_t dst[6])
{
    sys_put_be16((uint16_t)(value >> 32), dst);
    sys_put_be32((uint32_t)value, &dst[2]);
}

/**
 * @brief 将64位整数按大端格式写入可能未对齐的地址。
 * @param value 主机字节序输入值。
 * @param dst 至少包含8字节的输出缓冲区。
 */
static inline void sys_put_be64(uint64_t value, uint8_t dst[8])
{
    sys_put_be32((uint32_t)(value >> 32), dst);
    sys_put_be32((uint32_t)value, &dst[4]);
}

/*==================================================================================================
*                                       FUNCTION-LIKE DEFINES(MACROS)
==================================================================================================*/

#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
#define sys_cpu_to_le16(value) ((uint16_t)(value))
#define sys_cpu_to_le32(value) ((uint32_t)(value))
#define sys_cpu_to_le64(value) ((uint64_t)(value))
#define sys_le16_to_cpu(value) ((uint16_t)(value))
#define sys_le32_to_cpu(value) ((uint32_t)(value))
#define sys_le64_to_cpu(value) ((uint64_t)(value))
#define sys_cpu_to_be16(value) sys_bswap16((uint16_t)(value))
#define sys_cpu_to_be32(value) sys_bswap32((uint32_t)(value))
#define sys_cpu_to_be64(value) sys_bswap64((uint64_t)(value))
#define sys_be16_to_cpu(value) sys_bswap16((uint16_t)(value))
#define sys_be32_to_cpu(value) sys_bswap32((uint32_t)(value))
#define sys_be64_to_cpu(value) sys_bswap64((uint64_t)(value))
#elif defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#define sys_cpu_to_le16(value) sys_bswap16((uint16_t)(value))
#define sys_cpu_to_le32(value) sys_bswap32((uint32_t)(value))
#define sys_cpu_to_le64(value) sys_bswap64((uint64_t)(value))
#define sys_le16_to_cpu(value) sys_bswap16((uint16_t)(value))
#define sys_le32_to_cpu(value) sys_bswap32((uint32_t)(value))
#define sys_le64_to_cpu(value) sys_bswap64((uint64_t)(value))
#define sys_cpu_to_be16(value) ((uint16_t)(value))
#define sys_cpu_to_be32(value) ((uint32_t)(value))
#define sys_cpu_to_be64(value) ((uint64_t)(value))
#define sys_be16_to_cpu(value) ((uint16_t)(value))
#define sys_be32_to_cpu(value) ((uint32_t)(value))
#define sys_be64_to_cpu(value) ((uint64_t)(value))
#else
#error "Unsupported or unknown compiler byte order"
#endif

#endif /* HORIZONTAL_COMMON_BYTEORDER_H_ */
