# F-Stack - 基于DPDK的高性能网络框架

![](F-Stack.png)

## 中文文档导航

- [README 中文版](README_CN.md) - 本文档
- [快速入门指南](doc/F-Stack_Quick_Start_CN.md) - 从零开始安装和使用 F-Stack
- [架构详解](doc/F-Stack_Architecture_CN.md) - 深入理解 F-Stack 的设计和实现
- [API 参考手册](doc/F-Stack_API_Reference_CN.md) - 完整的 API 文档和示例
- [常见问题解答](doc/F-Stack_FAQ_CN.md) - 解决常见问题和疑惑

## 项目简介

F-Stack 是一个基于 DPDK 的开源高性能网络框架，具有以下特点：

1. **超高网络性能**：网卡满负载下可实现 1000 万并发连接、500 万 RPS、100 万 CPS
2. **完整的网络协议栈**：移植 FreeBSD 11.01 用户态协议栈，提供完整的协议栈功能
3. **应用生态丰富**：支持 Nginx、Redis 等成熟应用，服务可以轻松使用 F-Stack
4. **多进程架构**：易于扩展的多进程架构设计
5. **微线程接口**：提供微线程接口，有状态应用可以轻松使用 F-Stack 获得高性能
6. **标准接口**：提供 Epoll/Kqueue 接口，多种应用可以轻松迁移到 F-Stack

## 核心架构

### 技术背景

随着网卡性能的飞速发展，Linux 内核在数据包处理方面的性能瓶颈日益突出。互联网的快速增长需要更高性能的网络处理解决方案。内核旁路（Kernel Bypass）技术应运而生，主要技术包括：DPDK、NETMAP 和 PF_RING。

内核旁路的核心思想是：
- Linux 仅处理控制流
- 所有数据流在用户空间处理
- 避免内核包拷贝、线程调度、系统调用和中断等性能瓶颈
- 通过多种优化方法实现更高性能

在各种技术中，DPDK 因其与内核调度的彻底隔离和活跃的社区支持而被广泛采用。

### 主要组件

F-Stack 的代码结构如下：

```
├── app/              # 应用层 - Nginx/Redis/微线程框架
├── lib/              # F-Stack 核心库
│   ├── ff_api.h      # 主要 API 接口
│   ├── ff_config.h   # 配置结构定义
│   ├── ff_dpdk_if.c  # DPDK 接口层
│   ├── ff_epoll.c    # Epoll 接口实现
│   └── ...
├── freebsd/          # FreeBSD 网络协议栈
├── dpdk/             # Intel DPDK 库
├── example/          # 示例程序
├── tools/            # 工具集
├── adapter/          # 适配器（微线程/系统调用）
└── doc/              # 文档
```

## 核心 API 说明

### 初始化和运行

```c
// 初始化 F-Stack 环境
int ff_init(int argc, char * const argv[]);

// 运行主循环
void ff_run(loop_func_t loop, void *arg);

// 停止运行
void ff_stop_run(void);
```

### Socket API（类 POSIX）

F-Stack 提供与 POSIX 兼容的 Socket API：

```c
// Socket 操作
int ff_socket(int domain, int type, int protocol);
int ff_bind(int s, const struct linux_sockaddr *addr, socklen_t addrlen);
int ff_listen(int s, int backlog);
int ff_accept(int s, struct linux_sockaddr *addr, socklen_t *addrlen);
int ff_connect(int s, const struct linux_sockaddr *name, socklen_t namelen);
int ff_close(int fd);

// I/O 操作
ssize_t ff_read(int d, void *buf, size_t nbytes);
ssize_t ff_write(int fd, const void *buf, size_t nbytes);
ssize_t ff_send(int s, const void *buf, size_t len, int flags);
ssize_t ff_recv(int s, void *buf, size_t len, int flags);

// 控制操作
int ff_ioctl(int fd, unsigned long request, ...);
int ff_fcntl(int fd, int cmd, ...);
int ff_setsockopt(int s, int level, int optname, const void *optval, socklen_t optlen);
int ff_getsockopt(int s, int level, int optname, void *optval, socklen_t *optlen);
```

### 事件驱动 API

F-Stack 提供两种事件驱动模型：

#### Kqueue 接口（推荐）

```c
int ff_kqueue(void);
int ff_kevent(int kq, const struct kevent *changelist, int nchanges,
    struct kevent *eventlist, int nevents, const struct timespec *timeout);
```

#### Epoll 接口

```c
int ff_epoll_create(int size);
int ff_epoll_ctl(int epfd, int op, int fd, struct epoll_event *event);
int ff_epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout);
```

## 快速开始

### 系统要求

- 操作系统：Linux (CentOS/Ubuntu) 或 FreeBSD
- CPU：支持 SSE4.2 的 x86_64 处理器
- 内存：建议 8GB 以上
- 网卡：支持 DPDK 的网卡（Intel、Mellanox 等）

### 编译安装

```bash
# 1. 克隆仓库
mkdir -p /data/f-stack
git clone https://github.com/F-Stack/f-stack.git /data/f-stack

# 2. 安装依赖（以 Ubuntu 为例）
sudo apt-get install gcc make libssl-dev libnuma-dev python3

# 3. 编译 DPDK
cd /data/f-stack/dpdk
meson -Denable_kmods=true build
ninja -C build
ninja -C build install

# 4. 配置大页内存（Linux）
echo 1024 > /sys/kernel/mm/hugepages/hugepages-2048kB/nr_hugepages
mkdir /mnt/huge
mount -t hugetlbfs nodev /mnt/huge

# 5. 绑定网卡到 DPDK
modprobe uio
insmod /data/f-stack/dpdk/build/kernel/linux/igb_uio/igb_uio.ko
python dpdk-devbind.py --bind=igb_uio eth0

# 6. 编译 F-Stack
export FF_PATH=/data/f-stack
export PKG_CONFIG_PATH=/usr/lib64/pkgconfig:/usr/local/lib64/pkgconfig
cd /data/f-stack/lib
make
make install
```

### 运行示例程序

```bash
# 编译示例
cd /data/f-stack/example
make

# 运行 HTTP 服务器示例
./helloworld --conf ../config.ini --proc-type=primary --proc-id=0
```

## 配置文件说明

F-Stack 使用 `config.ini` 进行配置，主要配置项包括：

### DPDK 配置

```ini
[dpdk]
# CPU 核心掩码（十六进制）
lcore_mask=1

# 内存通道数
channel=4

# 混杂模式（默认启用）
promiscuous=1

# NUMA 支持
numa_on=1

# TCP 段分片（TSO）
tso=0

# 启用的端口列表
port_list=0
```

### 端口配置

```ini
[port0]
# 本地 IP 地址
addr=192.168.1.2

# 子网掩码
netmask=255.255.255.0

# 广播地址
broadcast=192.168.1.255

# 网关地址
gateway=192.168.1.1
```

### FreeBSD 协议栈配置

```ini
[freebsd.boot]
# 主机名
hostname=worker0

# TCP 参数优化
kern.ipc.maxsockets=262144
net.inet.tcp.syncache.hashsize=4096
net.inet.tcp.syncache.bucketlimit=100
```

## 应用集成

### Nginx 集成

```bash
cd /data/f-stack/app/nginx-1.25.2
bash ./configure --prefix=/usr/local/nginx_fstack --with-ff_module
make
make install
/usr/local/nginx_fstack/sbin/nginx
```

### Redis 集成

```bash
cd /data/f-stack/app/redis-6.2.6
make
make install
```

### 自定义应用开发

最简单的 F-Stack 应用示例：

```c
#include "ff_api.h"

int loop(void *arg) {
    // 处理网络事件
    ff_run(loop, NULL);
    return 0;
}

int main(int argc, char *argv[]) {
    // 初始化 F-Stack
    ff_init(argc, argv);
    
    // 创建 socket
    int sockfd = ff_socket(AF_INET, SOCK_STREAM, 0);
    
    // 绑定和监听
    // ... 其他业务逻辑
    
    // 运行事件循环
    ff_run(loop, NULL);
    
    return 0;
}
```

## 性能测试结果

### 测试环境

- 网卡：Intel XL710 40GbE QSFP+
- CPU：Intel Xeon E5-2670 v3 @ 2.30GHz (NUMA)
- 内存：128GB
- 操作系统：CentOS 7.2
- 内核：3.10.104

### 测试结果

- **CPS（短连接）**：详见 CPS.png
- **RPS（长连接，小包）**：详见 RPS.png  
- **带宽（长连接，3.7K 包）**：详见 Bandwidth.png

## 项目历史

2012 年底，为应对日益严重的 DDoS 攻击，腾讯云 DNSPod 的权威 DNS 服务器从千兆网升级到万兆网。经过多轮调研，最终选择基于 DPDK 开发下一代 DNS 服务器。

2013 年 10 月，基于 DPDK 的高性能 DNS 服务器 DKDNS 正式发布，单个 10GE 端口可达 1100 万 QPS。

随后开发了用户态 TCP/IP 协议栈 F-Stack，单个 10GE 端口可处理 60 万 RPS。

为满足腾讯云更多服务的需求，最终决定移植 FreeBSD 的 TCP/IP 协议栈到 F-Stack 中，既避免重复造轮子，又能利用 FreeBSD 社区的持续改进。

目前，除 DNSPod 的权威 DNS 服务器外，腾讯云的多个产品都在使用 F-Stack，如 HttpDNS、COS 接入模块、CDN 接入模块等。

## 开发指南

### 多进程架构

为最小化资源共享和内核系统（如调度、锁等）对性能的影响，F-Stack 采用多进程架构：

```bash
# 主进程
${bin} --conf config.ini --proc-type=primary --proc-id=0

# 从进程
${bin} --conf config.ini --proc-type=secondary --proc-id=1
${bin} --conf config.ini --proc-type=secondary --proc-id=2
```

### FreeBSD 协议栈修改

F-Stack 对 FreeBSD 网络协议栈进行了以下修改：

1. **调度**：移除内核线程、中断线程、定时器线程、调度器等
2. **锁**：移除锁操作，包括 mtx、rw、rm、sx、cond 等
3. **内存**：使用 DPDK 的内存管理（phymem、uma）
4. **全局变量**：处理 pcpu、curthread、proc0、thread0 等
5. **其他**：Linux 和 FreeBSD errno 转换、移除不必要模块等

### KNI（内核网络接口）

如果服务器没有专用管理端口，需要在配置文件中启用 KNI：

```ini
[kni]
enable=1
method=reject
tcp_port=80,443
udp_port=53
```

KNI 允许将特定的包转发到内核处理，支持 SSH 管理等功能。

## 社区与支持

- **官网**：http://www.f-stack.org/
- **Wiki**：https://github.com/F-Stack/f-stack/wiki
- **深度文档**：https://deepwiki.com/F-Stack/f-stack

## 加入我们

腾讯云 F-Stack 团队开发了基于 DPDK 的通用网络框架 F-Stack，提供超高网络性能。我们正在寻找对技术充满热情的人才加入。

**开放职位**：软件工程师（C/C++）、Web 开发、iOS/Android 开发、产品经理、运营经理等

**联系方式**：请发送简历至 fengbojiang@tencent.com

## 许可证

详见 [LICENSE](LICENSE) 文件
