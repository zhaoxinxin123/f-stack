# F-Stack API 参考手册（中文版）

## 目录

1. [初始化和主循环 API](#初始化和主循环-api)
2. [Socket 基础 API](#socket-基础-api)
3. [I/O 操作 API](#io-操作-api)
4. [事件驱动 API](#事件驱动-api)
5. [Socket 选项 API](#socket-选项-api)
6. [系统控制 API](#系统控制-api)
7. [辅助功能 API](#辅助功能-api)

## 初始化和主循环 API

### ff_init

初始化 F-Stack 环境。

```c
int ff_init(int argc, char * const argv[]);
```

**参数**：
- `argc`: 参数数量
- `argv`: 参数数组，必须包含以下参数：
  - `--conf`: 配置文件路径
  - `--proc-type`: 进程类型（primary 或 secondary）
  - `--proc-id`: 进程 ID（从 0 开始）

**返回值**：
- `0`: 成功
- `-1`: 失败

**示例**：
```c
int main(int argc, char *argv[]) {
    if (ff_init(argc, argv) < 0) {
        fprintf(stderr, "ff_init failed\n");
        exit(1);
    }
    // 继续初始化...
}
```

**注意事项**：
- 必须在所有其他 F-Stack API 之前调用
- 每个进程只能调用一次
- 主进程（proc-type=primary）必须首先启动

---

### ff_run

运行 F-Stack 主事件循环。

```c
void ff_run(loop_func_t loop, void *arg);
```

**参数**：
- `loop`: 循环函数指针，类型为 `int (*loop_func_t)(void *arg)`
- `arg`: 传递给循环函数的参数

**循环函数返回值**：
- `0`: 继续运行
- `非0`: 停止运行

**示例**：
```c
int loop(void *arg) {
    // 处理事件
    struct kevent events[MAX_EVENTS];
    int nevents = ff_kevent(kq, NULL, 0, events, MAX_EVENTS, NULL);
    
    for (int i = 0; i < nevents; i++) {
        // 处理每个事件
    }
    
    return 0;  // 继续运行
}

int main(int argc, char *argv[]) {
    ff_init(argc, argv);
    // 初始化 socket、kqueue 等
    ff_run(loop, NULL);  // 永不返回（除非 loop 返回非0）
}
```

---

### ff_stop_run

停止主事件循环。

```c
void ff_stop_run(void);
```

**示例**：
```c
int loop(void *arg) {
    if (should_exit) {
        ff_stop_run();  // 将导致 ff_run 返回
    }
    return 0;
}
```

---

## Socket 基础 API

### ff_socket

创建一个新的 socket。

```c
int ff_socket(int domain, int type, int protocol);
```

**参数**：
- `domain`: 协议族
  - `AF_INET`: IPv4
  - `AF_INET6`: IPv6
- `type`: Socket 类型
  - `SOCK_STREAM`: TCP
  - `SOCK_DGRAM`: UDP
  - `SOCK_RAW`: 原始 socket
- `protocol`: 协议号（通常为 0）

**返回值**：
- `≥0`: socket 文件描述符
- `-1`: 失败，errno 被设置

**示例**：
```c
// TCP socket
int sockfd = ff_socket(AF_INET, SOCK_STREAM, 0);
if (sockfd < 0) {
    ff_log(FF_LOG_ERR, FF_LOGTYPE_FSTACK_APP, 
           "ff_socket failed: %s\n", strerror(errno));
    return -1;
}

// 设置为非阻塞模式（重要！）
int on = 1;
ff_ioctl(sockfd, FIONBIO, &on);
```

**重要提示**：
- 创建 socket 后应立即设置为非阻塞模式
- 否则某些 I/O 操作可能无法正常工作

---

### ff_bind

将 socket 绑定到本地地址。

```c
int ff_bind(int s, const struct linux_sockaddr *addr, socklen_t addrlen);
```

**参数**：
- `s`: socket 文件描述符
- `addr`: 本地地址结构
- `addrlen`: 地址结构大小

**返回值**：
- `0`: 成功
- `-1`: 失败

**示例**：
```c
struct sockaddr_in addr;
memset(&addr, 0, sizeof(addr));
addr.sin_family = AF_INET;
addr.sin_port = htons(80);
addr.sin_addr.s_addr = htonl(INADDR_ANY);

if (ff_bind(sockfd, (struct linux_sockaddr *)&addr, sizeof(addr)) < 0) {
    ff_log(FF_LOG_ERR, FF_LOGTYPE_FSTACK_APP, 
           "ff_bind failed: %s\n", strerror(errno));
    return -1;
}
```

---

### ff_listen

监听连接请求。

```c
int ff_listen(int s, int backlog);
```

**参数**：
- `s`: socket 文件描述符
- `backlog`: 等待连接队列的最大长度

**返回值**：
- `0`: 成功
- `-1`: 失败

**示例**：
```c
if (ff_listen(sockfd, 1024) < 0) {
    ff_log(FF_LOG_ERR, FF_LOGTYPE_FSTACK_APP, 
           "ff_listen failed: %s\n", strerror(errno));
    return -1;
}
```

**推荐配置**：
- 高并发场景：backlog = 1024 或更大
- 配合 `net.inet.tcp.syncache.hashsize` 调优

---

### ff_accept

接受新的连接。

```c
int ff_accept(int s, struct linux_sockaddr *addr, socklen_t *addrlen);
```

**参数**：
- `s`: 监听 socket
- `addr`: 输出参数，客户端地址（可为 NULL）
- `addrlen`: 地址结构大小（可为 NULL）

**返回值**：
- `≥0`: 新连接的文件描述符
- `-1`: 失败或无连接可接受

**示例**：
```c
struct sockaddr_in client_addr;
socklen_t addr_len = sizeof(client_addr);

int clientfd = ff_accept(sockfd, 
                         (struct linux_sockaddr *)&client_addr, 
                         &addr_len);
if (clientfd < 0) {
    if (errno != EAGAIN && errno != EWOULDBLOCK) {
        ff_log(FF_LOG_ERR, FF_LOGTYPE_FSTACK_APP, 
               "ff_accept failed: %s\n", strerror(errno));
    }
} else {
    // 处理新连接
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &client_addr.sin_addr, ip, sizeof(ip));
    ff_log(FF_LOG_INFO, FF_LOGTYPE_FSTACK_APP, 
           "New connection from %s:%d\n", ip, ntohs(client_addr.sin_port));
}
```

---

### ff_accept4

接受新连接，支持标志位。

```c
int ff_accept4(int s, struct linux_sockaddr *addr, socklen_t *addrlen, int flags);
```

**参数**：
- 前三个参数同 `ff_accept`
- `flags`: 标志位
  - `SOCK_NONBLOCK`: 设置新 socket 为非阻塞
  - `SOCK_CLOEXEC`: 设置 close-on-exec 标志

**示例**：
```c
int clientfd = ff_accept4(sockfd, NULL, NULL, SOCK_NONBLOCK);
```

---

### ff_connect

连接到远程服务器。

```c
int ff_connect(int s, const struct linux_sockaddr *name, socklen_t namelen);
```

**参数**：
- `s`: socket 文件描述符
- `name`: 远程地址
- `namelen`: 地址结构大小

**返回值**：
- `0`: 成功
- `-1`: 失败或正在连接（非阻塞模式下 errno = EINPROGRESS）

**示例**：
```c
struct sockaddr_in server_addr;
memset(&server_addr, 0, sizeof(server_addr));
server_addr.sin_family = AF_INET;
server_addr.sin_port = htons(80);
inet_pton(AF_INET, "192.168.1.1", &server_addr.sin_addr);

int ret = ff_connect(sockfd, 
                     (struct linux_sockaddr *)&server_addr, 
                     sizeof(server_addr));
if (ret < 0) {
    if (errno == EINPROGRESS) {
        // 非阻塞模式，连接正在进行
        // 使用 ff_kevent 或 ff_epoll_wait 等待 EVFILT_WRITE 事件
    } else {
        ff_log(FF_LOG_ERR, FF_LOGTYPE_FSTACK_APP, 
               "ff_connect failed: %s\n", strerror(errno));
    }
}
```

---

### ff_close

关闭 socket。

```c
int ff_close(int fd);
```

**返回值**：
- `0`: 成功
- `-1`: 失败

**示例**：
```c
ff_close(clientfd);
```

---

### ff_shutdown

关闭 socket 的一部分连接。

```c
int ff_shutdown(int s, int how);
```

**参数**：
- `s`: socket 文件描述符
- `how`: 关闭方式
  - `SHUT_RD`: 关闭读取
  - `SHUT_WR`: 关闭写入
  - `SHUT_RDWR`: 关闭读写

**示例**：
```c
// 关闭写入，发送 FIN
ff_shutdown(sockfd, SHUT_WR);
```

---

## I/O 操作 API

### ff_read

从 socket 读取数据。

```c
ssize_t ff_read(int d, void *buf, size_t nbytes);
```

**参数**：
- `d`: 文件描述符
- `buf`: 缓冲区
- `nbytes`: 要读取的字节数

**返回值**：
- `>0`: 实际读取的字节数
- `0`: 连接关闭
- `-1`: 失败或无数据可读（errno = EAGAIN）

**示例**：
```c
char buf[4096];
ssize_t n = ff_read(clientfd, buf, sizeof(buf));
if (n < 0) {
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
        // 无数据可读，等待下次事件
    } else {
        // 错误
        ff_close(clientfd);
    }
} else if (n == 0) {
    // 连接关闭
    ff_close(clientfd);
} else {
    // 处理数据
    process_data(buf, n);
}
```

---

### ff_write

向 socket 写入数据。

```c
ssize_t ff_write(int fd, const void *buf, size_t nbytes);
```

**参数**：
- `fd`: 文件描述符
- `buf`: 数据缓冲区
- `nbytes`: 要写入的字节数

**返回值**：
- `>0`: 实际写入的字节数
- `-1`: 失败

**示例**：
```c
const char *response = "HTTP/1.1 200 OK\r\n\r\n";
ssize_t n = ff_write(clientfd, response, strlen(response));
if (n < 0) {
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
        // 发送缓冲区满，等待可写事件
    } else {
        ff_close(clientfd);
    }
} else if (n < strlen(response)) {
    // 部分写入，需要继续写入剩余数据
}
```

---

### ff_send / ff_recv

发送和接收数据（支持标志位）。

```c
ssize_t ff_send(int s, const void *buf, size_t len, int flags);
ssize_t ff_recv(int s, void *buf, size_t len, int flags);
```

**flags 参数**：
- `MSG_DONTWAIT`: 非阻塞操作
- `MSG_PEEK`: 查看数据但不移除（recv）
- `MSG_OOB`: 带外数据
- `MSG_WAITALL`: 等待完整数据（recv）

**示例**：
```c
// 接收时查看数据但不移除
char peek_buf[100];
ssize_t n = ff_recv(sockfd, peek_buf, sizeof(peek_buf), MSG_PEEK);

// 非阻塞发送
n = ff_send(sockfd, data, len, MSG_DONTWAIT);
```

---

### ff_readv / ff_writev

向量化 I/O 操作。

```c
ssize_t ff_readv(int fd, const struct iovec *iov, int iovcnt);
ssize_t ff_writev(int fd, const struct iovec *iov, int iovcnt);
```

**示例**：
```c
struct iovec iov[2];
iov[0].iov_base = header;
iov[0].iov_len = header_len;
iov[1].iov_base = body;
iov[1].iov_len = body_len;

ssize_t n = ff_writev(sockfd, iov, 2);
```

---

### ff_sendto / ff_recvfrom

UDP 数据报发送和接收。

```c
ssize_t ff_sendto(int s, const void *buf, size_t len, int flags,
                  const struct linux_sockaddr *to, socklen_t tolen);
                  
ssize_t ff_recvfrom(int s, void *buf, size_t len, int flags,
                    struct linux_sockaddr *from, socklen_t *fromlen);
```

**示例**：
```c
// UDP 发送
struct sockaddr_in dest;
dest.sin_family = AF_INET;
dest.sin_port = htons(53);
inet_pton(AF_INET, "8.8.8.8", &dest.sin_addr);

ff_sendto(udp_sock, query, query_len, 0, 
          (struct linux_sockaddr *)&dest, sizeof(dest));

// UDP 接收
struct sockaddr_in from;
socklen_t fromlen = sizeof(from);
ssize_t n = ff_recvfrom(udp_sock, buf, sizeof(buf), 0,
                        (struct linux_sockaddr *)&from, &fromlen);
```

---

### ff_sendmsg / ff_recvmsg

高级消息发送和接收。

```c
ssize_t ff_sendmsg(int s, const struct msghdr *msg, int flags);
ssize_t ff_recvmsg(int s, struct msghdr *msg, int flags);
```

**示例**：
```c
struct msghdr msg;
struct iovec iov[1];
char buf[1024];

iov[0].iov_base = buf;
iov[0].iov_len = sizeof(buf);

msg.msg_name = NULL;
msg.msg_namelen = 0;
msg.msg_iov = iov;
msg.msg_iovlen = 1;
msg.msg_control = NULL;
msg.msg_controllen = 0;

ssize_t n = ff_recvmsg(sockfd, &msg, 0);
```

---

## 事件驱动 API

### Kqueue API（推荐）

#### ff_kqueue

创建一个新的 kqueue。

```c
int ff_kqueue(void);
```

**返回值**：
- `≥0`: kqueue 文件描述符
- `-1`: 失败

**示例**：
```c
int kq = ff_kqueue();
if (kq < 0) {
    ff_log(FF_LOG_ERR, FF_LOGTYPE_FSTACK_APP, 
           "ff_kqueue failed\n");
    exit(1);
}
```

---

#### ff_kevent

注册事件和等待事件。

```c
int ff_kevent(int kq, const struct kevent *changelist, int nchanges,
              struct kevent *eventlist, int nevents, 
              const struct timespec *timeout);
```

**参数**：
- `kq`: kqueue 文件描述符
- `changelist`: 要修改的事件列表
- `nchanges`: changelist 中的事件数量
- `eventlist`: 输出参数，就绪事件列表
- `nevents`: eventlist 的最大容量
- `timeout`: 超时时间（NULL 表示永久等待）

**返回值**：
- `≥0`: 就绪事件数量
- `-1`: 失败

**示例**：
```c
#define MAX_EVENTS 512
struct kevent events[MAX_EVENTS];
struct kevent change;

// 添加读事件监听
EV_SET(&change, sockfd, EVFILT_READ, EV_ADD, 0, 0, NULL);
ff_kevent(kq, &change, 1, NULL, 0, NULL);

// 等待事件
int nevents = ff_kevent(kq, NULL, 0, events, MAX_EVENTS, NULL);
for (int i = 0; i < nevents; i++) {
    struct kevent *ev = &events[i];
    int fd = (int)ev->ident;
    
    if (ev->flags & EV_EOF) {
        // 连接关闭
        ff_close(fd);
    } else if (ev->filter == EVFILT_READ) {
        // 可读事件
        handle_read(fd);
    } else if (ev->filter == EVFILT_WRITE) {
        // 可写事件
        handle_write(fd);
    }
}
```

**事件类型**：
- `EVFILT_READ`: 可读
- `EVFILT_WRITE`: 可写
- `EVFILT_TIMER`: 定时器

**事件标志**：
- `EV_ADD`: 添加事件
- `EV_DELETE`: 删除事件
- `EV_ENABLE`: 启用事件
- `EV_DISABLE`: 禁用事件
- `EV_ONESHOT`: 一次性事件
- `EV_CLEAR`: 边缘触发

---

### Epoll API

#### ff_epoll_create

创建 epoll 实例。

```c
int ff_epoll_create(int size);
```

**参数**：
- `size`: 提示大小（已废弃，但必须 > 0）

**返回值**：
- `≥0`: epoll 文件描述符
- `-1`: 失败

---

#### ff_epoll_ctl

控制 epoll 实例。

```c
int ff_epoll_ctl(int epfd, int op, int fd, struct epoll_event *event);
```

**参数**：
- `epfd`: epoll 文件描述符
- `op`: 操作类型
  - `EPOLL_CTL_ADD`: 添加
  - `EPOLL_CTL_MOD`: 修改
  - `EPOLL_CTL_DEL`: 删除
- `fd`: 目标文件描述符
- `event`: 事件结构

**示例**：
```c
int epfd = ff_epoll_create(1);

struct epoll_event ev;
ev.events = EPOLLIN | EPOLLET;  // 边缘触发
ev.data.fd = sockfd;

ff_epoll_ctl(epfd, EPOLL_CTL_ADD, sockfd, &ev);
```

---

#### ff_epoll_wait

等待事件。

```c
int ff_epoll_wait(int epfd, struct epoll_event *events, 
                  int maxevents, int timeout);
```

**参数**：
- `epfd`: epoll 文件描述符
- `events`: 输出参数，就绪事件数组
- `maxevents`: 最大事件数
- `timeout`: 超时时间（毫秒，-1 表示永久等待）

**示例**：
```c
struct epoll_event events[MAX_EVENTS];

int nfds = ff_epoll_wait(epfd, events, MAX_EVENTS, -1);
for (int i = 0; i < nfds; i++) {
    if (events[i].events & EPOLLIN) {
        // 可读
        handle_read(events[i].data.fd);
    }
    if (events[i].events & EPOLLOUT) {
        // 可写
        handle_write(events[i].data.fd);
    }
}
```

---

## Socket 选项 API

### ff_setsockopt

设置 socket 选项。

```c
int ff_setsockopt(int s, int level, int optname, 
                  const void *optval, socklen_t optlen);
```

**常用选项**：

```c
// SO_REUSEADDR - 地址重用
int reuse = 1;
ff_setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

// SO_REUSEPORT - 端口重用（多进程绑定同一端口）
int reuseport = 1;
ff_setsockopt(sockfd, SOL_SOCKET, SO_REUSEPORT, &reuseport, sizeof(reuseport));

// SO_KEEPALIVE - TCP 保活
int keepalive = 1;
ff_setsockopt(sockfd, SOL_SOCKET, SO_KEEPALIVE, &keepalive, sizeof(keepalive));

// TCP_NODELAY - 禁用 Nagle 算法
int nodelay = 1;
ff_setsockopt(sockfd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));

// SO_RCVBUF - 接收缓冲区大小
int rcvbuf = 262144;
ff_setsockopt(sockfd, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));

// SO_SNDBUF - 发送缓冲区大小
int sndbuf = 262144;
ff_setsockopt(sockfd, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof(sndbuf));
```

---

### ff_getsockopt

获取 socket 选项。

```c
int ff_getsockopt(int s, int level, int optname, 
                  void *optval, socklen_t *optlen);
```

**示例**：
```c
int error;
socklen_t len = sizeof(error);
ff_getsockopt(sockfd, SOL_SOCKET, SO_ERROR, &error, &len);
if (error != 0) {
    // Socket 有错误
}
```

---

## 系统控制 API

### ff_ioctl

I/O 控制操作。

```c
int ff_ioctl(int fd, unsigned long request, ...);
```

**常用请求**：

```c
// FIONBIO - 设置非阻塞模式
int on = 1;
ff_ioctl(sockfd, FIONBIO, &on);

// FIONREAD - 查询可读字节数
int nbytes;
ff_ioctl(sockfd, FIONREAD, &nbytes);
```

---

### ff_fcntl

文件控制操作。

```c
int ff_fcntl(int fd, int cmd, ...);
```

**示例**：
```c
// 设置非阻塞
int flags = ff_fcntl(sockfd, F_GETFL, 0);
ff_fcntl(sockfd, F_SETFL, flags | O_NONBLOCK);

// 设置 close-on-exec
ff_fcntl(sockfd, F_SETFD, FD_CLOEXEC);
```

---

### ff_sysctl

系统控制操作。

```c
int ff_sysctl(const int *name, u_int namelen, void *oldp, size_t *oldlenp,
              const void *newp, size_t newlen);
```

**示例**：
```c
// 获取/设置系统参数
// 通常在配置文件中设置，不需要在代码中调用
```

---

## 辅助功能 API

### 地址转换

#### ff_getpeername

获取对端地址。

```c
int ff_getpeername(int s, struct linux_sockaddr *name, socklen_t *namelen);
```

---

#### ff_getsockname

获取本地地址。

```c
int ff_getsockname(int s, struct linux_sockaddr *name, socklen_t *namelen);
```

**示例**：
```c
struct sockaddr_in local_addr;
socklen_t len = sizeof(local_addr);
ff_getsockname(sockfd, (struct linux_sockaddr *)&local_addr, &len);

char ip[INET_ADDRSTRLEN];
inet_ntop(AF_INET, &local_addr.sin_addr, ip, sizeof(ip));
printf("Local address: %s:%d\n", ip, ntohs(local_addr.sin_port));
```

---

### 日志 API

#### ff_log

记录日志。

```c
void ff_log(int level, int type, const char *fmt, ...);
```

**日志级别**：
- `FF_LOG_EMERG`: 紧急
- `FF_LOG_ALERT`: 警报
- `FF_LOG_CRIT`: 严重
- `FF_LOG_ERR`: 错误
- `FF_LOG_WARNING`: 警告
- `FF_LOG_NOTICE`: 注意
- `FF_LOG_INFO`: 信息
- `FF_LOG_DEBUG`: 调试

**日志类型**：
- `FF_LOGTYPE_FSTACK_APP`: 应用日志
- `FF_LOGTYPE_FSTACK`: F-Stack 内部日志

**示例**：
```c
ff_log(FF_LOG_INFO, FF_LOGTYPE_FSTACK_APP, 
       "Server started on port %d\n", port);

ff_log(FF_LOG_ERR, FF_LOGTYPE_FSTACK_APP,
       "Connection failed: %s\n", strerror(errno));
```

---

#### ff_log_set_level

设置日志级别。

```c
void ff_log_set_level(int type, int level);
void ff_log_set_global_level(int level);
```

---

## 完整示例程序

### HTTP 服务器示例

```c
#include "ff_api.h"
#include "ff_log.h"

#define MAX_EVENTS 512
#define LISTEN_PORT 80

const char *http_response = 
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: text/html\r\n"
    "Content-Length: 13\r\n"
    "Connection: keep-alive\r\n"
    "\r\n"
    "Hello, World!";

int kq;
int listen_fd;

int loop(void *arg) {
    struct kevent events[MAX_EVENTS];
    
    int nevents = ff_kevent(kq, NULL, 0, events, MAX_EVENTS, NULL);
    
    for (int i = 0; i < nevents; i++) {
        struct kevent *ev = &events[i];
        int fd = (int)ev->ident;
        
        if (ev->flags & EV_EOF) {
            // 连接关闭
            ff_close(fd);
        } else if (fd == listen_fd) {
            // 新连接
            int clientfd = ff_accept(listen_fd, NULL, NULL);
            if (clientfd >= 0) {
                // 添加到事件循环
                struct kevent kev;
                EV_SET(&kev, clientfd, EVFILT_READ, EV_ADD, 0, 0, NULL);
                ff_kevent(kq, &kev, 1, NULL, 0, NULL);
            }
        } else if (ev->filter == EVFILT_READ) {
            // 可读
            char buf[4096];
            ssize_t n = ff_read(fd, buf, sizeof(buf));
            if (n > 0) {
                // 发送响应
                ff_write(fd, http_response, strlen(http_response));
            } else {
                ff_close(fd);
            }
        }
    }
    
    return 0;
}

int main(int argc, char *argv[]) {
    // 初始化 F-Stack
    ff_init(argc, argv);
    
    // 设置日志
    ff_log_set_global_level(FF_LOG_INFO);
    
    // 创建 kqueue
    kq = ff_kqueue();
    
    // 创建监听 socket
    listen_fd = ff_socket(AF_INET, SOCK_STREAM, 0);
    
    // 设置 socket 选项
    int on = 1;
    ff_ioctl(listen_fd, FIONBIO, &on);
    ff_setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    
    // 绑定
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(LISTEN_PORT);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    ff_bind(listen_fd, (struct linux_sockaddr *)&addr, sizeof(addr));
    
    // 监听
    ff_listen(listen_fd, 1024);
    
    // 添加到事件循环
    struct kevent kev;
    EV_SET(&kev, listen_fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
    ff_kevent(kq, &kev, 1, NULL, 0, NULL);
    
    ff_log(FF_LOG_INFO, FF_LOGTYPE_FSTACK_APP, 
           "HTTP server listening on port %d\n", LISTEN_PORT);
    
    // 运行主循环
    ff_run(loop, NULL);
    
    return 0;
}
```

### 编译和运行

```bash
# 编译
gcc -o http_server http_server.c -I/usr/local/include -L/usr/local/lib -lfstack -lpthread

# 运行
./http_server --conf config.ini --proc-type=primary --proc-id=0
```

---

## 性能优化建议

1. **使用非阻塞 I/O**
   - 所有 socket 应设置为非阻塞模式
   - 配合 kevent/epoll 使用

2. **批量处理**
   - 尽量批量接受连接
   - 批量读写数据

3. **避免频繁的小包发送**
   - 使用 `writev` 合并多个小包
   - 考虑关闭 `TCP_NODELAY`

4. **合理设置缓冲区大小**
   - 根据业务调整 `SO_RCVBUF` 和 `SO_SNDBUF`
   - 配置文件中调整全局参数

5. **使用 SO_REUSEPORT**
   - 多进程绑定同一端口
   - 提高连接分发效率

6. **减少事件循环中的耗时操作**
   - 避免在 loop 函数中进行耗时计算
   - 考虑使用微线程处理复杂业务

## 错误处理

常见 errno 值：

- `EAGAIN` / `EWOULDBLOCK`: 非阻塞操作需要等待
- `EINPROGRESS`: 连接正在进行中
- `EINTR`: 系统调用被信号中断
- `ECONNRESET`: 连接被对端重置
- `EPIPE`: 管道破裂（对端已关闭）
- `ETIMEDOUT`: 连接超时

**处理示例**：
```c
ssize_t n = ff_read(fd, buf, len);
if (n < 0) {
    switch (errno) {
        case EAGAIN:
        case EWOULDBLOCK:
            // 无数据，等待下次事件
            break;
        case EINTR:
            // 被中断，重试
            break;
        case ECONNRESET:
            // 连接被重置，关闭
            ff_close(fd);
            break;
        default:
            // 其他错误
            ff_log(FF_LOG_ERR, FF_LOGTYPE_FSTACK_APP,
                   "read error: %s\n", strerror(errno));
            ff_close(fd);
    }
}
```

---

## 总结

F-Stack API 提供了与标准 POSIX Socket API 高度兼容的接口，使得现有应用可以较容易地迁移到 F-Stack。主要特点：

1. **兼容性好**：API 与 POSIX 标准基本一致
2. **高性能**：基于 DPDK，避免内核开销
3. **事件驱动**：支持 kqueue 和 epoll
4. **易于使用**：简单的初始化和循环模型

通过合理使用这些 API，可以构建高性能的网络应用程序。
