/**
 * @file math_utils.h
 * @brief 提供标准math.h之外常用的标量浮点辅助运算。
 *
 * @par API调用示例
 * @code
 * float ratio;
 * float output;
 *
 * output = math_lerp_f32(10.0F, 20.0F, 0.25F);  // 12.5
 *
 * if (math_map_f32(input, 0.0F, 4095.0F, 0.0F, 5.0F, &output) !=
 *     MATH_STATUS_OK)
 * {
 *     // 输入区间无效。
 * }
 *
 * (void)math_inverse_lerp_f32(10.0F, 20.0F, 12.5F, &ratio);  // 0.25
 * @endcode
 */

#ifndef HORIZONTAL_COMMON_MATH_UTILS_H_
#define HORIZONTAL_COMMON_MATH_UTILS_H_

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/

#include <stdbool.h>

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

#define MATH_PI_F  (3.14159265358979323846F)

/*==================================================================================================
*                                       FUNCTION-LIKE DEFINES(MACROS)
==================================================================================================*/

/*==================================================================================================
*                                             ENUMS
==================================================================================================*/

/** @brief 数学辅助模块公共状态。 */
typedef enum
{
    MATH_STATUS_OK = 0,
    MATH_STATUS_INVALID_ARGUMENT,
    MATH_STATUS_INVALID_VALUE,
    MATH_STATUS_INVALID_RANGE
} math_status_t;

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
 * @brief 将浮点值限制在闭区间[minimum, maximum]内。
 * @param value 输入值。
 * @param minimum 允许的最小值。
 * @param maximum 允许的最大值，必须不小于minimum。
 * @return 限制后的结果。
 */
float math_clamp_f32(float value, float minimum, float maximum);

/**
 * @brief 在start和end之间执行线性插值。
 * @param start ratio为0时对应的值。
 * @param end ratio为1时对应的值。
 * @param ratio 插值比例；允许超出[0, 1]以执行线性外推。
 * @return start加上ratio倍区间长度的结果。
 */
float math_lerp_f32(float start, float end, float ratio);

/**
 * @brief 计算value在[start, end]线性区间中的比例。
 * @param start 比例0对应的值。
 * @param end 比例1对应的值，必须与start不同。
 * @param value 待换算输入值。
 * @param ratio 保存比例结果的有效指针。
 * @return 成功返回MATH_STATUS_OK；指针、输入值或输入区间无效时返回错误状态。
 */
math_status_t math_inverse_lerp_f32(float start,
                                    float end,
                                    float value,
                                    float *ratio);

/**
 * @brief 将输入值从一个线性区间映射到另一个线性区间。
 * @param input 待映射输入值。
 * @param input_minimum 输入区间起点。
 * @param input_maximum 输入区间终点，必须与input_minimum不同。
 * @param output_minimum 输出区间起点。
 * @param output_maximum 输出区间终点。
 * @param output 保存映射结果的有效指针。
 * @return 成功返回MATH_STATUS_OK；指针、输入值或输入区间无效时返回错误状态。
 */
math_status_t math_map_f32(float input,
                           float input_minimum,
                           float input_maximum,
                           float output_minimum,
                           float output_maximum,
                           float *output);

/**
 * @brief 应用以0为中心且边缘连续的浮点死区。
 * @param value 输入值。
 * @param threshold 死区半宽；负值按其绝对值处理。
 * @return 死区内返回0，死区外返回扣除对应边缘后的连续结果。
 */
float math_deadband_f32(float value, float threshold);

/**
 * @brief 将浮点值折返到半开区间[minimum, maximum)内。
 * @param value 待折返输入值，必须为有限值。
 * @param minimum 结果区间下界，必须为有限值。
 * @param maximum 结果区间上界，必须大于minimum且为有限值。
 * @param output 保存折返结果的有效指针。
 * @return 成功返回MATH_STATUS_OK；指针、输入值或区间无效时返回错误状态。
 */
math_status_t math_wrap_f32(float value,
                            float minimum,
                            float maximum,
                            float *output);

/**
 * @brief 使用绝对误差和相对误差判断两个浮点数是否近似相等。
 * @param first 第一个比较值。
 * @param second 第二个比较值。
 * @param absolute_tolerance 非负绝对误差容限。
 * @param relative_tolerance 非负相对误差容限。
 * @return 满足任一容限时返回true，否则返回false。
 */
bool math_is_close_f32(float first,
                       float second,
                       float absolute_tolerance,
                       float relative_tolerance);

/**
 * @brief 将角度转换为弧度。
 * @param degrees 角度值。
 * @return 对应弧度值。
 */
float math_deg_to_rad_f32(float degrees);

/**
 * @brief 将弧度转换为角度。
 * @param radians 弧度值。
 * @return 对应角度值。
 */
float math_rad_to_deg_f32(float radians);

#ifdef __cplusplus
}
#endif

#endif /* HORIZONTAL_COMMON_MATH_UTILS_H_ */
