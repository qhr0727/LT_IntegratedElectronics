# 单板通过 COMMON_ROOT 定位父仓。源码使用父仓相对路径，由 vpath 查找。
LWIP_INCS := $(addprefix $(COMMON_ROOT)/$(LWIP_DIR)/,port src/include)

# port/sys_arch.c 提供 sys_msleep，省略 core/sys.c 的默认实现。
LWIP_SRCS := $(addprefix $(LWIP_DIR)/, \
    port/sys_arch.c \
    src/api/api_lib.c \
    src/api/api_msg.c \
    src/api/err.c \
    src/api/netbuf.c \
    src/api/tcpip.c \
    src/netif/ethernet.c \
    src/core/def.c \
    src/core/inet_chksum.c \
    src/core/init.c \
    src/core/ip.c \
    src/core/mem.c \
    src/core/memp.c \
    src/core/netif.c \
    src/core/pbuf.c \
    src/core/raw.c \
    src/core/stats.c \
    src/core/tcp.c \
    src/core/tcp_in.c \
    src/core/tcp_out.c \
    src/core/timeouts.c \
    src/core/udp.c \
    src/core/ipv4/etharp.c \
    src/core/ipv4/icmp.c \
    src/core/ipv4/ip4.c \
    src/core/ipv4/ip4_addr.c \
    src/core/ipv4/ip4_frag.c)
