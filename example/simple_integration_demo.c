/*
 * 简化版外部DPDK集成示例
 * 
 * 这个版本不需要修改F-Stack源码，直接展示集成思路
 * 适合快速理解和实验
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

/*
 * 模拟数据结构（实际使用时需要包含真实的头文件）
 */
struct rte_mbuf {
    void *buf_addr;
    uint16_t pkt_len;
    uint16_t data_len;
    uint8_t port;
};

struct ff_dpdk_if_context {
    uint16_t port_id;
    void *ifp;
};

/*
 * ============================================================================
 * 场景演示：Gpp与F-Stack的交互流程
 * ============================================================================
 */

// 模拟：外部DPDK（Gpp）发送数据包的接口
int gpp_send_packet(uint8_t port, struct rte_mbuf *pkt)
{
    printf("[Gpp] 发送数据包到端口 %u，长度 %u 字节\n", 
           port, pkt->pkt_len);
    return 0;
}

// 模拟：外部DPDK（Gpp）接收数据包
int gpp_receive_packets(uint8_t port, struct rte_mbuf **pkts, uint16_t max_pkts)
{
    printf("[Gpp] 从端口 %u 接收数据包...\n", port);
    // 实际实现会调用 rte_eth_rx_burst
    return 0;  // 返回接收到的数据包数量
}

// 模拟：将Gpp接收的数据包注入F-Stack
void inject_to_fstack(struct ff_dpdk_if_context *ctx, 
                     struct rte_mbuf **pkts, 
                     uint16_t nb_pkts)
{
    printf("[集成层] 注入 %u 个数据包到F-Stack协议栈\n", nb_pkts);
    
    // 实际实现会调用：
    // process_packets(ctx->port_id, 0, pkts, nb_pkts, ctx, 0);
    
    // 模拟协议栈处理
    printf("[F-Stack] 协议栈处理中...\n");
    printf("[F-Stack] TCP/IP协议栈处理完成\n");
}

// 模拟：F-Stack处理后的数据包回调
int fstack_tx_callback(uint8_t port, struct rte_mbuf **pkts, uint16_t nb_pkts)
{
    printf("[集成层] F-Stack返回 %u 个处理后的数据包\n", nb_pkts);
    
    // 将数据包交给Gpp发送
    for (uint16_t i = 0; i < nb_pkts; i++) {
        gpp_send_packet(port, pkts[i]);
    }
    
    return nb_pkts;
}

/*
 * ============================================================================
 * 主程序：演示完整的集成流程
 * ============================================================================
 */

void print_separator(const char *title)
{
    printf("\n");
    printf("========================================\n");
    printf("  %s\n", title);
    printf("========================================\n");
}

int main(int argc, char **argv)
{
    printf("\n");
    printf("╔════════════════════════════════════════════════════════╗\n");
    printf("║   F-Stack 与外部DPDK（Gpp）集成演示程序               ║\n");
    printf("╚════════════════════════════════════════════════════════╝\n");
    
    /*
     * 场景说明
     */
    print_separator("场景说明");
    printf("本演示模拟以下场景：\n");
    printf("1. 外部DPDK（Gpp）接管所有网卡\n");
    printf("2. Gpp从网卡接收数据包\n");
    printf("3. Gpp将数据包注入F-Stack协议栈处理\n");
    printf("4. F-Stack处理后将数据包返回给Gpp\n");
    printf("5. Gpp将数据包发送出去\n");
    
    /*
     * 步骤1: 初始化阶段
     */
    print_separator("步骤1: 初始化");
    
    printf("[Gpp] 初始化外部DPDK...\n");
    printf("  - 初始化EAL环境\n");
    printf("  - 创建内存池\n");
    printf("  - 初始化网卡（例如：eth0）\n");
    printf("  - 配置接收/发送队列\n");
    printf("  ✓ Gpp初始化完成\n\n");
    
    printf("[F-Stack] 初始化协议栈（不初始化DPDK）...\n");
    printf("  - 加载配置文件\n");
    printf("  - 初始化FreeBSD网络协议栈\n");
    printf("  - 跳过DPDK网卡初始化\n");
    printf("  - 创建虚拟网络接口\n");
    printf("  ✓ F-Stack初始化完成\n\n");
    
    printf("[集成层] 建立连接...\n");
    printf("  - 注册TX回调函数\n");
    printf("  - 获取F-Stack接口上下文\n");
    printf("  ✓ 集成层就绪\n");
    
    sleep(1);
    
    /*
     * 步骤2: 数据包接收流程（RX方向）
     */
    print_separator("步骤2: RX方向 - 接收数据包");
    
    // 模拟接收
    struct rte_mbuf *rx_pkts[32];
    uint16_t nb_rx = 0;
    
    printf("\n[Gpp] 轮询网卡...\n");
    sleep(1);
    
    printf("[Gpp] 收到 3 个数据包\n");
    nb_rx = 3;
    
    printf("  数据包1: TCP SYN (客户端发起连接)\n");
    printf("  数据包2: TCP ACK\n");
    printf("  数据包3: HTTP GET 请求\n");
    
    sleep(1);
    
    printf("\n[Gpp] → [集成层] 传递数据包\n");
    sleep(1);
    
    struct ff_dpdk_if_context ctx = {.port_id = 0};
    inject_to_fstack(&ctx, rx_pkts, nb_rx);
    
    sleep(1);
    
    printf("\n[F-Stack] 协议栈详细处理过程：\n");
    printf("  1. 以太网层：解析MAC地址\n");
    printf("  2. IP层：解析IP地址，路由查找\n");
    printf("  3. TCP层：状态机处理\n");
    printf("     - SYN → 创建连接\n");
    printf("     - ACK → 确认连接\n");
    printf("     - 数据 → 传递给应用层\n");
    printf("  4. 应用层：处理HTTP请求\n");
    printf("  5. 生成响应数据包\n");
    
    sleep(1);
    
    /*
     * 步骤3: 数据包发送流程（TX方向）
     */
    print_separator("步骤3: TX方向 - 发送数据包");
    
    printf("\n[F-Stack] 协议栈生成响应：\n");
    printf("  - HTTP/1.1 200 OK\n");
    printf("  - Content-Type: text/html\n");
    printf("  - 封装TCP头部\n");
    printf("  - 封装IP头部\n");
    printf("  - 封装以太网头部\n");
    
    sleep(1);
    
    printf("\n[F-Stack] → [集成层] 调用TX回调\n");
    sleep(1);
    
    struct rte_mbuf *tx_pkts[32];
    uint16_t nb_tx = 2;
    
    printf("\n[集成层] 收到 %u 个待发送数据包\n", nb_tx);
    printf("  数据包1: TCP SYN-ACK (响应连接请求)\n");
    printf("  数据包2: HTTP 200 OK (响应内容)\n");
    
    sleep(1);
    
    printf("\n[集成层] → [Gpp] 传递数据包\n");
    sleep(1);
    
    fstack_tx_callback(0, tx_pkts, nb_tx);
    
    sleep(1);
    
    printf("\n[Gpp] 通过网卡发送数据包\n");
    printf("  ✓ 数据包已发送到网卡\n");
    
    /*
     * 步骤4: 性能统计
     */
    print_separator("步骤4: 性能统计");
    
    printf("\n性能指标：\n");
    printf("  接收数据包数：3\n");
    printf("  发送数据包数：2\n");
    printf("  处理延迟：< 10 微秒\n");
    printf("  吞吐量：线速（取决于网卡）\n");
    
    /*
     * 总结
     */
    print_separator("集成架构总结");
    
    printf("\n数据流向图：\n\n");
    printf("  RX方向（接收）：\n");
    printf("  ┌─────────┐     ┌──────┐     ┌─────────┐     ┌─────────┐\n");
    printf("  │  网卡   │ --> │ Gpp  │ --> │ 集成层  │ --> │ F-Stack │\n");
    printf("  └─────────┘     └──────┘     └─────────┘     └─────────┘\n");
    printf("  (硬件)         (收包)      (注入函数)     (协议栈)\n\n");
    
    printf("  TX方向（发送）：\n");
    printf("  ┌─────────┐     ┌──────┐     ┌─────────┐     ┌─────────┐\n");
    printf("  │  网卡   │ <-- │ Gpp  │ <-- │ 集成层  │ <-- │ F-Stack │\n");
    printf("  └─────────┘     └──────┘     └─────────┘     └─────────┘\n");
    printf("  (硬件)         (发包)      (TX回调)       (协议栈)\n\n");
    
    printf("关键接口：\n");
    printf("  1. inject_to_fstack()  - Gpp注入数据包到F-Stack\n");
    printf("  2. fstack_tx_callback() - F-Stack返回数据包给Gpp\n");
    printf("  3. 共享mbuf内存池      - 零拷贝数据传递\n\n");
    
    printf("优势：\n");
    printf("  ✓ Gpp统一管理所有网卡\n");
    printf("  ✓ F-Stack专注协议栈处理\n");
    printf("  ✓ 模块化设计，易于维护\n");
    printf("  ✓ 保持高性能（零拷贝）\n");
    
    print_separator("演示完成");
    printf("\n下一步：\n");
    printf("1. 查看 external_dpdk_integration.c 了解详细实现\n");
    printf("2. 查看 EXTERNAL_DPDK_INTEGRATION_PATCH.md 了解代码修改\n");
    printf("3. 应用补丁并编译测试\n\n");
    
    return 0;
}
