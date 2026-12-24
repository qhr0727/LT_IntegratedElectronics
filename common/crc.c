/**
 * @file crc.c
 * @brief 实现无查表、无全局状态的CRC软件算法。
 */

/*==================================================================================================
*                                         INCLUDE FILES
* 1) system and project includes
* 2) needed interfaces from external units
* 3) internal and external interfaces from this unit
==================================================================================================*/

#include "crc.h"

/*==================================================================================================
*                               SOURCE FILE VERSION INFORMATION
==================================================================================================*/

/*==================================================================================================
*                                      FILE VERSION CHECKS
==================================================================================================*/

/*==================================================================================================
*                                          LOCAL DEFINES
==================================================================================================*/

#define CRC8_CCITT_POLYNOMIAL          (UINT8_C(0x07))
#define CRC16_CCITT_REVERSED_POLYNOMIAL (UINT16_C(0x8408))
#define CRC16_ITU_T_POLYNOMIAL         (UINT16_C(0x1021))
#define CRC32_IEEE_REVERSED_POLYNOMIAL (UINT32_C(0xEDB88320))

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

uint8_t crc8(const uint8_t *src,
             size_t len,
             uint8_t polynomial,
             uint8_t initial_value,
             bool reversed)
{
    uint8_t crc = initial_value;
    size_t byte_index;
    uint8_t bit_index;

    for (byte_index = 0U; byte_index < len; ++byte_index)
    {
        crc ^= src[byte_index];

        for (bit_index = 0U; bit_index < 8U; ++bit_index)
        {
            if (reversed)
            {
                crc = ((crc & UINT8_C(0x01)) != 0U) ?
                    (uint8_t)((crc >> 1) ^ polynomial) :
                    (uint8_t)(crc >> 1);
            }
            else
            {
                crc = ((crc & UINT8_C(0x80)) != 0U) ?
                    (uint8_t)((crc << 1) ^ polynomial) :
                    (uint8_t)(crc << 1);
            }
        }
    }

    return crc;
}

uint8_t crc8_ccitt(const uint8_t *src,
                   size_t len,
                   uint8_t initial_value)
{
    return crc8(src, len, CRC8_CCITT_POLYNOMIAL, initial_value, false);
}

uint16_t crc16(const uint8_t *src,
               size_t len,
               uint16_t polynomial,
               uint16_t initial_value)
{
    uint16_t crc = initial_value;
    size_t byte_index;
    uint8_t bit_index;

    for (byte_index = 0U; byte_index < len; ++byte_index)
    {
        crc ^= (uint16_t)((uint16_t)src[byte_index] << 8);

        for (bit_index = 0U; bit_index < 8U; ++bit_index)
        {
            crc = ((crc & UINT16_C(0x8000)) != 0U) ?
                (uint16_t)((crc << 1) ^ polynomial) :
                (uint16_t)(crc << 1);
        }
    }

    return crc;
}

uint16_t crc16_ccitt(const uint8_t *src,
                     size_t len,
                     uint16_t initial_value)
{
    uint16_t crc = initial_value;
    size_t byte_index;
    uint8_t bit_index;

    for (byte_index = 0U; byte_index < len; ++byte_index)
    {
        crc ^= src[byte_index];

        for (bit_index = 0U; bit_index < 8U; ++bit_index)
        {
            crc = ((crc & UINT16_C(0x0001)) != 0U) ?
                (uint16_t)((crc >> 1) ^ CRC16_CCITT_REVERSED_POLYNOMIAL) :
                (uint16_t)(crc >> 1);
        }
    }

    return crc;
}

uint16_t crc16_itu_t(const uint8_t *src,
                     size_t len,
                     uint16_t initial_value)
{
    return crc16(src, len, CRC16_ITU_T_POLYNOMIAL, initial_value);
}

uint32_t crc32_ieee(const uint8_t *src, size_t len)
{
    return crc32_ieee_update(src, len, UINT32_C(0));
}

uint32_t crc32_ieee_update(const uint8_t *src,
                           size_t len,
                           uint32_t crc)
{
    size_t byte_index;
    uint8_t bit_index;

    crc = ~crc;

    for (byte_index = 0U; byte_index < len; ++byte_index)
    {
        crc ^= src[byte_index];

        for (bit_index = 0U; bit_index < 8U; ++bit_index)
        {
            crc = ((crc & UINT32_C(0x00000001)) != 0U) ?
                (crc >> 1) ^ CRC32_IEEE_REVERSED_POLYNOMIAL :
                crc >> 1;
        }
    }

    return ~crc;
}
