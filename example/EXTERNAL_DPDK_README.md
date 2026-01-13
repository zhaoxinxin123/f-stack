# F-Stack 与外部 DPDK 集成示例

本目录包含将 F-Stack 协议栈与外部 DPDK（Gpp）集成的完整示例代码和文档。

## 📁 文件说明

### 1. `simple_integration_demo.c` ⭐ 推荐先看
**简化版演示程序** - 快速理解集成思路

- ✅ 无需修改 F-Stack 源码
- ✅ 可直接编译运行
- ✅ 清晰展示数据流向
- ✅ 模拟完整的 RX/TX 流程

**编译运行：**
```bash
gcc -o simple_demo simple_integration_demo.c
./simple_demo
```

**输出示例：**
```
╔════════════════════════════════════════════════════════╗
║   F-Stack 与外部DPDK（Gpp）集成演示程序               ║
╚════════════════════════════════════════════════════════╝

========================================
  场景说明
========================================
本演示模拟以下场景：
1. 外部DPDK（Gpp）接管所有网卡
2. Gpp从网卡接收数据包
3. Gpp将数据包注入F-Stack协议栈处理
4. F-Stack处理后将数据包返回给Gpp
5. Gpp将数据包发送出去
...
```

### 2. `external_dpdk_integration.c`
**完整实现示例** - 生产环境可用的代码框架

包含：
- ✅ 外部 TX 回调函数实现
- ✅ RX 数据包注入函数
- ✅ 完整的错误处理
- ✅ 详细的代码注释
- ✅ 编译说明

**关键函数：**
```c
// TX方向：F-Stack发送数据包时的回调
int gpp_tx_handler(uint8_t port, uint16_t queue, 
                   struct rte_mbuf **pkts, uint16_t count);

// RX方向：将Gpp收到的数据包注入F-Stack
int gpp_inject_packets_to_fstack(struct ff_dpdk_if_context *ctx,
                                 uint16_t port_id, 
                                 uint16_t queue_id,
                                 struct rte_mbuf **pkts, 
                                 uint16_t nb_pkts);
```

### 3. `EXTERNAL_DPDK_INTEGRATION_PATCH.md`
**补丁文档** - F-Stack 源码修改指南

包含：
- ✅ 需要修改的文件清单
- ✅ 详细的代码差异（diff）
- ✅ 配置文件修改说明
- ✅ 测试步骤
- ✅ 性能优化建议

**主要修改：**
1. `lib/ff_dpdk_if.h` - 添加外部接口声明
2. `lib/ff_dpdk_if.c` - 实现 TX 回调机制
3. `lib/ff_config.h` - 添加外部模式配置
4. `lib/ff_config.c` - 解析配置选项

## 🚀 快速开始

### 方案 A：快速理解（推荐初学者）

1. 运行简化版演示：
```bash
cd example/
gcc -o simple_demo simple_integration_demo.c
./simple_demo
```

2. 查看输出，理解数据流向

3. 阅读 `external_dpdk_integration.c` 的注释

### 方案 B：实际集成（生产环境）

1. 阅读 `EXTERNAL_DPDK_INTEGRATION_PATCH.md`

2. 应用补丁到 F-Stack 源码：
```bash
cd /path/to/f-stack/lib
# 手动应用补丁中的修改
vim ff_dpdk_if.h  # 添加函数声明
vim ff_dpdk_if.c  # 添加实现代码
vim ff_config.h   # 添加配置选项
vim ff_config.c   # 添加配置解析
```

3. 重新编译 F-Stack：
```bash
cd lib/
make clean
make
make install
```

4. 修改配置文件：
```ini
[dpdk]
external_dpdk_mode=1
```

5. 编译示例程序：
```bash
cd example/
gcc -o external_demo external_dpdk_integration.c \
    -I../lib -I../dpdk/build/include \
    -L../lib -lfstack \
    -L../dpdk/build/lib -ldpdk
```

6. 运行测试：
```bash
./external_demo --conf ../config.ini
```

## 📊 架构图

### 整体架构

```
┌─────────────────────────────────────────────────────┐
│                   应用程序                           │
│           (Nginx/Redis/自定义应用)                   │
└─────────────────────────────────────────────────────┘
                        ↕
┌─────────────────────────────────────────────────────┐
│              F-Stack 协议栈                          │
│         (TCP/IP/UDP/FreeBSD Stack)                  │
└─────────────────────────────────────────────────────┘
                        ↕
┌─────────────────────────────────────────────────────┐
│                  集成层                              │
│     - RX: inject_to_fstack()                        │
│     - TX: tx_callback()                             │
└─────────────────────────────────────────────────────┘
                        ↕
┌─────────────────────────────────────────────────────┐
│              外部 DPDK (Gpp)                         │
│         (网卡管理、收发包)                           │
└─────────────────────────────────────────────────────┘
                        ↕
┌─────────────────────────────────────────────────────┐
│                  物理网卡                            │
└─────────────────────────────────────────────────────┘
```

### RX 流程（接收）

```
网卡硬件
    ↓ DMA
DPDK RX Queue
    ↓ rte_eth_rx_burst()
Gpp收包逻辑
    ↓ gpp_inject_packets_to_fstack()
集成层
    ↓ process_packets()
F-Stack协议栈
    ↓ ff_veth_input()
FreeBSD网络栈
    ↓ tcp_input/udp_input
应用层
```

### TX 流程（发送）

```
应用层
    ↓ ff_write/ff_send
FreeBSD网络栈
    ↓ tcp_output/udp_output
F-Stack协议栈
    ↓ ff_dpdk_if_send()
集成层
    ↓ gpp_tx_handler() [回调]
Gpp发包逻辑
    ↓ rte_eth_tx_burst()
DPDK TX Queue
    ↓ DMA
网卡硬件
```

## 🔧 关键技术点

### 1. 零拷贝数据传递

Gpp 和 F-Stack 共享同一个 mbuf 内存池：

```c
// 初始化时创建共享内存池
struct rte_mempool *shared_pool = rte_pktmbuf_pool_create(
    "shared_mbuf_pool",
    MBUF_POOL_SIZE,
    MBUF_CACHE_SIZE,
    0,
    RTE_MBUF_DEFAULT_BUF_SIZE,
    rte_socket_id()
);

// Gpp和F-Stack都使用这个内存池
// 数据包在两者之间传递时不需要拷贝，只传递指针
```

### 2. 回调机制

F-Stack 通过回调函数将数据包返回给 Gpp：

```c
// 注册回调
ff_register_external_tx_handler(gpp_tx_handler);

// F-Stack内部会调用
if (external_tx_handler) {
    ret = external_tx_handler(port, queue, pkts, count);
}
```

### 3. 配置选项

通过配置文件控制集成模式：

```ini
[dpdk]
external_dpdk_mode=1  # 启用外部DPDK模式
```

## 📋 实际应用场景

### 场景 1：多应用共享网卡

```
┌─────────┐  ┌─────────┐  ┌─────────┐
│ F-Stack │  │ VPP     │  │ 其他APP │
│(协议栈) │  │(路由器) │  │         │
└─────────┘  └─────────┘  └─────────┘
      ↓            ↓            ↓
    ┌─────────────────────────────┐
    │      统一的 DPDK 管理层      │
    │          (Gpp)               │
    └─────────────────────────────┘
                   ↓
              ┌─────────┐
              │  网卡   │
              └─────────┘
```

### 场景 2：流量分类

```
网卡 → Gpp → 流量分类
              ├→ HTTP流量 → F-Stack → Nginx
              ├→ DNS流量  → F-Stack → DNS Server
              └→ 其他流量 → 内核处理
```

## ⚠️ 注意事项

### 1. 内存池管理

- ✅ Gpp 和 F-Stack 必须使用同一个 mbuf 内存池
- ✅ 或者使用 external buffer 机制

### 2. 线程安全

- ⚠️ 如果 Gpp 和 F-Stack 在不同线程，需要加锁或使用无锁队列
- ✅ 推荐使用 DPDK 的 `rte_ring` 进行线程间通信

### 3. NUMA 优化

- ✅ 确保 mbuf 分配在正确的 NUMA 节点
- ✅ 绑定线程到正确的 CPU 核心

### 4. 性能考虑

- ✅ 使用批量处理（burst 模式）
- ✅ 减少函数调用开销
- ✅ 避免跨 NUMA 节点访问

## 🧪 测试验证

### 单元测试

```bash
# 测试RX注入
./test_rx_inject

# 测试TX回调
./test_tx_callback

# 压力测试
./stress_test --duration=60
```

### 性能测试

```bash
# 使用pktgen发送测试流量
pktgen -c 0xff -n 4 -- -P -m "[1:2].0" -f test.lua

# 使用iperf测试吞吐量
iperf3 -c <server_ip> -t 60 -P 10
```

## 📚 相关文档

- [F-Stack 官方文档](http://www.f-stack.org/)
- [DPDK 编程指南](https://doc.dpdk.org/guides/prog_guide/)
- [FreeBSD 网络栈](https://www.freebsd.org/doc/en_US.ISO8859-1/books/developers-handbook/sockets.html)

## 🤝 贡献

欢迎提交 Issue 和 Pull Request！

## 📄 许可证

与 F-Stack 项目保持一致

---

**最后更新**: 2026-01-13  
**维护者**: F-Stack 开发团队
