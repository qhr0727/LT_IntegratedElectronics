/* 物理地址与容量沿用 SDK，单核固件合用两块连续的系统 SRAM。 */
#include_next <memory_map.ld>

MEMORY
{
    single_core_ram (wx) : ORIGIN = ORIGIN(sram1), LENGTH = LENGTH(sram1) + LENGTH(sram2)
}

ASSERT(ORIGIN(sram1) + LENGTH(sram1) == ORIGIN(sram2), "SRAM1 and SRAM2 must be contiguous")
