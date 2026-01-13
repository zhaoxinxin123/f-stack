# F-Stack 快速入门指南（中文版）

## 目录

1. [环境准备](#环境准备)
2. [安装步骤](#安装步骤)
3. [第一个F-Stack应用](#第一个f-stack应用)
4. [运行示例程序](#运行示例程序)
5. [常见问题](#常见问题)

## 环境准备

### 系统要求

#### 硬件要求

- **CPU**: x86_64 架构，支持 SSE4.2 指令集
  - Intel CPU: Nehalem (2008年) 或更新
  - AMD CPU: Bulldozer (2011年) 或更新
- **内存**: 最低 4GB，推荐 8GB 或更多
- **网卡**: 支持 DPDK 的网卡（推荐）
  - Intel: 82599、X710、XL710、E810 系列
  - Mellanox: ConnectX-4、ConnectX-5 系列
  - 更多支持列表见 [DPDK 官网](http://core.dpdk.org/supported/)

#### 软件要求

**操作系统**（任选其一）：
- Ubuntu 20.04/22.04/24.04 LTS
- CentOS 7/8
- RHEL 7/8
- FreeBSD 12.0+

**必需软件**：
- GCC 4.9+ 或 Clang 3.6+
- Make / CMake
- Python 3.6+
- Meson 和 Ninja (DPDK 编译工具)

### 检查CPU支持

```bash
# 检查CPU是否支持SSE4.2
grep -o 'sse4_2' /proc/cpuinfo | head -1
# 应该输出: sse4_2

# 查看CPU核心数
lscpu | grep "^CPU(s):"

# 查看NUMA节点
lscpu | grep NUMA
```

### 检查网卡支持

```bash
# 查看网卡型号
lspci | grep -i ethernet

# 查看网卡详细信息
lspci -v | grep -A 10 "Ethernet controller"
```

## 安装步骤

### 1. 安装依赖包

#### Ubuntu/Debian

```bash
# 更新软件源
sudo apt-get update

# 安装编译工具
sudo apt-get install -y build-essential

# 安装必需依赖
sudo apt-get install -y \
    gcc \
    make \
    libssl-dev \
    libnuma-dev \
    python3 \
    python3-pip \
    pkg-config \
    meson \
    ninja-build

# 安装Python模块
pip3 install pyelftools --upgrade
```

#### CentOS/RHEL

```bash
# 安装编译工具
sudo yum groupinstall -y "Development Tools"

# 安装必需依赖
sudo yum install -y \
    gcc \
    make \
    openssl-devel \
    numactl-devel \
    python3 \
    python3-pip \
    pkgconfig \
    meson \
    ninja-build

# 安装Python模块
pip3 install pyelftools --upgrade
```

### 2. 克隆F-Stack仓库

```bash
# 创建工作目录并克隆代码
sudo mkdir -p /data/f-stack
cd /data/f-stack

# 克隆代码（使用官方仓库地址）
git clone https://github.com/F-Stack/f-stack.git .
# 或者克隆到指定目录
# git clone https://github.com/F-Stack/f-stack.git /data/f-stack

# 查看版本
cat VERSION
```

### 3. 编译DPDK

```bash
cd /data/f-stack/dpdk

# 配置编译选项
# enable_kmods=true 表示编译内核模块（igb_uio等）
meson -Denable_kmods=true build

# 编译
ninja -C build

# 安装（可选）
sudo ninja -C build install

# 验证编译结果
ls -l build/lib/librte_*.a
```

**编译时间**: 第一次编译约需 5-15 分钟，取决于CPU性能。

### 4. 配置大页内存

DPDK需要大页内存来提高性能。

#### 单NUMA节点系统

```bash
# 设置2GB大页内存（1024个2MB大页）
echo 1024 | sudo tee /sys/kernel/mm/hugepages/hugepages-2048kB/nr_hugepages

# 验证设置
cat /sys/kernel/mm/hugepages/hugepages-2048kB/nr_hugepages
# 应该输出: 1024
```

#### 多NUMA节点系统

```bash
# 为每个NUMA节点分配1024个大页
echo 1024 | sudo tee /sys/devices/system/node/node0/hugepages/hugepages-2048kB/nr_hugepages
echo 1024 | sudo tee /sys/devices/system/node/node1/hugepages/hugepages-2048kB/nr_hugepages

# 查看分配情况
cat /proc/meminfo | grep Huge
```

#### 挂载大页文件系统

```bash
# 创建挂载点
sudo mkdir -p /mnt/huge

# 挂载
sudo mount -t hugetlbfs nodev /mnt/huge

# 验证挂载
mount | grep huge

# 永久挂载（添加到/etc/fstab）
echo "nodev /mnt/huge hugetlbfs defaults 0 0" | sudo tee -a /etc/fstab
```

### 5. 关闭ASLR（多进程场景必需）

```bash
# 临时关闭
echo 0 | sudo tee /proc/sys/kernel/randomize_va_space

# 永久关闭（添加到/etc/sysctl.conf）
echo "kernel.randomize_va_space = 0" | sudo tee -a /etc/sysctl.conf
sudo sysctl -p
```

### 6. 绑定网卡到DPDK

#### 加载UIO驱动

```bash
# 加载uio模块
sudo modprobe uio

# 加载igb_uio驱动
sudo insmod /data/f-stack/dpdk/build/kernel/linux/igb_uio/igb_uio.ko

# 验证加载
lsmod | grep uio
```

#### 查看网卡状态

```bash
cd /data/f-stack/dpdk

# 查看当前网卡绑定状态
python3 usertools/dpdk-devbind.py --status

# 输出类似:
# Network devices using kernel driver
# ===================================
# 0000:02:00.0 '82599ES 10-Gigabit' if=eth0 drv=ixgbe unused=igb_uio
```

#### 绑定网卡

**重要**: 绑定前请确保：
1. 不是您正在使用的SSH连接网卡
2. 已记录网卡的PCI地址（如 0000:02:00.0）
3. 已记录原始驱动名（如 ixgbe）

```bash
# 1. 关闭网卡
sudo ifconfig eth0 down

# 2. 绑定到igb_uio
sudo python3 usertools/dpdk-devbind.py --bind=igb_uio eth0

# 或使用PCI地址
sudo python3 usertools/dpdk-devbind.py --bind=igb_uio 0000:02:00.0

# 3. 验证绑定
python3 usertools/dpdk-devbind.py --status

# 输出应该显示:
# Network devices using DPDK-compatible driver
# =============================================
# 0000:02:00.0 '82599ES 10-Gigabit' drv=igb_uio unused=ixgbe
```

#### 恢复网卡（如需）

```bash
# 绑定回原始驱动
sudo python3 usertools/dpdk-devbind.py --bind=ixgbe 0000:02:00.0

# 启动网卡
sudo ifconfig eth0 up
```

### 7. 编译F-Stack

```bash
# 设置环境变量
export FF_PATH=/data/f-stack
export PKG_CONFIG_PATH=/usr/lib64/pkgconfig:/usr/local/lib64/pkgconfig:/usr/lib/pkgconfig

# 编译F-Stack库
cd /data/f-stack/lib
make

# 验证编译结果
ls -l libfstack.a
```

### 8. 安装F-Stack（可选）

```bash
cd /data/f-stack/lib
sudo make install

# 安装后的文件位置:
# - 库文件: /usr/local/lib/libfstack.a
# - 头文件: /usr/local/include/ff_*.h
# - 启动脚本: /usr/local/bin/ff_start
# - 配置文件: /etc/f-stack.conf
```

## 第一个F-Stack应用

### 1. 修改配置文件

```bash
cd /data/f-stack
cp config.ini my_config.ini
vim my_config.ini
```

修改以下关键配置:

```ini
[dpdk]
# CPU核心掩码 (0x1 = CPU0, 0x3 = CPU0+CPU1)
lcore_mask=1

# 启用的端口（已绑定到DPDK的网卡）
port_list=0

[port0]
# 本机IP地址（根据您的网络环境修改）
addr=192.168.1.100
netmask=255.255.255.0
broadcast=192.168.1.255
gateway=192.168.1.1

[freebsd.boot]
# 主机名
hostname=fstack-server

[freebsd.sysctl]
# 最大socket数
kern.ipc.maxsockets=262144
```

### 2. 编译示例程序

```bash
cd /data/f-stack/example
make

# 查看编译结果
ls -l helloworld
```

### 3. 运行示例程序

```bash
# 使用单进程运行
sudo ./helloworld --conf ../my_config.ini --proc-type=primary --proc-id=0
```

**输出示例**:
```
EAL: Detected 8 lcore(s)
EAL: Probing VFIO support...
EAL: PCI device 0000:02:00.0 on NUMA socket 0
EAL:   probe driver: 8086:10fb net_ixgbe
Port 0: link up - speed 10000 Mbps - full-duplex
F-Stack started successfully!
```

### 4. 测试HTTP服务

在另一台机器上测试（或者如果启用了KNI，可以在本机测试）:

```bash
# 使用curl测试
curl http://192.168.1.100/

# 应该返回:
# Welcome to F-Stack!

# 使用ab压测
ab -n 10000 -c 100 http://192.168.1.100/
```

## 运行示例程序

### 示例1: Helloworld HTTP服务器

```bash
cd /data/f-stack/example

# 编译
make

# 单进程运行
sudo ./helloworld --conf ../config.ini --proc-type=primary --proc-id=0
```

### 示例2: Nginx

```bash
cd /data/f-stack/app/nginx-1.25.2

# 配置
bash ./configure --prefix=/usr/local/nginx_fstack --with-ff_module

# 编译
make
sudo make install

# 修改nginx配置
sudo vim /usr/local/nginx_fstack/conf/nginx.conf

# 启动（单进程）
sudo /usr/local/nginx_fstack/sbin/nginx
```

**Nginx配置示例**:
```nginx
user  root;
worker_processes  1;

events {
    worker_connections  102400;
    use kqueue;
}

http {
    include       mime.types;
    default_type  application/octet-stream;
    
    sendfile        on;
    keepalive_timeout  65;
    
    server {
        listen       80;
        server_name  localhost;
        
        location / {
            root   html;
            index  index.html;
        }
    }
}
```

### 示例3: Redis

```bash
cd /data/f-stack/app/redis-6.2.6

# 编译jemalloc
cd deps/jemalloc
./autogen.sh
cd ../..

# 编译Redis
make
sudo make install

# 运行
sudo redis-server --conf ../../../config.ini
```

### 多进程运行

F-Stack支持多进程模式以充分利用多核CPU:

```bash
# 修改config.ini
# lcore_mask=0xf  # 使用CPU 0-3

# 启动主进程
sudo ./helloworld --conf config.ini --proc-type=primary --proc-id=0 &

# 启动从进程
sudo ./helloworld --conf config.ini --proc-type=secondary --proc-id=1 &
sudo ./helloworld --conf config.ini --proc-type=secondary --proc-id=2 &
sudo ./helloworld --conf config.ini --proc-type=secondary --proc-id=3 &

# 查看进程
ps aux | grep helloworld
```

**使用start.sh脚本**:

```bash
# 修改start.sh中的应用路径
vim /data/f-stack/start.sh

# 执行启动脚本
sudo bash /data/f-stack/start.sh
```

## 常见问题

### 1. 编译DPDK失败

**问题**: `meson: command not found`

**解决**:
```bash
pip3 install meson ninja
# 或
sudo apt-get install meson ninja-build  # Ubuntu
sudo yum install meson ninja-build      # CentOS
```

---

**问题**: `pyelftools module not found`

**解决**:
```bash
pip3 install pyelftools --upgrade
```

---

### 2. 大页内存设置失败

**问题**: 设置大页后，可用大页数为0

**检查**:
```bash
# 查看大页状态
cat /proc/meminfo | grep Huge

# 如果HugePages_Free = 0，可能是内存碎片
# 解决方法：重启系统或释放内存
```

**解决**:
```bash
# 尝试释放内存
sudo sync
echo 3 | sudo tee /proc/sys/vm/drop_caches

# 重新设置大页
echo 1024 | sudo tee /sys/kernel/mm/hugepages/hugepages-2048kB/nr_hugepages
```

---

### 3. 网卡绑定失败

**问题**: `Device is currently active, please shut it down first`

**解决**:
```bash
# 关闭网卡
sudo ifconfig eth0 down

# 再次绑定
sudo python3 usertools/dpdk-devbind.py --bind=igb_uio eth0
```

---

**问题**: `No module named 'elftools'`

**解决**:
```bash
pip3 install pyelftools
```

---

### 4. F-Stack运行失败

**问题**: `EAL: Cannot init memory`

**原因**: 大页内存不足

**解决**:
```bash
# 增加大页内存
echo 2048 | sudo tee /sys/kernel/mm/hugepages/hugepages-2048kB/nr_hugepages
```

---

**问题**: `Port 0: link down`

**原因**: 网线未连接或网卡未正确初始化

**解决**:
1. 检查网线连接
2. 检查网卡驱动绑定
3. 查看网卡指示灯

---

**问题**: `Cannot allocate memory for mbuf pool`

**原因**: 内存配置不足

**解决**:
```ini
# 修改config.ini
[dpdk]
# 减小内存池大小
nb_mbuf=65535
```

---

### 5. 无法访问服务

**问题**: 客户端无法连接到F-Stack应用

**检查清单**:

1. **配置文件中的IP是否正确**
```bash
cat config.ini | grep -A 5 "\[port0\]"
```

2. **防火墙是否开放端口**
```bash
# Ubuntu
sudo ufw status
sudo ufw allow 80

# CentOS
sudo firewall-cmd --list-all
sudo firewall-cmd --add-port=80/tcp --permanent
sudo firewall-cmd --reload
```

3. **网络是否可达**
```bash
# 在F-Stack服务器上
ip addr show

# 在客户端
ping 192.168.1.100
telnet 192.168.1.100 80
```

4. **是否启用了KNI**
```ini
# 如果需要本机访问，启用KNI
[kni]
enable=1
method=reject
```

---

### 6. 多进程启动失败

**问题**: 从进程启动失败

**原因**: ASLR未关闭

**解决**:
```bash
# 关闭ASLR
echo 0 | sudo tee /proc/sys/kernel/randomize_va_space

# 验证
cat /proc/sys/kernel/randomize_va_space
# 应该输出: 0
```

---

### 7. 性能不符合预期

**优化建议**:

1. **CPU绑定**
```ini
[dpdk]
lcore_mask=0xf  # 使用独立的物理核心
```

2. **禁用节能模式**
```bash
# 设置CPU为性能模式
for cpu in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor
do
    echo performance | sudo tee $cpu
done
```

3. **调整网卡队列**
```ini
[port0]
nb_rx_desc=2048
nb_tx_desc=2048
```

4. **TCP参数优化**
```ini
[freebsd.sysctl]
net.inet.tcp.sendspace=262144
net.inet.tcp.recvspace=262144
net.inet.tcp.sendbuf_max=16777216
net.inet.tcp.recvbuf_max=16777216
```

---

### 8. 查看日志和调试

**启用详细日志**:

```ini
# config.ini
[dpdk]
log_level=8  # 最详细的日志

# F-Stack日志
fstack_log_level=8
fstack_log_file_prefix=/var/log/f-stack-
```

**查看日志**:
```bash
# DPDK日志
cat /var/log/dpdk.log

# F-Stack日志
cat /var/log/f-stack-0

# 应用日志
cat helloworld.log
```

**使用调试工具**:
```bash
# 查看网卡统计
cd /data/f-stack/tools
./netstat -i

# 查看连接状态
./netstat -an

# 查看系统参数
./sysctl -a | grep tcp
```

---

## 下一步

现在您已经成功运行了F-Stack！接下来可以:

1. **阅读详细文档**
   - [API参考手册](F-Stack_API_Reference_CN.md)
   - [架构详解](F-Stack_Architecture_CN.md)
   - [开发指南](F-Stack_Development_Guide.md)（英文版）

2. **开发自己的应用**
   - 参考 example/main.c
   - 使用 ff_api.h 中的API
   - 集成到现有项目

3. **性能优化**
   - 调整配置参数
   - 使用多进程模式
   - 启用硬件offload

4. **生产部署**
   - 设置监控和告警
   - 配置高可用
   - 进行压力测试

5. **加入社区**
   - GitHub: https://github.com/F-Stack/f-stack
   - Wiki: https://github.com/F-Stack/f-stack/wiki
   - 提交Issue和PR

## 参考资源

- **官方文档**: http://www.f-stack.org/
- **DPDK文档**: https://doc.dpdk.org/
- **FreeBSD网络栈**: https://www.freebsd.org/
- **性能测试结果**: 见仓库中的 PNG 图片
- **问题跟踪**: https://github.com/F-Stack/f-stack/issues

---

**祝您使用F-Stack顺利！如有问题，欢迎提交Issue。**
