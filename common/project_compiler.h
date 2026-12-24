/**
 * @file project_compiler.h
 * @brief 统一封装工程使用的编译器属性和分支预测能力。
 *
 * @par API调用示例
 * @code
 * static ALWAYS_INLINE uint32_t read_value(void)
 * {
 *     return value;
 * }
 *
 * typedef struct COMPILER_PACKED
 * {
 *     uint8_t type;
 *     uint32_t length;
 * } record_header_t;
 *
 * static uint8_t buffer[64] ALIGNED(32);
 * @endcode
 */

#ifndef HORIZONTAL_COMMON_PROJECT_COMPILER_H_
#define HORIZONTAL_COMMON_PROJECT_COMPILER_H_

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/

/*==================================================================================================
*                               SOURCE FILE VERSION INFORMATION
==================================================================================================*/

/*==================================================================================================
*                                      FILE VERSION CHECKS
==================================================================================================*/

/*==================================================================================================
*                                   COMPILER DEFINES AND MACROS
==================================================================================================*/

#if defined(__GNUC__) || defined(__clang__)

/** @brief 请求编译器始终内联函数；通常与static组合使用。 */
#define ALWAYS_INLINE  inline __attribute__((always_inline))

/** @brief 禁止编译器内联函数。 */
#define NO_INLINE      __attribute__((noinline))

/** @brief 声明弱符号，允许链接阶段被强符号覆盖。 */
#define WEAK           __attribute__((weak))

/** @brief 声明函数不会返回。 */
#define NORETURN       __attribute__((noreturn))

/** @brief 禁止编译器为函数生成标准入口和返回序列。 */
#define NAKED          __attribute__((naked))

/**
 * @brief 禁止结构体成员间插入对齐填充。
 * @note COMPILER_PACKED成员可能未对齐，访问持久化或协议数据时应优先使用byteorder接口。
 */
#define COMPILER_PACKED __attribute__((packed))

/**
 * @brief 指定对象或类型的最小对齐字节数。
 * @param bytes 2的幂形式的对齐字节数。
 */
#define ALIGNED(bytes) __attribute__((aligned(bytes)))

/**
 * @brief 将对象或函数放入指定输入段。
 * @param name 字符串形式的链接段名称。
 */
#define SECTION(name)  __attribute__((section(name)))

/** @brief 告诉编译器即使未被直接引用也必须保留对象或函数。 */
#define USED           __attribute__((used))

/** @brief 标记可能未使用的对象、参数、类型或函数。 */
#define UNUSED         __attribute__((unused))

/** @brief 标记switch分支为有意贯穿到下一分支。 */
#define FALLTHROUGH    __attribute__((fallthrough))

/**
 * @brief 提示编译器condition大概率为真。
 * @param condition 可转换为布尔值的条件表达式。
 * @return condition的布尔化结果。
 */
#define LIKELY(condition)   __builtin_expect(!!(condition), 1)

/**
 * @brief 提示编译器condition大概率为假。
 * @param condition 可转换为布尔值的条件表达式。
 * @return condition的布尔化结果。
 */
#define UNLIKELY(condition) __builtin_expect(!!(condition), 0)

/** @brief 阻止编译器跨越该位置重排内存访问，不产生硬件屏障指令。 */
#define COMPILER_BARRIER()  __asm__ __volatile__("" ::: "memory")

/** @brief 告诉编译器当前控制流不可到达。 */
#define UNREACHABLE()       __builtin_unreachable()

#else
#error "project_compiler.h does not support the selected compiler"
#endif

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

#endif /* HORIZONTAL_COMMON_PROJECT_COMPILER_H_ */
