/**
 * @file filter.c
 * @brief 实现EMA、滑动平均和固定窗口中值滤波。
 */

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/

#include "filter.h"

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

filter_status_t filter_ema_init_f32(filter_ema_f32_t *instance, float alpha)
{
    if (instance == NULL)
    {
        return FILTER_STATUS_INVALID_ARGUMENT;
    }

    if (!((alpha > 0.0F) && (alpha <= 1.0F)))
    {
        return FILTER_STATUS_INVALID_PARAMETER;
    }

    instance->alpha = alpha;
    instance->state = 0.0F;
    instance->initialized = true;
    instance->has_state = false;

    return FILTER_STATUS_OK;
}

filter_status_t filter_ema_reset_f32(filter_ema_f32_t *instance,
                                     float initial_value)
{
    if (instance == NULL)
    {
        return FILTER_STATUS_INVALID_ARGUMENT;
    }

    if (!instance->initialized)
    {
        return FILTER_STATUS_NOT_INITIALIZED;
    }

    instance->state = initial_value;
    instance->has_state = true;

    return FILTER_STATUS_OK;
}

filter_status_t filter_ema_f32(filter_ema_f32_t *instance,
                               float input,
                               float *output)
{
    if ((instance == NULL) || (output == NULL))
    {
        return FILTER_STATUS_INVALID_ARGUMENT;
    }

    if (!instance->initialized)
    {
        return FILTER_STATUS_NOT_INITIALIZED;
    }

    if (!instance->has_state)
    {
        instance->state = input;
        instance->has_state = true;
    }
    else
    {
        instance->state += instance->alpha * (input - instance->state);
    }

    *output = instance->state;

    return FILTER_STATUS_OK;
}

filter_status_t filter_moving_average_init_f32(
    filter_moving_average_f32_t *instance,
    float *state,
    size_t length)
{
    size_t index;

    if ((instance == NULL) || (state == NULL))
    {
        return FILTER_STATUS_INVALID_ARGUMENT;
    }

    if (length == 0U)
    {
        return FILTER_STATUS_INVALID_PARAMETER;
    }

    for (index = 0U; index < length; ++index)
    {
        state[index] = 0.0F;
    }

    instance->state = state;
    instance->length = length;
    instance->index = 0U;
    instance->count = 0U;
    instance->sum = 0.0F;
    instance->initialized = true;

    return FILTER_STATUS_OK;
}

filter_status_t filter_moving_average_reset_f32(
    filter_moving_average_f32_t *instance)
{
    size_t index;

    if (instance == NULL)
    {
        return FILTER_STATUS_INVALID_ARGUMENT;
    }

    if (!instance->initialized)
    {
        return FILTER_STATUS_NOT_INITIALIZED;
    }

    for (index = 0U; index < instance->length; ++index)
    {
        instance->state[index] = 0.0F;
    }

    instance->index = 0U;
    instance->count = 0U;
    instance->sum = 0.0F;

    return FILTER_STATUS_OK;
}

filter_status_t filter_moving_average_f32(
    filter_moving_average_f32_t *instance,
    float input,
    float *output)
{
    if ((instance == NULL) || (output == NULL))
    {
        return FILTER_STATUS_INVALID_ARGUMENT;
    }

    if (!instance->initialized)
    {
        return FILTER_STATUS_NOT_INITIALIZED;
    }

    if (instance->count < instance->length)
    {
        ++instance->count;
    }
    else
    {
        instance->sum -= instance->state[instance->index];
    }

    instance->state[instance->index] = input;
    instance->sum += input;
    ++instance->index;

    if (instance->index == instance->length)
    {
        instance->index = 0U;
    }

    *output = instance->sum / (float)instance->count;

    return FILTER_STATUS_OK;
}

float filter_median3_f32(float value0, float value1, float value2)
{
    if (value0 > value1)
    {
        const float temporary = value0;
        value0 = value1;
        value1 = temporary;
    }

    if (value1 > value2)
    {
        value1 = value2;
    }

    return (value0 > value1) ? value0 : value1;
}

float filter_median5_f32(float value0,
                         float value1,
                         float value2,
                         float value3,
                         float value4)
{
    float values[5] = {value0, value1, value2, value3, value4};
    size_t index;

    for (index = 1U; index < 5U; ++index)
    {
        const float current = values[index];
        size_t insert = index;

        while ((insert > 0U) && (values[insert - 1U] > current))
        {
            values[insert] = values[insert - 1U];
            --insert;
        }

        values[insert] = current;
    }

    return values[2];
}
