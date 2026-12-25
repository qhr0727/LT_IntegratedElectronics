restore tmp/can_loop2/ram_20404000.bin binary 0x20404000
restore tmp/can_loop2/ram_20460000.bin binary 0x20460000
dump binary memory tmp/can_loop2/check_20404000.bin 0x20404000 0x20436af4
dump binary memory tmp/can_loop2/check_20460000.bin 0x20460000 0x20461148
x/4wx 0x20460000
x/3i Reset_Handler
