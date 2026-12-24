/**
 * @file hex.h
 * @brief 提供二进制数据与十六进制ASCII文本之间的转换接口。
 *
 * @par API调用示例
 * @code
 * const uint8_t binary[2] = {0x12U, 0xABU};
 * char text[5];
 * uint8_t decoded[2];
 *
 * if (bin2hex(binary, sizeof(binary), text, sizeof(text)) == 4U)
 * {
 *     // text内容为"12ab"。
 * }
 *
 * if (hex2bin(text, 4U, decoded, sizeof(decoded)) == 2U)
 * {
 *     // decoded内容恢复为0x12、0xAB。
 * }
 * @endcode
 */

#ifndef HORIZONTAL_COMMON_HEX_H_
#define HORIZONTAL_COMMON_HEX_H_

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/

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
 * @brief 将一个十六进制ASCII字符转换为4位数值。
 * @param character 字符'0'至'9'、'a'至'f'或'A'至'F'。
 * @param value 保存0至15转换结果的有效指针。
 * @return 转换成功返回0；字符或输出指针无效时返回-1。
 */
int char2hex(char character, uint8_t *value);

/**
 * @brief 将一个4位数值转换为小写十六进制ASCII字符。
 * @param value 有效范围为0至15的输入值。
 * @param character 保存转换结果的有效指针。
 * @return 转换成功返回0；数值或输出指针无效时返回-1。
 */
int hex2char(uint8_t value, char *character);

/**
 * @brief 将二进制Buffer转换为小写十六进制字符串。
 * @param buffer 输入二进制数据；buffer_length非0时必须有效。
 * @param buffer_length 输入数据长度，单位为字节。
 * @param hex 保存十六进制字符串的有效输出Buffer。
 * @param hex_length 输出Buffer容量，至少为buffer_length乘2再加1。
 * @return 成功返回生成字符数，不包含结尾NUL；失败返回0。
 * @note 空输入和失败都会返回0；成功时输出始终以NUL结尾。
 */
size_t bin2hex(const uint8_t *buffer,
               size_t buffer_length,
               char *hex,
               size_t hex_length);

/**
 * @brief 将十六进制ASCII文本转换为二进制数据。
 * @param hex 输入文本，不要求以NUL结尾，字符数量必须为偶数。
 * @param hex_length 待解析字符数量。
 * @param buffer 保存二进制结果的有效输出Buffer。
 * @param buffer_length 输出Buffer容量，至少为hex_length除以2。
 * @return 成功返回生成字节数；字符、长度或Buffer无效时返回0。
 * @note 空输入和失败都会返回0。
 * @note 遇到非法字符时，输出Buffer中位于该字符之前的字节可能已经更新。
 */
size_t hex2bin(const char *hex,
               size_t hex_length,
               uint8_t *buffer,
               size_t buffer_length);

#ifdef __cplusplus
}
#endif

#endif /* HORIZONTAL_COMMON_HEX_H_ */
