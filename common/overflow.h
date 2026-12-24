/**
 * @file overflow.h
 * @brief 提供基于GCC内建能力的安全整数运算接口。
 *
 * @par API调用示例
 * @code
 * size_t end_offset;
 * size_t required_size;
 * uint32_t image_end;
 *
 * if (check_add_overflow(offset, length, &end_offset))
 * {
 *     // 执行调用方定义的溢出处理。
 * }
 *
 * if (check_add_overflow(image_address, image_size, &image_end))
 * {
 *     // 拒绝无效地址范围。
 * }
 *
 * required_size = array_size(element_count, sizeof(element_table[0]));
 * if (required_size == SIZE_MAX)
 * {
 *     // 拒绝无效数组大小。
 * }
 * @endcode
 *
 * @par 使用约束
 * - result必须指向能够保存运算结果的同类型变量。
 * - check系列返回true表示发生溢出，返回false表示结果有效。
 * - size_add、size_mul和array_size发生溢出时统一返回SIZE_MAX。
 */

#ifndef HORIZONTAL_COMMON_OVERFLOW_H_
#define HORIZONTAL_COMMON_OVERFLOW_H_

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/

#include <stdbool.h>
#include <stddef.h>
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
*                                       FUNCTION-LIKE DEFINES(MACROS)
==================================================================================================*/

/**
 * @brief 执行加法并检查结果是否溢出。
 * @param a 第一个加数。
 * @param b 第二个加数。
 * @param result 保存尝试计算结果的有效指针。
 * @return true表示发生溢出，false表示结果有效。
 */
#define check_add_overflow(a, b, result) \
    __builtin_add_overflow((a), (b), (result))

/**
 * @brief 执行减法并检查结果是否溢出。
 * @param a 被减数。
 * @param b 减数。
 * @param result 保存尝试计算结果的有效指针。
 * @return true表示发生溢出，false表示结果有效。
 */
#define check_sub_overflow(a, b, result) \
    __builtin_sub_overflow((a), (b), (result))

/**
 * @brief 执行乘法并检查结果是否溢出。
 * @param a 第一个乘数。
 * @param b 第二个乘数。
 * @param result 保存尝试计算结果的有效指针。
 * @return true表示发生溢出，false表示结果有效。
 */
#define check_mul_overflow(a, b, result) \
    __builtin_mul_overflow((a), (b), (result))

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
 * @brief 对两个size_t值执行饱和加法。
 * @param a 第一个加数。
 * @param b 第二个加数。
 * @return 正常结果；发生溢出时返回SIZE_MAX。
 */
static inline size_t size_add(size_t a, size_t b)
{
    size_t result;

    if (check_add_overflow(a, b, &result))
    {
        return SIZE_MAX;
    }

    return result;
}

/**
 * @brief 对两个size_t值执行饱和乘法。
 * @param a 第一个乘数。
 * @param b 第二个乘数。
 * @return 正常结果；发生溢出时返回SIZE_MAX。
 */
static inline size_t size_mul(size_t a, size_t b)
{
    size_t result;

    if (check_mul_overflow(a, b, &result))
    {
        return SIZE_MAX;
    }

    return result;
}

/**
 * @brief 计算数组所需字节数并在溢出时饱和。
 * @param count 元素数量。
 * @param element_size 单个元素大小。
 * @return 总字节数；发生溢出时返回SIZE_MAX。
 */
static inline size_t array_size(size_t count, size_t element_size)
{
    return size_mul(count, element_size);
}

#endif /* HORIZONTAL_COMMON_OVERFLOW_H_ */
