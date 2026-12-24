/**
 * @file util.h
 * @brief 提供嵌入式C工程常用的断言和数值工具宏。
 *
 * @par API调用示例
 * @code
 * static const uint8_t lookup_table[] = {1U, 2U, 3U, 4U};
 * uint32_t status = BIT(3) | BIT(1);
 * size_t count = ARRAY_SIZE(lookup_table);
 * uint32_t blocks = DIV_ROUND_UP(payload_size, block_size);
 * uint32_t aligned = ROUND_UP(payload_size, 8U);
 * uint32_t limited = CLAMP(input, minimum, maximum);
 *
 * BUILD_ASSERT(sizeof(uint32_t) == 4U, "uint32_t width mismatch");
 * ASSERT(count > 0U);
 * ASSERT_MSG(block_size != 0U, "block_size must not be zero");
 * @endcode
 *
 * @par 使用约束
 * - BIT和GENMASK的位号必须位于目标类型的有效范围内。
 * - MIN、MAX、CLAMP、ROUND_UP等宏的参数不得包含自增或函数调用等副作用。
 * - DIV_ROUND_UP和ROUND系列宏的除数或对齐值必须非0。
 * - 需要检查运行时算术溢出时，应使用overflow.h提供的接口。
 */

#ifndef HORIZONTAL_COMMON_UTIL_H_
#define HORIZONTAL_COMMON_UTIL_H_

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#include "project_compiler.h"

/*==================================================================================================
*                               SOURCE FILE VERSION INFORMATION
==================================================================================================*/

/*==================================================================================================
*                                      FILE VERSION CHECKS
==================================================================================================*/

/*==================================================================================================
*                                           CONSTANT-LIKE DEFINES
==================================================================================================*/

#define BITS_PER_BYTE       (CHAR_BIT)
#define BITS_PER_LONG       ((uint32_t)(sizeof(unsigned long) * CHAR_BIT))
#define BITS_PER_LONG_LONG  ((uint32_t)(sizeof(unsigned long long) * CHAR_BIT))

/*==================================================================================================
*                                       FUNCTION-LIKE DEFINES(MACROS)
==================================================================================================*/

/** @brief 生成32位单Bit掩码，n必须小于32。 */
#define BIT(n)      (UINT32_C(1) << (n))

/** @brief 生成64位单Bit掩码，n必须小于64。 */
#define BIT64(n)    (UINT64_C(1) << (n))

/** @brief 生成低n位为1的32位掩码，n的有效范围为0至32。 */
#define BIT_MASK(n) \
    ((uint32_t)(((n) == 0U) ? UINT32_C(0) : \
    (((n) >= 32U) ? UINT32_MAX : (UINT32_MAX >> (32U - (n))))))

/** @brief 生成低n位为1的64位掩码，n的有效范围为0至64。 */
#define BIT64_MASK(n) \
    ((uint64_t)(((n) == 0U) ? UINT64_C(0) : \
    (((n) >= 64U) ? UINT64_MAX : (UINT64_MAX >> (64U - (n))))))

/** @brief 生成位区间[low, high]为1的32位连续掩码。 */
#define GENMASK(high, low) \
    ((uint32_t)((UINT32_MAX << (low)) & (UINT32_MAX >> (31U - (high)))))

/** @brief 生成位区间[low, high]为1的64位连续掩码。 */
#define GENMASK64(high, low) \
    ((uint64_t)((UINT64_MAX << (low)) & (UINT64_MAX >> (63U - (high)))))

/** @brief 条件为真时结果为0，条件为假时触发编译错误。 */
#define ZERO_OR_COMPILE_ERROR(condition) \
    ((int)sizeof(char[1 - (2 * !(condition))]) - 1)

#define UTIL_IS_ARRAY(array) \
    (!__builtin_types_compatible_p(__typeof__(array), __typeof__(&(array)[0])))

#define UTIL_TYPES_COMPATIBLE(a, b) \
    (__builtin_types_compatible_p(__typeof__(a), __typeof__(b)))

/** @brief 获取数组元素数量；传入指针时触发编译错误。 */
#define ARRAY_SIZE(array) \
    ((size_t)((sizeof(array) / sizeof((array)[0])) + \
    ZERO_OR_COMPILE_ERROR(UTIL_IS_ARRAY(array))))

/**
 * @brief 通过成员指针获取包含该成员的结构体指针。
 * @param pointer 指向type结构体中member成员的有效指针。
 * @param type 包含member成员的完整结构体类型。
 * @param member pointer所指向的结构体成员名称。
 * @return 包含该成员的type结构体指针。
 */
#define CONTAINER_OF(pointer, type, member) \
    ((type *)((uint8_t *)(pointer) - offsetof(type, member)))

/**
 * @brief 通过只读成员指针获取包含该成员的只读结构体指针。
 * @param pointer 指向type结构体中member成员的有效只读指针。
 * @param type 包含member成员的完整结构体类型。
 * @param member pointer所指向的结构体成员名称。
 * @return 包含该成员的只读type结构体指针。
 */
#define CONTAINER_OF_CONST(pointer, type, member) \
    ((const type *)((const uint8_t *)(pointer) - offsetof(type, member)))

#define UTIL_CONCAT_INNER(left, right) left##right
#define UTIL_CONCAT(left, right)       UTIL_CONCAT_INNER(left, right)

/**
 * @brief C99兼容的编译期断言。
 * @param condition 编译期常量表达式；为假时生成负长度数组并使编译失败。
 * @param message 断言说明，C99实现中仅用于保持统一调用形式。
 * @note 使用GCC/Clang的__COUNTER__生成翻译单元内唯一类型名，避免多个头文件
 *       在相同行号展开断言时发生typedef重定义；不生成运行时代码或数据。
 */
#define BUILD_ASSERT(condition, message) \
    typedef char UTIL_CONCAT(build_assert_at_counter_, __COUNTER__)[(condition) ? 1 : -1]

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
*                                      LOCAL INLINE FUNCTIONS
==================================================================================================*/

/**
 * @brief 保存运行时断言信息并停留在失败路径，不返回调用者。
 * @param condition 失败条件的文本。
 * @param file 触发断言的源文件名。
 * @param line 触发断言的源文件行号。
 * @param message 断言说明字符串；无说明时为NULL。
 * @note failure是当前调用的局部volatile记录，供调试查看，不使用共享全局记录。
 *       不输出日志、不改变中断状态；其他核、中断及可抢占任务仍可能运行。
 */
static inline NORETURN void common_assert_fail(const char *condition,
                                               const char *file,
                                               unsigned int line,
                                               const char *message)
{
    volatile struct {
        const char *condition;
        const char *file;
        unsigned int line;
        const char *message;
    } failure = {condition, file, line, message};

    for (;;) {
        (void)failure.condition;
        (void)failure.file;
        (void)failure.line;
        (void)failure.message;
        COMPILER_BARRIER();
    }
}

/*==================================================================================================
*                                       FUNCTION-LIKE DEFINES(MACROS)
==================================================================================================*/

/**
 * @brief 始终启用的运行时断言，失败时保留说明并停止当前执行路径。
 * @param condition 检查条件，只求值一次。
 * @param message 说明字符串表达式，只在条件为假时求值一次。
 * @note 使用do/while包装，可安全用于不带花括号的if/else语句。
 */
#define ASSERT_MSG(condition, message) \
    do { \
        if (!(condition)) { \
            common_assert_fail(#condition, __FILE__, (unsigned int)__LINE__, (message)); \
        } \
    } while (0)

/** @brief 无附加说明的运行时断言；始终启用，条件只求值一次。 */
#define ASSERT(condition) ASSERT_MSG(condition, NULL)

/**
 * @brief 返回两个同类型表达式中的较小值。
 *
 * 参数不得包含自增、函数调用等副作用表达式。
 */
#define MIN(a, b) \
    ((((a) < (b)) ? (a) : (b)) + \
    ZERO_OR_COMPILE_ERROR(UTIL_TYPES_COMPATIBLE((a), (b))))

/**
 * @brief 返回两个同类型表达式中的较大值。
 *
 * 参数不得包含自增、函数调用等副作用表达式。
 */
#define MAX(a, b) \
    ((((a) > (b)) ? (a) : (b)) + \
    ZERO_OR_COMPILE_ERROR(UTIL_TYPES_COMPATIBLE((a), (b))))

/**
 * @brief 将value限制在[low, high]闭区间内。
 *
 * 参数不得包含副作用表达式，且low不得大于high。
 */
#define CLAMP(value, low, high) (MIN(MAX((value), (low)), (high)))

/** @brief 整数除法向上取整，divisor必须非0。 */
#define DIV_ROUND_UP(value, divisor) \
    (((value) + ((divisor) - 1U)) / (divisor))

/** @brief 将value向上取整到alignment的整数倍。 */
#define ROUND_UP(value, alignment) \
    (DIV_ROUND_UP((value), (alignment)) * (alignment))

/** @brief 将value向下取整到alignment的整数倍。 */
#define ROUND_DOWN(value, alignment) \
    (((value) / (alignment)) * (alignment))

/** @brief 判断value是否位于[minimum, maximum]闭区间。 */
#define IN_RANGE(value, minimum, maximum) \
    (((value) >= (minimum)) && ((value) <= (maximum)))

/** @brief 判断非负整数value是否为2的幂。 */
#define IS_POWER_OF_TWO(value) \
    (((value) != 0U) && (((value) & ((value) - 1U)) == 0U))

#endif /* HORIZONTAL_COMMON_UTIL_H_ */
