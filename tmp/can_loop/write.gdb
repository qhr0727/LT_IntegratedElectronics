restore tmp/can_loop/ram_20404000.bin binary 0x20404000
restore tmp/can_loop/ram_20460000.bin binary 0x20460000
dump binary memory tmp/can_loop/check_20404000.bin 0x20404000 0x20436ae4
dump binary memory tmp/can_loop/check_20460000.bin 0x20460000 0x20461148
x/4wx 0x20460000
x/3i Reset_Handler
