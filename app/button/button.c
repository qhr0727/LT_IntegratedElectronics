/**
 * @file button.c
 * @brief 按键应用模块，提供 CT 配置使用的外部中断通知入口。
 */

/* CT 生成的 ICU 配置通过外部声明引用此回调。 */
void Sw1EdgeNotification(void);

/**
 * @brief SW1 外部中断通知回调。
 * @note 在 SIUL2 ICU 中断上下文中调用，当前为空实现，预留按键处理入口。
 */
void Sw1EdgeNotification(void)
{
}
