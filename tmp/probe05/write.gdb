restore tmp/probe05/ram_20404000.bin binary 0x20404000
restore tmp/probe05/ram_20460000.bin binary 0x20460000
dump binary memory tmp/probe05/check_20404000.bin 0x20404000 0x2042ce34
dump binary memory tmp/probe05/check_20460000.bin 0x20460000 0x20461148
x/4wx 0x20460000
x/3i Reset_Handler
