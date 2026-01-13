# F-Stack外部DPDK集成补丁

本补丁文件展示了如何修改F-Stack以支持外部DPDK（Gpp）接管网卡。

## 修改文件列表

1. `lib/ff_dpdk_if.h` - 添加外部接口声明
2. `lib/ff_dpdk_if.c` - 实现外部TX回调机制
3. `lib/ff_config.h` - 添加外部DPDK模式配置
4. `lib/ff_config.c` - 解析外部DPDK模式配置

---

## 补丁1: lib/ff_dpdk_if.h

在文件末尾（第66行之前）添加以下内容：

```c
/*
 * 外部DPDK集成支持
 * 允许外部DPDK接管网卡收发，F-Stack仅提供协议栈功能
 */

// 外部TX处理函数类型定义
typedef int (*ff_external_tx_func_t)(uint8_t port, uint16_t queue,
                                     struct rte_mbuf **pkts, uint16_t count);

// 注册外部TX处理函数
void ff_register_external_tx_handler(ff_external_tx_func_t handler);

// 从外部注入数据包到F-Stack协议栈
// 参数：
//   - ctx: F-Stack接口上下文
//   - port_id: 端口ID
//   - queue_id: 队列ID
//   - pkts: 数据包数组
//   - nb_pkts: 数据包数量
int ff_inject_packets(struct ff_dpdk_if_context *ctx,
                      uint16_t port_id,
                      uint16_t queue_id,
                      struct rte_mbuf **pkts,
                      uint16_t nb_pkts);

// 暴露process_packets供外部使用
void ff_process_packets(uint16_t port_id, uint16_t queue_id,
                       struct rte_mbuf **bufs, uint16_t count,
                       const struct ff_dpdk_if_context *ctx,
                       int pkts_from_ring);
```

---

## 补丁2: lib/ff_dpdk_if.c

### 2.1 在文件顶部添加（约在第100行附近）：

```c
/*
 * 外部DPDK集成支持
 */
static ff_external_tx_func_t external_tx_handler = NULL;
```

### 2.2 在文件末尾添加新函数：

```c
/*
 * 注册外部TX处理函数
 */
void
ff_register_external_tx_handler(ff_external_tx_func_t handler)
{
    external_tx_handler = handler;
    rte_log(RTE_LOG_INFO, RTE_LOGTYPE_USER1,
            "External TX handler registered at %p\n", handler);
}

/*
 * 从外部注入数据包到F-Stack
 */
int
ff_inject_packets(struct ff_dpdk_if_context *ctx,
                  uint16_t port_id,
                  uint16_t queue_id,
                  struct rte_mbuf **pkts,
                  uint16_t nb_pkts)
{
    if (ctx == NULL || pkts == NULL || nb_pkts == 0) {
        return -1;
    }

    // 调用内部的process_packets函数
    // 最后一个参数为0表示数据包来自网卡（非ring buffer）
    process_packets(port_id, queue_id, pkts, nb_pkts, ctx, 0);
    
    return 0;
}

/*
 * 暴露process_packets给外部使用
 */
void
ff_process_packets(uint16_t port_id, uint16_t queue_id,
                   struct rte_mbuf **bufs, uint16_t count,
                   const struct ff_dpdk_if_context *ctx,
                   int pkts_from_ring)
{
    process_packets(port_id, queue_id, bufs, count, ctx, pkts_from_ring);
}
```

### 2.3 修改send_burst函数（约在第2000行）：

找到 `send_burst` 函数中的这段代码：

```c
    ret = rte_eth_tx_burst(port, queueid, m_table, n);
```

替换为：

```c
    // 如果注册了外部TX处理函数，使用它
    if (external_tx_handler != NULL) {
        ret = external_tx_handler(port, queueid, m_table, n);
    } else {
        // 否则使用默认的DPDK发送
        ret = rte_eth_tx_burst(port, queueid, m_table, n);
    }
```

---

## 补丁3: lib/ff_config.h

在结构体定义中添加（约在第200行附近）：

```c
struct dpdk_config {
    // ... 现有字段 ...
    
    // 外部DPDK模式：
    // 0 - F-Stack管理DPDK和网卡（默认）
    // 1 - 外部程序管理DPDK和网卡，F-Stack仅提供协议栈
    int external_dpdk_mode;
};
```

---

## 补丁4: lib/ff_config.c

### 4.1 在dpdk配置解析部分添加（约在第500行附近）：

```c
    // 解析external_dpdk_mode配置
    ret = ff_ini_get_int(ini, "dpdk", "external_dpdk_mode", &value);
    if (ret == 0) {
        ff_global_cfg.dpdk.external_dpdk_mode = value;
        rte_log(RTE_LOG_INFO, RTE_LOGTYPE_USER1,
                "External DPDK mode: %d\n", value);
    } else {
        ff_global_cfg.dpdk.external_dpdk_mode = 0;  // 默认值
    }
```

### 4.2 在dpdk_init函数中添加检查（约在第1000行附近）：

在 `ff_dpdk_init` 函数开始处添加：

```c
int
ff_dpdk_init(int argc, char **argv)
{
    // 如果是外部DPDK模式，跳过DPDK初始化
    if (ff_global_cfg.dpdk.external_dpdk_mode) {
        rte_log(RTE_LOG_INFO, RTE_LOGTYPE_USER1,
                "External DPDK mode enabled, skipping DPDK initialization\n");
        return 0;
    }
    
    // ... 原有的DPDK初始化代码 ...
}
```

---

## 配置文件示例

在 `config.ini` 中添加：

```ini
[dpdk]
# ... 其他配置 ...

# 外部DPDK模式
# 0 = F-Stack管理DPDK（默认）
# 1 = 外部程序管理DPDK
external_dpdk_mode=1
```

---

## 完整的差异文件

如果需要生成标准的patch文件，可以使用以下命令：

```bash
# 应用所有修改后
git diff > external_dpdk_integration.patch

# 应用patch
git apply external_dpdk_integration.patch
```

---

## 测试步骤

1. 应用补丁到F-Stack源码
2. 重新编译F-Stack：
   ```bash
   cd lib/
   make clean
   make
   ```

3. 编译示例程序：
   ```bash
   cd example/
   gcc -o external_dpdk_demo external_dpdk_integration.c \
       -I../lib -I../dpdk/build/include \
       -L../lib -lfstack \
       -L../dpdk/build/lib -lrte_eal -lrte_mbuf -lrte_mempool -lrte_ring
   ```

4. 修改配置文件设置 `external_dpdk_mode=1`

5. 运行测试程序

---

## 注意事项

1. **内存池共享**: Gpp和F-Stack必须使用相同的mbuf内存池
2. **线程安全**: 如果Gpp和F-Stack在不同线程，需要考虑同步
3. **性能优化**: 可以使用无锁环形队列（rte_ring）在Gpp和F-Stack之间传递数据包
4. **错误处理**: 添加适当的错误检查和日志
5. **兼容性**: 确保DPDK版本一致

---

## 进阶优化

对于高性能场景，建议：

1. 使用DPDK的 `rte_ring` 在Gpp和F-Stack之间传递数据包指针
2. 使用批量处理（burst模式）减少函数调用开销
3. 考虑使用零拷贝技术
4. 合理设置CPU亲和性，避免跨NUMA节点访问
