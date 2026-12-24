/**
 * @file bitfield.h
 * @brief 提供基于连续掩码的位域提取、构造和修改操作。
 *
 * @par API调用示例
 * @code
 * #define CONTROL_MODE_MASK    GENMASK(6, 4)
 * #define CONTROL_ENABLE_MASK  BIT(0)
 *
 * uint32_t control = FIELD_PREP(CONTROL_MODE_MASK, 3U) |
 *                    FIELD_PREP(CONTROL_ENABLE_MASK, 1U);
 * uint32_t mode = FIELD_GET(CONTROL_MODE_MASK, control);
 *
 * if (FIELD_FIT(CONTROL_MODE_MASK, new_mode))
 * {
 *     FIELD_MODIFY(CONTROL_MODE_MASK, &control, new_mode);
 * }
 * @endcode
 *
 * @par 使用约束
 * - mask必须非0，并且所有置位Bit必须组成连续位域。
 * - FIELD_PREP和FIELD_MODIFY前应使用FIELD_FIT检查运行时输入值。
 * - mask和被操作整数应使用无符号类型，避免有符号移位行为。
 */

#ifndef HORIZONTAL_COMMON_BITFIELD_H_
#define HORIZONTAL_COMMON_BITFIELD_H_

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/

#include <stdbool.h>
#include <stdint.h>

#include "util.h"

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

/**
 * @brief 获取掩码中最低有效置位Bit的位置。
 *
 * @param mask 非0无符号整数掩码。该表达式不得包含副作用。
 *
 * @return 从0开始计数的最低有效置位Bit位置。
 *
 * @note mask为0时，底层__builtin_ctzll行为未定义。
 *
 * @code
 * uint32_t shift = BITFIELD_SHIFT(GENMASK(6, 4));  // 返回4
 * @endcode
 */
#define BITFIELD_SHIFT(mask) \
    ((uint32_t)__builtin_ctzll((unsigned long long)(mask)))

/**
 * @brief 获取连续位域能够保存的最大未移位值。
 *
 * @param mask 非0连续无符号掩码。该表达式不得包含副作用。
 *
 * @return 右对齐后的位域最大值，返回类型与mask类型一致。
 *
 * @code
 * #define MODE_MASK GENMASK(6, 4)
 * uint32_t maximum = FIELD_MAX(MODE_MASK);  // 返回0x7
 * @endcode
 */
#define FIELD_MAX(mask) \
    ((__typeof__(mask))((mask) >> BITFIELD_SHIFT(mask)))

/**
 * @brief 判断未移位输入值是否能够完整放入指定连续位域。
 *
 * @param mask 非0连续无符号掩码。该表达式不得包含副作用。
 * @param value 尚未移位的输入值，例如MODE_MASK对应的模式编号。
 *
 * @return value没有超出位域容量时返回true，否则返回false。
 *
 * @code
 * #define MODE_MASK GENMASK(6, 4)
 * bool valid_7 = FIELD_FIT(MODE_MASK, 7U);  // true
 * bool valid_8 = FIELD_FIT(MODE_MASK, 8U);  // false
 * @endcode
 */
#define FIELD_FIT(mask, value) \
    (((__typeof__(mask))(value) & ~FIELD_MAX(mask)) == 0U)

/**
 * @brief 将未移位输入值编码到指定连续位域的位置。
 *
 * @param mask 非0连续无符号掩码。该表达式不得包含副作用。
 * @param value 尚未移位的输入值；调用前应使用FIELD_FIT检查容量。
 *
 * @return 已完成移位和掩码处理的位域值，返回类型与mask类型一致。
 *
 * @note 返回值只包含mask覆盖的Bit，通常通过按位或组合到完整状态字中。
 *
 * @code
 * #define MODE_MASK   GENMASK(6, 4)
 * #define ENABLE_MASK BIT(0)
 *
 * uint32_t control = FIELD_PREP(MODE_MASK, 3U) |
 *                    FIELD_PREP(ENABLE_MASK, 1U);
 * // control中的Bit[6:4]为3，Bit[0]为1。
 * @endcode
 */
#define FIELD_PREP(mask, value) \
    ((__typeof__(mask))(((__typeof__(mask))(value) << BITFIELD_SHIFT(mask)) & (mask)))

/**
 * @brief 从完整整数中提取指定连续位域并将结果右对齐。
 *
 * @param mask 非0连续无符号掩码。该表达式不得包含副作用。
 * @param value 包含目标位域的完整整数值。
 *
 * @return 去除无关Bit并右移后的位域值，返回类型与mask类型一致。
 *
 * @code
 * #define MODE_MASK GENMASK(6, 4)
 * uint32_t control = UINT32_C(0x00000030);
 * uint32_t mode = FIELD_GET(MODE_MASK, control);  // 返回3
 * @endcode
 */
#define FIELD_GET(mask, value) \
    ((__typeof__(mask))(((__typeof__(mask))(value) & (mask)) >> BITFIELD_SHIFT(mask)))

/**
 * @brief 保留其他Bit，仅修改目标整数中由mask描述的连续位域。
 *
 * @param mask 非0连续无符号掩码。该表达式不得包含副作用。
 * @param pointer 指向待修改无符号整数的有效可写指针，只求值一次。
 * @param value 尚未移位的新位域值；调用前应使用FIELD_FIT检查容量。
 *
 * @return 无返回值。
 *
 * @note mask覆盖范围外的Bit保持不变。
 *
 * @code
 * #define MODE_MASK GENMASK(6, 4)
 * uint32_t control = UINT32_C(0x00000081);
 *
 * if (FIELD_FIT(MODE_MASK, 5U))
 * {
 *     FIELD_MODIFY(MODE_MASK, &control, 5U);
 * }
 * // control中的Bit[6:4]变为5，其余Bit保持原值。
 * @endcode
 */
#define FIELD_MODIFY(mask, pointer, value) \
    do \
    { \
        __typeof__(pointer) field_pointer__ = (pointer); \
        *field_pointer__ = (__typeof__(*field_pointer__)) \
            ((*field_pointer__ & ~(__typeof__(*field_pointer__))(mask)) | \
             FIELD_PREP((mask), (value))); \
    } while (0)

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

#endif /* HORIZONTAL_COMMON_BITFIELD_H_ */
