/**
 * @file cybergear_scope.h
 * @brief 小米上位机抓包中观察到的绘图帧和控制帧。两级过滤共用同一组规则。
 * @note 绘图主机为 0xFD。采样通道由 PC 配置，不能将载荷当作使能或停机反馈。
 */
#ifndef CYBERGEAR_SCOPE_H
#define CYBERGEAR_SCOPE_H

#include "can.h"

/* 0A02mmFD、0A12mmFD 两个分片只差 bit20。mm 在控制任务按当前电机 ID 核对。 */
#define CG_SCOPE_FIRST  (CAN_EFF_FLAG | 0x0A0200FDU)
#define CG_SCOPE_SECOND (CAN_EFF_FLAG | 0x0A1200FDU)
#define CG_SCOPE_FILTER {CG_SCOPE_FIRST, CAN_EFF_FLAG | CAN_RTR_FLAG | 0x1FEF00FFU}

/* 监听 PC -> 电机的命令，类型和目的地址在 APP 复核，不拦截 PC 的只读采集。 */
#define CG_PC_SOURCE    (0x0000FD00U)
#define CG_PC_FILTER    {CAN_EFF_FLAG | CG_PC_SOURCE, CAN_EFF_FLAG | CAN_RTR_FLAG | 0x0000FF00U}

/* 类型 1 中间域是转矩，不含主机地址。正常总线模式关闭自收，收到即有外部运控。 */
#define CG_MOTION_FILTER {CAN_EFF_FLAG | 0x01000000U, CAN_EFF_FLAG | CAN_RTR_FLAG | 0x1F000000U}

#endif /* CYBERGEAR_SCOPE_H */
