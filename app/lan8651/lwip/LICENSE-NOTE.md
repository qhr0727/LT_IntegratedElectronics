# lwIP 来源与许可说明

## 来源

- 仓库: https://github.com/lwip-tcpip/lwip
- 版本: STABLE-2_2_0_RELEASE (lwIP 2.2.0)
- 许可证: BSD 风格 (见各源文件版权头, 已原样保留), 可闭源商用。
- 拷贝范围: src/core (含 ipv4) 与 src/include；src/apps 未使用。
  未参与编译的文件 (dns/altcp 等) 随源码保留, 不加入 Makefile。

## 本工程移植层 (port/)

- lwipopts.h: NO_SYS=0 + netconn (无 socket), 静态 IP, MEM 走 FreeRTOS heap_4。
- arch/cc.h、arch/sys_arch.h、arch/perf.h: GCC/Cortex-M7 + FreeRTOS 抽象。
- sys_arch.c: 信号量/互斥/邮箱/线程/时间的 FreeRTOS 实现, 参照官方
  FreeRTOS port 语义精简编写。

## 集成位置

- 父仓 `app/lan8651/lan8651_app.c` 管理网卡、网络任务和 UDP 5000 回显回调。
- 父仓 `app/lan8651/oa_tc6/oa_tc6_port.c` 使用 lwIP 接收池并投递以太网帧。
- 父仓 `app/lan8651/lan8651_cli.c` 通过 netconn 提供 TCP 23 网络诊断与回显。
