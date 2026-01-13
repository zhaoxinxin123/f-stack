# F-Stack 架构详解

## 整体架构

F-Stack 是一个基于 DPDK 的高性能用户态网络框架，其架构设计体现了对性能的极致追求。

### 分层架构

```
┌─────────────────────────────────────────────────────┐
│           应用层 (Application Layer)                 │
│    Nginx / Redis / 自定义应用 / 微线程框架           │
└─────────────────────────────────────────────────────┘
                        ↕
┌─────────────────────────────────────────────────────┐
│          F-Stack API 层 (ff_api.h)                   │
│  Socket API / Epoll / Kqueue / 系统调用封装          │
└─────────────────────────────────────────────────────┘
                        ↕
┌─────────────────────────────────────────────────────┐
│       FreeBSD 网络协议栈 (用户态)                    │
│    TCP/IP / UDP / ICMP / ARP / 路由 / 防火墙         │
└─────────────────────────────────────────────────────┘
                        ↕
┌─────────────────────────────────────────────────────┐
│         F-Stack 核心层 (lib/)                        │
│  初始化 / 配置管理 / 内存管理 / 事件循环             │
└─────────────────────────────────────────────────────┘
                        ↕
┌─────────────────────────────────────────────────────┐
│            DPDK 层 (dpdk/)                           │
│  PMD 驱动 / 内存池 / 环形队列 / CPU 亲和性           │
└─────────────────────────────────────────────────────┘
                        ↕
┌─────────────────────────────────────────────────────┐
│              硬件层 (Hardware)                       │
│         网卡 / CPU / 内存 / PCIe                     │
└─────────────────────────────────────────────────────┘
```

## 核心模块详解

### 1. 初始化模块 (ff_init.c / ff_init_main.c)

#### 初始化流程

```c
ff_init(argc, argv)
    ├── 解析配置文件 (ff_config.c)
    │   ├── DPDK 参数
    │   ├── 端口配置
    │   └── FreeBSD 参数
    │
    ├── 初始化 DPDK (ff_dpdk_if.c)
    │   ├── rte_eal_init()
    │   ├── 设置内存池
    │   ├── 配置网卡端口
    │   └── 启动收发队列
    │
    ├── 初始化 FreeBSD 网络栈 (ff_freebsd_init.c)
    │   ├── mi_startup() - 模块初始化
    │   ├── 协议栈初始化
    │   ├── 路由表初始化
    │   └── 防火墙初始化
    │
    └── 初始化 KNI (ff_dpdk_kni.c)
        ├── 创建 KNI 设备
        └── 配置转发规则
```

#### 关键数据结构

```c
// 进程配置
struct ff_config {
    char *conf_file;           // 配置文件路径
    char *proc_type;           // 进程类型 (primary/secondary)
    int proc_id;               // 进程 ID
    
    struct dpdk_config dpdk;   // DPDK 配置
    struct port_cfg *port_cfgs;// 端口配置数组
    struct ff_freebsd_cfg freebsd; // FreeBSD 配置
};

// DPDK 配置
struct dpdk_config {
    char *proc_type;
    int proc_id;
    char *lcore_mask;          // CPU 核心掩码
    int channel;               // 内存通道数
    int promiscuous;           // 混杂模式
    int numa_on;               // NUMA 支持
    // ... 更多配置
};
```

### 2. DPDK 接口层 (ff_dpdk_if.c)

#### 数据包处理流程

```c
// 接收数据包
ff_dpdk_if_recv()
    ├── rte_eth_rx_burst() - 从网卡批量接收包
    ├── 检查 VLAN 标签
    ├── 处理 KNI 转发
    └── 返回 mbuf 链表

// 发送数据包
ff_dpdk_if_send()
    ├── 计算校验和 (可选硬件 offload)
    ├── 处理 TSO (TCP Segment Offload)
    ├── rte_eth_tx_burst() - 批量发送到网卡
    └── 释放已发送的 mbuf
```

#### 端口配置

```c
// 端口初始化
static int init_port_start(void) {
    // 1. 配置端口
    rte_eth_dev_configure(portid, nb_queues, nb_queues, &port_conf);
    
    // 2. 设置 RX 队列
    rte_eth_rx_queue_setup(portid, queueid, nb_rxd, socket_id, 
                           &rx_conf, pktmbuf_pool);
    
    // 3. 设置 TX 队列
    rte_eth_tx_queue_setup(portid, queueid, nb_txd, socket_id, 
                           &tx_conf);
    
    // 4. 启动端口
    rte_eth_dev_start(portid);
    
    // 5. 配置 RSS (Receive Side Scaling)
    rte_eth_dev_rss_hash_conf_get(portid, &rss_conf);
}
```

### 3. 内存管理 (ff_memory.c)

F-Stack 使用 DPDK 的内存管理机制，主要包括：

#### Mbuf 管理

```c
// Mbuf 池结构
struct rte_mempool *pktmbuf_pool;

// 分配 mbuf
struct rte_mbuf *m = rte_pktmbuf_alloc(pktmbuf_pool);

// 释放 mbuf
rte_pktmbuf_free(m);

// mbuf 链管理
rte_pktmbuf_chain(head, tail);
```

#### UMA (Universal Memory Allocator)

FreeBSD 的 UMA 内存分配器被适配到 DPDK：

```c
// UMA zone 创建
uma_zone_t uma_zcreate(const char *name, size_t size, ...);

// 内存分配
void *uma_zalloc(uma_zone_t zone, int flags);

// 内存释放
void uma_zfree(uma_zone_t zone, void *item);
```

### 4. 事件驱动模型

#### Kqueue 实现 (推荐使用)

```c
// kqueue 结构
struct kqueue {
    int kq_count;              // 事件计数
    struct kevent *kq_kn;      // kevent 数组
    // ... 其他字段
};

// 事件注册和等待
int ff_kevent(int kq, const struct kevent *changelist, int nchanges,
              struct kevent *eventlist, int nevents, 
              const struct timespec *timeout) {
    // 1. 处理变更列表（添加/删除事件）
    // 2. 调用 FreeBSD kevent
    // 3. 返回就绪事件
}
```

#### Epoll 实现

```c
// Epoll 通过 kevent 模拟实现
int ff_epoll_ctl(int epfd, int op, int fd, struct epoll_event *event) {
    // 将 epoll 事件转换为 kevent
    switch(op) {
        case EPOLL_CTL_ADD:
            // 添加到 kqueue
            break;
        case EPOLL_CTL_MOD:
            // 修改 kqueue 事件
            break;
        case EPOLL_CTL_DEL:
            // 从 kqueue 删除
            break;
    }
}
```

### 5. FreeBSD 网络协议栈适配

#### 主要修改点

1. **线程模型**
```c
// 移除了 FreeBSD 的线程调度
// 使用简化的 thread 结构
struct thread {
    struct proc *td_proc;
    // 仅保留必要字段
};

// 每个 F-Stack 进程一个 thread
__thread struct thread *pcurthread;
```

2. **锁机制**
```c
// 所有锁操作被简化或移除
#define mtx_lock(m)         do {} while(0)
#define mtx_unlock(m)       do {} while(0)
#define rw_rlock(rw)        do {} while(0)
#define rw_runlock(rw)      do {} while(0)
// 因为单进程单线程，不需要锁保护
```

3. **时钟和定时器**
```c
// ff_kern_timeout.c
// 使用 DPDK 的 TSC (Time Stamp Counter)
static uint64_t hz;           // 时钟频率
static uint64_t ticks;        // 当前 tick 数

// 定时器回调
void ff_update_current_ts(void) {
    uint64_t cur_tsc = rte_rdtsc();
    ticks = (cur_tsc - start_tsc) * hz / tsc_hz;
}
```

4. **中断处理**
```c
// ff_kern_intr.c
// 将硬件中断转换为轮询模式
int ff_intr_dispatch(void) {
    // 检查网卡队列
    // 处理数据包
    // 触发软中断处理
}
```

### 6. KNI (Kernel Network Interface)

KNI 允许将特定流量转发到 Linux 内核处理：

```c
// ff_dpdk_kni.c
struct kni_interface {
    struct rte_kni *kni;
    uint16_t port_id;
    
    // 速率限制
    uint32_t ratelimit_process;
    uint32_t ratelimit_kernel;
};

// KNI 数据包处理
int ff_kni_process(uint16_t port_id, struct rte_mbuf **pkts, 
                   uint16_t nb_pkts) {
    // 根据规则过滤包
    // 符合条件的包发送到 KNI
    rte_kni_tx_burst(kni, pkts, nb_kni_pkts);
    
    // 从 KNI 接收包
    rte_kni_rx_burst(kni, rx_pkts, MAX_PKT_BURST);
}
```

### 7. 多进程架构

#### 进程通信

```c
// ff_msg.h - 进程间消息传递
struct ff_msg {
    int msg_type;
    int result;
    // 消息数据
};

// 主进程与从进程通信
// 使用 DPDK 的 rte_ring 实现零拷贝消息队列
```

#### 资源分配

```c
// 每个进程独立的资源
struct ff_proc_info {
    int proc_id;
    unsigned lcore_id;         // 绑定的 CPU 核
    struct rte_mempool *pool;  // 独立内存池
    struct rte_ring *tx_ring;  // 发送环形队列
    struct rte_ring *rx_ring;  // 接收环形队列
};
```

## 数据包处理流程

### 接收路径 (RX Path)

```
网卡硬件
    ↓ DMA
RX 描述符环 (硬件队列)
    ↓ rte_eth_rx_burst()
mbuf 数据包
    ↓ ff_dpdk_if_recv()
KNI 过滤
    ↓
VLAN 处理
    ↓
FreeBSD 协议栈入口 (ether_input)
    ↓
IP 层处理 (ip_input)
    ↓
传输层处理 (tcp_input / udp_input)
    ↓
Socket 缓冲区
    ↓ ff_read / ff_recv
应用层
```

### 发送路径 (TX Path)

```
应用层
    ↓ ff_write / ff_send
Socket 缓冲区
    ↓
传输层处理 (tcp_output / udp_output)
    ↓
IP 层处理 (ip_output)
    ↓
以太网层 (ether_output)
    ↓
ARP 解析 (如需要)
    ↓ ff_dpdk_if_send()
校验和计算 (硬件 offload)
    ↓
TSO 处理 (如启用)
    ↓ rte_eth_tx_burst()
TX 描述符环 (硬件队列)
    ↓ DMA
网卡硬件
```

## 性能优化技术

### 1. 零拷贝

- 使用 DPDK mbuf 直接管理数据包内存
- 避免内核态和用户态之间的数据拷贝
- 应用可直接访问网卡 DMA 内存

### 2. 批处理

```c
// 批量接收包
#define MAX_PKT_BURST 32
struct rte_mbuf *pkts[MAX_PKT_BURST];
nb_rx = rte_eth_rx_burst(port_id, queue_id, pkts, MAX_PKT_BURST);

// 批量发送包
nb_tx = rte_eth_tx_burst(port_id, queue_id, pkts, nb_pkts);
```

### 3. CPU 亲和性

```c
// 将进程绑定到特定 CPU 核
rte_eal_remote_launch(lcore_main, NULL, lcore_id);

// 避免 CPU 缓存失效和上下文切换
```

### 4. NUMA 优化

```c
// 内存分配在同一 NUMA 节点
int socket_id = rte_lcore_to_socket_id(lcore_id);
pktmbuf_pool = rte_pktmbuf_pool_create("mbuf_pool", n, cache_size,
                                       0, mbuf_size, socket_id);
```

### 5. 硬件 Offload

```c
// TX 校验和 offload
m->ol_flags |= PKT_TX_IP_CKSUM | PKT_TX_TCP_CKSUM;

// TSO (TCP Segmentation Offload)
m->ol_flags |= PKT_TX_TCP_SEG;
m->tso_segsz = tcp_mss;

// RSS (Receive Side Scaling)
// 自动将不同流分发到不同队列
```

### 6. 大页内存

```bash
# 减少 TLB miss
echo 1024 > /sys/kernel/mm/hugepages/hugepages-2048kB/nr_hugepages

# DPDK 自动使用大页内存
```

## 关键配置参数

### 性能相关

```ini
# 批量处理大小
MAX_PKT_BURST = 32

# TX 队列清空延迟
BURST_TX_DRAIN_US = 100

# 空闲睡眠时间（微秒）
idle_sleep = 0

# 包发送延迟
pkt_tx_delay = 100
```

### 内存相关

```ini
# mbuf 池大小
nb_mbuf = 65535

# mbuf 缓存大小
mbuf_cache = 512

# Socket 缓冲区大小
kern.ipc.maxsockbuf = 16777216
net.inet.tcp.sendspace = 262144
net.inet.tcp.recvspace = 262144
```

### TCP 优化

```ini
# SYN cache 配置
net.inet.tcp.syncache.hashsize = 4096
net.inet.tcp.syncache.bucketlimit = 100

# TCP 快速回收
net.inet.tcp.fast_finwait2_recycle = 1

# TCP 时间戳
net.inet.tcp.timestamps = 0
```

## 调试和监控

### 日志系统

```c
// 设置日志级别
ff_log_set_global_level(FF_LOG_INFO);
ff_log_set_level(FF_LOGTYPE_FSTACK_APP, FF_LOG_DEBUG);

// 记录日志
ff_log(FF_LOG_INFO, FF_LOGTYPE_FSTACK_APP, "Message: %s\n", msg);
```

### 统计信息

```c
// 端口统计
struct rte_eth_stats stats;
rte_eth_stats_get(port_id, &stats);

// 显示收发包统计
printf("RX packets: %lu, TX packets: %lu\n", 
       stats.ipackets, stats.opackets);
```

### 性能分析

```bash
# 使用 F-Stack 提供的工具
./tools/netstat -i    # 查看接口统计
./tools/top           # 查看进程状态
./tools/sysctl -a     # 查看系统参数
```

## 最佳实践

### 1. 进程数配置

- 一般每个 CPU 核心运行一个 F-Stack 进程
- 避免超线程核心运行多个进程
- 预留 CPU 核心给操作系统

### 2. 内存配置

- 根据并发连接数配置 mbuf 池大小
- 每个连接约需 4-8 个 mbuf
- 配置足够的大页内存

### 3. 网卡队列配置

- 队列数 = 进程数
- 使用 RSS 将流量分发到不同队列
- 确保每个队列绑定到对应的 CPU 核心

### 4. 应用开发建议

- 使用非阻塞 I/O
- 批量处理业务逻辑
- 避免在事件循环中进行耗时操作
- 使用微线程处理有状态业务

## 总结

F-Stack 通过以下技术实现高性能网络处理：

1. **内核旁路**：避免系统调用和上下文切换
2. **用户态协议栈**：完全控制网络处理流程
3. **零拷贝**：直接操作网卡 DMA 内存
4. **批处理**：减少处理开销
5. **多进程架构**：充分利用多核 CPU
6. **硬件 Offload**：利用网卡硬件加速
7. **NUMA 优化**：减少跨节点内存访问

这些技术使 F-Stack 能够实现 Linux 内核网络栈数倍甚至数十倍的性能提升。
