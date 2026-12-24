/**
 * @file crc.h
 * @brief 提供与硬件无关的CRC软件计算接口。
 *
 * @par 一次性计算示例
 * @code
 * uint32_t image_crc = crc32_ieee(image_data, image_size);
 * uint16_t header_crc = crc16_itu_t(header_data,
 *                                   header_size,
 *                                   UINT16_C(0xFFFF));
 * @endcode
 *
 * @par 分块计算示例
 * @code
 * uint32_t crc = 0U;
 *
 * crc = crc32_ieee_update(first_block, first_block_size, crc);
 * crc = crc32_ieee_update(second_block, second_block_size, crc);
 * @endcode
 *
 * @par 使用约束
 * - len非0时，src必须指向至少len字节的可读数据。
 * - CRC变体名称相近但参数可能不同，协议必须明确Polynomial、Init、RefIn、RefOut和XorOut。
 * - crc32_ieee_update首次调用传入0，后续调用传入上一次返回值。
 * - CRC只能用于检测意外数据错误，不能代替密码学签名或消息认证。
 */

#ifndef HORIZONTAL_COMMON_CRC_H_
#define HORIZONTAL_COMMON_CRC_H_

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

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
*                                       FUNCTION-LIKE DEFINES(MACROS)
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

/**
 * @brief 计算可配置8位CRC。
 * @param src 输入数据；len非0时必须有效。
 * @param len 输入数据长度，单位为字节。
 * @param polynomial 使用的8位多项式；反向模式下应传入反射后的多项式。
 * @param initial_value 初始CRC值，可用于分块连续计算。
 * @param reversed false表示MSB优先，true表示LSB优先。
 * @return 更新后的8位CRC值，不额外执行XorOut。
 */
uint8_t crc8(const uint8_t *src,
             size_t len,
             uint8_t polynomial,
             uint8_t initial_value,
             bool reversed);

/**
 * @brief 计算CRC-8/CCITT，参数为poly=0x07、RefIn=false、RefOut=false。
 * @param src 输入数据；len非0时必须有效。
 * @param len 输入数据长度，单位为字节。
 * @param initial_value 初始CRC值，可用于分块连续计算。
 * @return 更新后的CRC值，不额外执行XorOut。
 * @note 输入"123456789"且初值为0时，结果应为0xF4。
 */
uint8_t crc8_ccitt(const uint8_t *src,
                   size_t len,
                   uint8_t initial_value);

/**
 * @brief 计算MSB优先的可配置16位CRC。
 * @param src 输入数据；len非0时必须有效。
 * @param len 输入数据长度，单位为字节。
 * @param polynomial 使用的16位标准形式多项式。
 * @param initial_value 初始CRC值，可用于分块连续计算。
 * @return 更新后的16位CRC值，不额外执行XorOut。
 */
uint16_t crc16(const uint8_t *src,
               size_t len,
               uint16_t polynomial,
               uint16_t initial_value);

/**
 * @brief 计算LSB优先CRC-16/CCITT，反射多项式为0x8408。
 * @param src 输入数据；len非0时必须有效。
 * @param len 输入数据长度，单位为字节。
 * @param initial_value 初始CRC值，可用于分块连续计算。
 * @return 更新后的CRC值，不额外执行XorOut。
 * @note 输入"123456789"且初值为0xFFFF时，结果应为0x6F91。
 */
uint16_t crc16_ccitt(const uint8_t *src,
                     size_t len,
                     uint16_t initial_value);

/**
 * @brief 计算MSB优先CRC-16/ITU-T，标准多项式为0x1021。
 * @param src 输入数据；len非0时必须有效。
 * @param len 输入数据长度，单位为字节。
 * @param initial_value 初始CRC值，可用于分块连续计算。
 * @return 更新后的CRC值，不额外执行XorOut。
 * @note 输入"123456789"时，初值0对应0x31C3，初值0xFFFF对应0x29B1。
 */
uint16_t crc16_itu_t(const uint8_t *src,
                     size_t len,
                     uint16_t initial_value);

/**
 * @brief 一次性计算CRC-32/IEEE 802.3。
 * @param src 输入数据；len非0时必须有效。
 * @param len 输入数据长度，单位为字节。
 * @return CRC-32/IEEE结果，使用初值和XorOut均为0xFFFFFFFF。
 * @note 输入"123456789"时，结果应为0xCBF43926。
 */
uint32_t crc32_ieee(const uint8_t *src, size_t len);

/**
 * @brief 分块更新CRC-32/IEEE 802.3。
 * @param src 输入数据；len非0时必须有效。
 * @param len 输入数据长度，单位为字节。
 * @param crc 上一次调用返回的CRC；首次调用传入0。
 * @return 更新后的CRC值，可直接作为下一块数据的crc参数。
 */
uint32_t crc32_ieee_update(const uint8_t *src,
                           size_t len,
                           uint32_t crc);

#ifdef __cplusplus
}
#endif

#endif /* HORIZONTAL_COMMON_CRC_H_ */
