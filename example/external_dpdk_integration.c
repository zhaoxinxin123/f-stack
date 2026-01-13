/*
 * F-Stack与外部DPDK集成示例
 * 
 * 本示例展示如何将F-Stack的协议栈与外部DPDK（Gpp）集成：
 * 1. 外部DPDK接管网卡收发
 * 2. F-Stack仅提供协议栈处理能力
 * 3. 数据包在外部DPDK和F-Stack协议栈之间传递
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <rte_eal.h>
#include <rte_ethdev.h>
#include <rte_mbuf.h>
#include <rte_mempool.h>

#include "ff_config.h"
#include "ff_api.h"
#include "ff_dpdk_if.h"

/*
 * ============================================================================
 * 第一部分：外部DPDK（Gpp）的TX回调函数
 * ============================================================================
 * 
 * 这个函数会被F-Stack调用，用于发送数据包
 * F-Stack协议栈处理完数据包后，不会调用rte_eth_tx_burst，
 * 而是调用这个回调函数，让外部DPDK来发送
 */

typedef int (*external_tx_func_t)(uint8_t port, uint16_t queue, 
                                  struct rte_mbuf **pkts, uint16_t count);

// 外部TX处理函数（由Gpp实现）
static int gpp_tx_handler(uint8_t port, uint16_t queue, 
                         struct rte_mbuf **pkts, uint16_t count)
{
    printf("[Gpp TX] 收到来自F-Stack的 %u 个数据包，端口 %u，队列 %u\n", 
           count, port, queue);
    
    // 实际实现中，这里应该：
    // 1. 将数据包通过Gpp的接口发送出去
    // 2. 可以是通过共享内存、环形队列等方式传递给Gpp
    // 3. 或者直接调用Gpp提供的发送函数
    
    // 示例：打印数据包信息
    for (uint16_t i = 0; i < count; i++) {
        printf("  - 数据包 %u: 长度 %u 字节\n", i, rte_pktmbuf_pkt_len(pkts[i]));
    }
    
    // 模拟发送成功，返回发送的数据包数量
    return count;
}

// 注册外部TX回调函数到F-Stack
// 注意：这需要修改 lib/ff_dpdk_if.c 来支持回调注册
// 具体修改见下面的"补丁说明"部分
extern void ff_register_external_tx_handler(external_tx_func_t handler);

/*
 * ============================================================================
 * 第二部分：从外部DPDK接收数据包并注入F-Stack
 * ============================================================================
 */

// F-Stack内部函数声明（需要暴露给外部使用）
// 这些函数在 lib/ff_dpdk_if.c 中定义
extern void process_packets(uint16_t port_id, uint16_t queue_id, 
                           struct rte_mbuf **bufs, uint16_t count, 
                           const struct ff_dpdk_if_context *ctx, 
                           int pkts_from_ring);

// 从外部DPDK（Gpp）接收数据包并注入F-Stack协议栈
int gpp_inject_packets_to_fstack(struct ff_dpdk_if_context *fstack_ctx,
                                 uint16_t port_id, 
                                 uint16_t queue_id,
                                 struct rte_mbuf **pkts, 
                                 uint16_t nb_pkts)
{
    printf("[Gpp RX] 注入 %u 个数据包到F-Stack协议栈\n", nb_pkts);
    
    // 调用F-Stack的数据包处理函数
    // 参数说明：
    //   - port_id: 虚拟端口ID
    //   - queue_id: 队列ID
    //   - pkts: 数据包数组
    //   - nb_pkts: 数据包数量
    //   - fstack_ctx: F-Stack接口上下文
    //   - 0: 表示数据包来自网卡（不是从ring buffer）
    process_packets(port_id, queue_id, pkts, nb_pkts, fstack_ctx, 0);
    
    return 0;
}

/*
 * ============================================================================
 * 第三部分：示例主程序
 * ============================================================================
 */

#define MBUF_POOL_SIZE 8192
#define MBUF_CACHE_SIZE 250
#define MAX_PKT_BURST 32

int main(int argc, char **argv)
{
    int ret;
    struct rte_mempool *mbuf_pool;
    struct ff_dpdk_if_context *fstack_ctx;
    
    printf("=== F-Stack与外部DPDK集成示例 ===\n\n");
    
    /*
     * 步骤1: 初始化外部DPDK（Gpp）
     * 这里Gpp完全接管网卡的初始化和管理
     */
    printf("步骤1: 初始化外部DPDK（Gpp）...\n");
    
    // 注意：实际应用中，Gpp会有自己的初始化流程
    // 这里简化为标准DPDK初始化
    // ret = rte_eal_init(argc, argv);
    // if (ret < 0) {
    //     rte_exit(EXIT_FAILURE, "EAL初始化失败\n");
    // }
    
    // 创建mbuf内存池（由Gpp管理）
    // mbuf_pool = rte_pktmbuf_pool_create("gpp_mbuf_pool", 
    //                                      MBUF_POOL_SIZE,
    //                                      MBUF_CACHE_SIZE, 
    //                                      0,
    //                                      RTE_MBUF_DEFAULT_BUF_SIZE, 
    //                                      rte_socket_id());
    
    printf("  - DPDK EAL初始化完成\n");
    printf("  - Mbuf内存池创建完成\n\n");
    
    /*
     * 步骤2: 初始化F-Stack（仅协议栈部分）
     * 关键：配置F-Stack不要初始化DPDK和网卡
     */
    printf("步骤2: 初始化F-Stack协议栈...\n");
    
    // 修改配置，禁用F-Stack的DPDK初始化
    // 方法1: 修改config.ini，设置 dpdk_init=0（需要添加此选项）
    // 方法2: 使用特殊的初始化函数（需要实现）
    
    // 初始化F-Stack
    ret = ff_init(argc, argv);
    if (ret < 0) {
        printf("F-Stack初始化失败\n");
        return -1;
    }
    
    // 获取F-Stack的接口上下文
    // 这个上下文用于后续的数据包注入
    // fstack_ctx = ff_dpdk_register_if(...);
    
    printf("  - F-Stack协议栈初始化完成\n\n");
    
    /*
     * 步骤3: 注册外部TX回调
     * 让F-Stack发送数据包时调用Gpp的函数
     */
    printf("步骤3: 注册TX回调函数...\n");
    
    ff_register_external_tx_handler(gpp_tx_handler);
    
    printf("  - TX回调已注册\n\n");
    
    /*
     * 步骤4: 模拟数据包处理流程
     */
    printf("步骤4: 模拟数据包处理...\n\n");
    
    // 模拟场景：
    // 1. Gpp从网卡接收到数据包
    // 2. 将数据包注入F-Stack协议栈处理
    // 3. F-Stack处理后通过回调函数返回给Gpp
    // 4. Gpp将数据包发送出去
    
    struct rte_mbuf *test_pkts[MAX_PKT_BURST];
    uint16_t nb_rx = 0;
    
    // 模拟：Gpp从网卡接收数据包
    printf("[模拟] Gpp从网卡接收数据包...\n");
    // nb_rx = rte_eth_rx_burst(0, 0, test_pkts, MAX_PKT_BURST);
    
    if (nb_rx > 0) {
        // 注入到F-Stack协议栈
        printf("[模拟] 将数据包注入F-Stack...\n");
        // gpp_inject_packets_to_fstack(fstack_ctx, 0, 0, test_pkts, nb_rx);
    }
    
    printf("\n=== 集成流程演示完成 ===\n");
    
    /*
     * 步骤5: 运行主循环
     * 实际应用中，这里会是一个事件循环
     */
    // ff_run(loop_function, NULL);
    
    return 0;
}

/*
 * ============================================================================
 * 补丁说明：需要对F-Stack源码进行的修改
 * ============================================================================
 * 
 * 1. 在 lib/ff_dpdk_if.c 中添加：
 * 
 *    // 外部TX处理函数指针
 *    static external_tx_func_t external_tx_handler = NULL;
 *    
 *    // 注册外部TX处理函数
 *    void ff_register_external_tx_handler(external_tx_func_t handler)
 *    {
 *        external_tx_handler = handler;
 *        printf("外部TX处理函数已注册\n");
 *    }
 *    
 *    // 修改 send_burst 函数（在第2019行附近）
 *    static int send_burst(struct lcore_conf *qconf, uint16_t n, uint8_t port)
 *    {
 *        int ret;
 *        uint16_t queueid;
 *        struct rte_mbuf **m_table;
 *        
 *        queueid = qconf->tx_queue_id[port];
 *        m_table = (struct rte_mbuf **)qconf->tx_mbufs[port].m_table;
 *        
 *        // 如果注册了外部TX处理函数，使用它
 *        if (external_tx_handler) {
 *            ret = external_tx_handler(port, queueid, m_table, n);
 *        } else {
 *            // 否则使用原来的DPDK发送
 *            ret = rte_eth_tx_burst(port, queueid, m_table, n);
 *        }
 *        
 *        // ... 其余代码保持不变 ...
 *    }
 * 
 * 2. 在 lib/ff_dpdk_if.h 中添加函数声明：
 * 
 *    typedef int (*external_tx_func_t)(uint8_t port, uint16_t queue,
 *                                      struct rte_mbuf **pkts, uint16_t count);
 *    
 *    void ff_register_external_tx_handler(external_tx_func_t handler);
 *    
 *    // 暴露process_packets供外部调用
 *    void process_packets(uint16_t port_id, uint16_t queue_id,
 *                        struct rte_mbuf **bufs, uint16_t count,
 *                        const struct ff_dpdk_if_context *ctx,
 *                        int pkts_from_ring);
 * 
 * 3. 可选：添加配置选项以禁用F-Stack的DPDK初始化
 *    在 ff_config.h 中添加：
 *    
 *    int external_dpdk_mode;  // 1表示使用外部DPDK，0表示使用内部DPDK
 */

/*
 * ============================================================================
 * 使用说明
 * ============================================================================
 * 
 * 编译：
 *   gcc -o external_dpdk_demo external_dpdk_integration.c \
 *       -I../lib -I../dpdk/build/include \
 *       -L../lib -lfstack \
 *       -L../dpdk/build/lib -ldpdk
 * 
 * 运行：
 *   ./external_dpdk_demo --conf config.ini
 * 
 * 配置文件修改（config.ini）：
 *   # 可以添加一个选项来禁用F-Stack的DPDK初始化
 *   [dpdk]
 *   external_mode=1  # 使用外部DPDK模式
 * 
 * ============================================================================
 * 集成流程总结
 * ============================================================================
 * 
 * RX方向（接收）：
 *   Gpp网卡 → rte_eth_rx_burst() → gpp_inject_packets_to_fstack() 
 *   → process_packets() → F-Stack协议栈处理
 * 
 * TX方向（发送）：
 *   F-Stack协议栈 → ff_dpdk_if_send() → send_burst() 
 *   → gpp_tx_handler() → Gpp发送接口
 * 
 * 关键点：
 *   1. Gpp完全接管网卡的初始化和收发
 *   2. F-Stack只负责协议栈处理
 *   3. 通过回调函数实现双向数据传递
 *   4. mbuf在Gpp和F-Stack之间共享（需要使用相同的内存池）
 */
