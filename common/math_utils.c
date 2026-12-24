/**
 * @file math_utils.c
 * @brief 实现标量区间、插值、映射和浮点比较辅助运算。
 */

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/

#include "math_utils.h"

#include <math.h>
#include <stddef.h>

/*==================================================================================================
*                               SOURCE FILE VERSION INFORMATION
==================================================================================================*/

/*==================================================================================================
*                                      FILE VERSION CHECKS
==================================================================================================*/

/*==================================================================================================
*                                          LOCAL DEFINES
==================================================================================================*/

/*==================================================================================================
*                                       LOCAL MACROS
==================================================================================================*/

/*==================================================================================================
*                          LOCAL TYPEDEFS (STRUCTURES, UNIONS, ENUMS)
==================================================================================================*/

/*==================================================================================================
*                                       LOCAL CONSTANTS
==================================================================================================*/

/*==================================================================================================
*                                       LOCAL VARIABLES
==================================================================================================*/

/*==================================================================================================
*                                       GLOBAL CONSTANTS
==================================================================================================*/

/*==================================================================================================
*                                       GLOBAL VARIABLES
==================================================================================================*/

/*==================================================================================================
*                                   LOCAL FUNCTION PROTOTYPES
==================================================================================================*/

/*==================================================================================================
*                                   GLOBAL FUNCTION PROTOTYPES
==================================================================================================*/

/*==================================================================================================
*                                       LOCAL FUNCTIONS
==================================================================================================*/

/*==================================================================================================
*                                       GLOBAL FUNCTIONS
==================================================================================================*/

float math_clamp_f32(float value, float minimum, float maximum)
{
    if (value < minimum)
    {
        return minimum;
    }

    if (value > maximum)
    {
        return maximum;
    }

    return value;
}

float math_lerp_f32(float start, float end, float ratio)
{
    return start + ((end - start) * ratio);
}

math_status_t math_inverse_lerp_f32(float start,
                                    float end,
                                    float value,
                                    float *ratio)
{
    float offset;
    float range;

    if (ratio == NULL)
    {
        return MATH_STATUS_INVALID_ARGUMENT;
    }

    if (!isfinite(value))
    {
        return MATH_STATUS_INVALID_VALUE;
    }

    if ((!isfinite(start)) || (!isfinite(end)))
    {
        return MATH_STATUS_INVALID_RANGE;
    }

    range = end - start;
    if ((!isfinite(range)) || (range == 0.0F))
    {
        return MATH_STATUS_INVALID_RANGE;
    }

    offset = value - start;
    if (!isfinite(offset))
    {
        return MATH_STATUS_INVALID_VALUE;
    }

    *ratio = offset / range;

    return MATH_STATUS_OK;
}

math_status_t math_map_f32(float input,
                           float input_minimum,
                           float input_maximum,
                           float output_minimum,
                           float output_maximum,
                           float *output)
{
    float mapped;
    float ratio;
    math_status_t status;

    if (output == NULL)
    {
        return MATH_STATUS_INVALID_ARGUMENT;
    }

    if ((!isfinite(output_minimum)) || (!isfinite(output_maximum)))
    {
        return MATH_STATUS_INVALID_RANGE;
    }

    status = math_inverse_lerp_f32(input_minimum,
                                   input_maximum,
                                   input,
                                   &ratio);
    if (status != MATH_STATUS_OK)
    {
        return status;
    }

    mapped = math_lerp_f32(output_minimum, output_maximum, ratio);
    if (!isfinite(mapped))
    {
        return MATH_STATUS_INVALID_RANGE;
    }

    *output = mapped;

    return MATH_STATUS_OK;
}

float math_deadband_f32(float value, float threshold)
{
    const float magnitude = fabsf(threshold);

    if (value > magnitude)
    {
        return value - magnitude;
    }

    if (value < -magnitude)
    {
        return value + magnitude;
    }

    return 0.0F;
}

math_status_t math_wrap_f32(float value,
                            float minimum,
                            float maximum,
                            float *output)
{
    float wrapped;
    float range;
    float offset;

    if (output == NULL)
    {
        return MATH_STATUS_INVALID_ARGUMENT;
    }

    if (!isfinite(value))
    {
        return MATH_STATUS_INVALID_VALUE;
    }

    if ((!isfinite(minimum)) || (!isfinite(maximum)) ||
        (!(maximum > minimum)))
    {
        return MATH_STATUS_INVALID_RANGE;
    }

    range = maximum - minimum;
    if (!isfinite(range))
    {
        return MATH_STATUS_INVALID_RANGE;
    }

    offset = value - minimum;
    if (!isfinite(offset))
    {
        return MATH_STATUS_INVALID_VALUE;
    }

    wrapped = fmodf(offset, range);

    if (wrapped < 0.0F)
    {
        wrapped += range;
    }

    *output = wrapped + minimum;

    if (*output >= maximum)
    {
        *output = minimum;
    }

    return MATH_STATUS_OK;
}

bool math_is_close_f32(float first,
                       float second,
                       float absolute_tolerance,
                       float relative_tolerance)
{
    float difference;
    float largest;
    float tolerance;

    if ((!isfinite(absolute_tolerance)) || (!isfinite(relative_tolerance)) ||
        (absolute_tolerance < 0.0F) || (relative_tolerance < 0.0F))
    {
        return false;
    }

    if (first == second)
    {
        return true;
    }

    if ((!isfinite(first)) || (!isfinite(second)))
    {
        return false;
    }

    difference = fabsf(first - second);
    largest = fmaxf(fabsf(first), fabsf(second));
    tolerance = fmaxf(absolute_tolerance, relative_tolerance * largest);

    return difference <= tolerance;
}

float math_deg_to_rad_f32(float degrees)
{
    return degrees * (MATH_PI_F / 180.0F);
}

float math_rad_to_deg_f32(float radians)
{
    return radians * (180.0F / MATH_PI_F);
}
