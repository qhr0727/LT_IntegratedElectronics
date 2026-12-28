# GPIO 驱动主机验证

在仓库根目录运行 `./test/run_sr5e1_models.ps1` 可验证全部模型。单独验证 GPIO 可用以下命令，GCC、Clang 和 Zig 的 C 编译器均可使用。

```sh
cc -std=c11 -Wall -Wextra -Werror -Itest/gpio_drivers/model -Idrivers/include -Ibsp/board/include -Ibsp/hal/include -Ibsp/hal/sr5e1 drivers/gpio/gpio_hw.c bsp/hal/sr5e1/sr5e1_gpio.c test/gpio_drivers/test_gpio.c -o test_gpio
./test_gpio
```

测试直接编译通用 GPIO 驱动和 SR5E1 GPIO HAL。测试板表、寄存器、向量注册、临界区和 ISR 上下文由主机模拟。模型在使能中断之前准备好边沿，并在解锁时派发，覆盖初始化尚未返回时的回调。它不会模拟引脚的实际电气特性、硬件抢占和寄存器时序。

- 两个输入共用一个向量和回调函数，按逻辑通道及上下文分别计数。第三个输入的优先级冲突会触发回滚，释放原通道后能重新初始化。
- 中断开启时重配返回 `GPIO_BUSY`。禁用后修改上下拉并重新使能，触发沿与回调仍有效。中断输入始终禁止改作输出。
- 普通输出默认禁止改方向。板表明确设置 `allow_direction_change = true` 的普通引脚可在输入、输出之间切换。测试分别验证驱动的配置回读、引脚采样、输出锁存值和重新绑定后的默认值。
- 模拟扩展片选与普通通道争用同一引脚。两种初始化顺序都应拒绝第二个绑定，原持有者释放后才能重新分配。普通 GPIO 和扩展片选共用 `SR5E1_GPIO_HANDLE_COUNT` 个句柄，默认 16 个。增加句柄不会增加 EXTI 线数。

## 应用接入

旧式 `Gpio_InitHardware(channel, callback)` 保留。多路输入可以共用以下回调，将每路的常驻上下文传给 `Gpio_InitHardwareEx`。通知资源要在初始化之前创建好。

```c
static void OnEdge(uint16_t channel, void *context)
{
    /* 在中断中通知相应任务。 */
    NotifyFromIsr(channel, context);
}

/* 对板表中配置了中断的输入执行一次。 */
Gpio_Status status = Gpio_InitHardwareEx(channel, OnEdge, context);
```

修改普通通道时先调用 `Gpio_GetConfig` 取得现有配置，只更改需要的字段，再用 `Gpio_SetConfig` 提交。中断输入还需先调用 `Gpio_DisableInterrupt`，修改后检查结果并按需调用 `Gpio_EnableInterrupt`。同一通道的管理操作由调用者串行执行。
