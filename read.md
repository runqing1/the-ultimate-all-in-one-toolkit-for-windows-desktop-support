# 桌面运维综合工具箱 v2.0

> 面向集团内网现场运维的 Windows 原生小工具：**打印机修复 + 网络分层诊断 + 分级本机修复**。
> 32 位单 EXE，面向 Windows 7 SP1 / Windows 10；不依赖 Python、.NET、PowerShell。
> 当前仓库主要保存 C 源码、测试、构建脚本和配置模板，**不提交 EXE、ZIP 等可再生成产物**。

---

## 目录

- [1. 先看这一页](#1-先看这一页)
- [2. 现场使用：网络诊断](#2-现场使用网络诊断)
- [3. 网络目标配置手册](#3-网络目标配置手册)
- [4. 网络修复：会改什么、不会改什么](#4-网络修复会改什么不会改什么)
- [5. 现场使用：打印机修复](#5-现场使用打印机修复)
- [6. 报告、日志与机房交接](#6-报告日志与机房交接)
- [7. 它能定位到什么程度](#7-它能定位到什么程度)
- [8. 代码架构与文件地图](#8-代码架构与文件地图)
- [9. 程序入口、命令行与提权约定](#9-程序入口命令行与提权约定)
- [10. 网络诊断实现细节](#10-网络诊断实现细节)
- [11. 结论判定顺序与 findings](#11-结论判定顺序与-findings)
- [12. 打印机修复实现细节](#12-打印机修复实现细节)
- [13. 构建、测试与发布](#13-构建测试与发布)
- [14. 已知限制与维护风险](#14-已知限制与维护风险)
- [15. 实机验收清单](#15-实机验收清单)
- [16. 二次开发检查清单](#16-二次开发检查清单)
- [17. 常见问题](#17-常见问题)
- [18. 版本与许可证](#18-版本与许可证)

---

## 1. 先看这一页

### 1.1 给现场同事的 30 秒说明

1. 把 **`ITDesktopToolbox.exe` 和 `network-targets.ini` 放在同一个文件夹**，再双击 EXE。
2. 首页选择 **“网络诊断” → “开始诊断”**。诊断本身通常不需要管理员权限。
3. 等全部探测结束，先看最上面的 **结论、影响范围、网卡和交接信息**。
4. 点击 **“保存报告”** 或 **“复制结果”**，发给 IT / 网络管理员。完整技术细节在日志里。
5. 修复按钮只在完成一次诊断后开放；涉及网卡、DHCP、Winsock 的操作会请求 UAC，并有风险提示。
6. **不要把“ping 不通百度”直接等同于断网，也不要在未确认时把 IP / DNS 改成公共地址。**

### 1.2 给维护者的 30 秒说明

```bash
# Linux + MinGW 环境下，在项目根目录执行
./build.sh

# 产物
dist/ITDesktopToolbox.exe
dist/network-targets.ini
dist/ITDesktopToolbox.exe.sha256
```

- 三个纯 C 策略测试：`test_policy`、`test_device_policy`、`test_net_policy`。
- 当前共有 **170 行 PASS 输出**：打印机策略 27、设备策略 34、网络策略 109。
- `net_policy.c` 可在 Linux 上直接测试；`network.c`、`network_repair.c`、`network_ui.c`、`main.c` 是 Windows 专用实现，现有自动化测试**没有覆盖真实 Windows API、UAC、UI 和真实网络**。
- 修改结论优先级前，务必阅读 [第 11 节](#11-结论判定顺序与-findings)；修改打印机队列清理前，务必阅读 [第 12、14 节](#12-打印机修复实现细节)。

### 1.3 三条不能误解的边界

| 边界 | 当前事实 |
|---|---|
| **机房远程修复** | **没有实现 SNMP / SSH / 交换机 / 服务器远程写入。** 本工具只能在故障电脑上做只读采集和本机修复。 |
| **故障精确定位** | 单台电脑无法证明“三楼交换机坏了”“一楼某个冲突域断了”或“运营商故障”。必须结合其他电脑、其他网段目标、机房 MAC 表 / 端口 / VLAN / 线路状态。 |
| **ONLINE 的含义** | 仅表示**本次配置的探测目标**成功，不代表所有内网系统、共享打印机、业务服务器和全部互联网服务都正常。 |

### 1.4 当前版本主要功能

- **打印机修复**：保留 v1.x 的服务重启、队列风险确认与有限清理、共享会话保护、设备状态提示。
- **网络诊断**：网卡、链路、IPv4 / APIPA、DHCP、IP 冲突、网关、ARP MAC、同网段、其他内网参考、公网 IP、DNS、HTTPS、代理、多网卡 / VPN 路由。
- **网络本机修复**：刷新 ARP / DNS、DHCP 续订、重启网卡、Winsock 重置。
- **交付能力**：复制结果、保存 UTF-8 文本报告、完整本地日志、机房交接字段。
- **工具箱外壳**：两个功能入口；网络窗口与首页的打开 / 关闭状态保护。

---

## 2. 现场使用：网络诊断

### 2.1 启动与诊断步骤

1. 确认 `network-targets.ini` 与 EXE 同目录。配置文件不存在时程序仍会使用内置默认值，但内网对照能力会减少。
2. 选择 **“网络诊断”**。
3. 点击 **“开始诊断”**。
4. 等待以下项目依次完成：
   - 系统代理与网关 ARP；
   - 网关、同网段参考；
   - 两个其他内网参考；
   - 公网 IP；
   - 指定内网 DNS 的实际解析；
   - 系统 DNS 解析；
   - HTTP / HTTPS 目标。
5. 查看窗口摘要；需要原始证据时，将窗口底部显示的日志路径一并交给维护者。
6. 修复后 **旧结论会失效，必须重新点击“开始诊断”**。

> 每个 ping 目标独立等待 `PingTimeoutMs`，DNS 和 HTTPS 也可能分别等待。目标较多时，诊断持续几十秒并不异常。辅助修复进程若卡住，界面会持续等待，不允许并发执行第二项修复。

### 2.2 按钮什么时候可用

| 按钮 | 可用条件 | 说明 |
|---|---|---|
| **开始诊断** | 没有后台任务时 | 可重新诊断；会重建本次报告和日志上下文。 |
| **刷新 ARP/DNS** | 完成过至少一次诊断 | 不依赖 `target_confirmed`；未提权时仍会启动 helper，helper 要求接口索引非 0，见已知问题。 |
| **续订 DHCP** | 已诊断、`if_index != 0`、修复目标已确认 | 静态 IP 会跳过；执行前还会重新查询 DHCP 状态。 |
| **重启网卡** | 同 DHCP，并有额外断网 / 远程协助风险确认 | 多网卡或 VPN 导致路由无法确认时禁用。 |
| **高级修复** | 完成过诊断；首次点击有 Winsock 风险警告 | 当前只执行 `netsh winsock reset`。 |
| **复制结果 / 保存报告** | 没有后台任务时 | 未完成诊断也可保存，但报告会明确写“尚未完成诊断”。 |
| **关闭** | 没有后台任务时 | 任务运行中不能关闭网络窗口或首页。 |

### 2.3 如何读结论

| 主结论 | 大致含义 | 下一步 |
|---|---|---|
| **所配置的网络探测均正常** | 关键端到端探测成功；HTTPS 成功时会压过网关 ICMP、公网 ICMP、DNS 单项失败等线索。 | 若业务仍异常，检查具体业务系统、打印机、代理和目标服务，不要反复修网络。 |
| **本机网卡、网线或无线连接存在问题** | 未发现可用物理网卡、网卡被禁用或链路未 Up。 | 检查网线、无线、网卡驱动、设备管理器、BIOS / 禁用状态和接入端口。 |
| **未能正常从 DHCP 获取地址** | 没有可用的正常 IPv4；不一定只有 169.254。 | 查本机 DHCP 配置、网线 / 端口、VLAN、DHCP 服务和地址池；不要直接改静态 IP。 |
| **检测到 IP 地址冲突** | Windows 报告重复地址 / DAD 冲突。 | 保留 IP、MAC、时间，让机房查 ARP 表、私设 IP 和 DHCP 地址池。 |
| **本机到网关或本网段的连接缺乏响应** | 网关 ICMP 无回应，且没有其他网段正向参考。 | 结合同网段目标、ARP、其他电脑和交换机端口判断；网关禁 ping 也可能造成该结果。 |
| **本机 IP、网关或路由配置异常** | 没有采集到网关，且没有公网 / HTTPS 成功证据。 | 核对静态配置、DHCP 下发网关、路由和网卡状态。 |
| **其他内网参考目标均不可达** | 已测试的其他内网目标全部失败。 | 查核心、路由、VLAN、上行或这些目标共同依赖的设备；也可能是目标主机 / 防火墙。 |
| **部分其他内网参考目标不可达** | 其他内网目标有成功也有失败。 | 可能涉及某区域、某条路由或某台目标主机；不能直接断言某楼层 / 冲突域故障。 |
| **内网正常，公网 IP 探测失败……** | 没有更高优先级的内网 / 链路结论，公网 IP 探测全失败。 | 结合其他部门、机房出口和运营商线路确认；也可能是 ICMP 被策略丢弃。 |
| **公网 IP 正常，但域名解析失败** | 当前分支通常表示系统 DNS 解析失败。 | 核对网卡 DNS、公司 DNS、DNS 查询策略；可刷新缓存，不要擅自换公共 DNS。 |
| **域名可解析，但 HTTPS 访问失败……** | HTTP / HTTPS 探测失败。 | 检查代理、PAC / WPAD、证书、站点策略、目标网站；未实际测试 DNS 时也可能出现此文案。 |
| **本机和网关基础连通正常，但没有可用的公网端到端探测……** | 没有足够的公网探测配置或成功 / 失败证据。 | 补齐公网 IP、DNS、HTTPS 目标后重新诊断。 |
| **证据不足，无法确定故障层** | 采集失败或现有证据无法落入明确分支。 | 看日志、补齐目标并结合其他电脑；不要强行下结论。 |

### 2.4 现场最有价值的操作：建立“对照组”

单机结果只能提供线索。建议同时记录：

- 同一位置、同一交换机 / 冲突域的另一台电脑；
- 三楼机关单位的一台电脑；
- 一楼另一家公司 / 另一个冲突域的一台电脑；
- 其他楼层或其他网段的稳定服务器 / 网关；
- 如有条件，机房对网关、核心、出口和运营商线路的观察。

判断思路：

| 现象 | 更值得怀疑的方向 |
|---|---|
| 只有一台电脑异常，同位置其他电脑正常 | 本机、网线、墙上模块、接入端口或该电脑 IP / DNS 配置。 |
| 同一楼层 / 冲突域多台电脑异常，其他区域正常 | 该区域接入交换机、VLAN、网关或上联。 |
| 多个区域同时异常，网关 / 内网参考也异常 | 核心、路由、VLAN、公共网关或机房设备。 |
| 内网正常，多个公网目标和多个部门同时异常 | 出口、运营商、防火墙或访问策略。 |
| 公网 IP 通、域名不通 | DNS 配置、DNS 服务或查询策略。 |
| IP 通、域名也能解析，但网页 / HTTPS 不通 | 代理、证书、防火墙、网站自身或访问策略。 |
| 任务栏显示地球 / 电脑图标 | 只是线索，不能替代实际 IP、网关、DNS、HTTPS 分层检测。 |

---

## 3. 网络目标配置手册

### 3.1 文件位置与读取规则

- 文件名固定为 **`network-targets.ini`**。
- 从 **EXE 所在目录**读取，不是从“当前工作目录”读取，也不是从 `%ProgramData%` 读取。
- 文件不存在、打不开、为空、超过 1 MiB 或解码失败时，程序保留默认配置并在日志记录。
- 支持：
  - UTF-8，含 / 不含 BOM；
  - 带 BOM 的 UTF-16 LE；
  - UTF-8 转换失败时回退当前系统 ANSI 代码页（中文 Windows 通常为 GBK）。
- **不支持 UTF-16 BE。** 最稳妥的做法是用记事本保存为 **UTF-8** 或 **ANSI**。
- 修改 INI 后，重新点击“开始诊断”即可；不必重启程序。

### 3.2 完整配置模板

```ini
[Targets]

# 网关
Gateway=auto

# 同网段稳定参考；建议填写另一台长期在线、允许 ping 的主机
SameSubnetReference=

# 两个其他区域 / 网段参考，建议分别代表不同楼层或冲突域
OtherSiteReference1=
OtherSiteReference2=

# 公网 IPv4 目标
PublicIP1=223.5.5.5
PublicIP2=114.114.114.114
PublicIP3=

# 公司内网 DNS；会实际查询 DNSResolveName，不只是 ping
InternalDNS1=
InternalDNS2=

# 兼容旧配置的别名：DNS1 / DNS2 等价于 InternalDNS1 / InternalDNS2
# DNS1=
# DNS2=

# 系统 DNS 与指定内网 DNS 查询的 A 记录名称
DNSResolveName=www.baidu.com

# 接受 http:// 和 https://
HTTPS1=https://www.baidu.com
HTTPS2=
HTTPS3=

# ICMP 超时，单位毫秒，允许 500–10000
PingTimeoutMs=1500
```

> INI 注释实际支持 `;` 和 `#`，二者必须位于一行开头。上面为方便阅读使用 `#`，仓库模板使用 `;`。**不支持行尾内联注释。**

### 3.3 键值详表

| 键 | 默认值 | 填写内容 / 作用 | 留空或特殊值 |
|---|---|---|---|
| `Gateway` | `auto` | 网关 ICMP 探测目标。`auto` 使用所选网卡的第一个 IPv4 网关；也可显式填一个 IPv4。 | 留空：关闭网关 ping。显式地址不一定是本机真实网关，填错会误导。 |
| `SameSubnetReference` | 空 | 同网段另一台稳定主机的 IPv4，用于区分“只有网关不回应”和“本网段也不通”。 | 留空：不测试，也不参与范围判断。 |
| `OtherSiteReference1` | 空 | 其他楼层 / 公司 / 网段的稳定 IPv4。 | 留空：不测试。 |
| `OtherSiteReference2` | 空 | 第二个其他区域参考。两个目标分别记录成功 / 失败。 | 留空：不测试。 |
| `PublicIP1` | `223.5.5.5` | 公网 IPv4，用于绕开 DNS 测试 IP 层连通。 | 显式留空：清空该槽位。 |
| `PublicIP2` | `114.114.114.114` | 第二个公网 IPv4。 | 同上。 |
| `PublicIP3` | 空 | 第三个公网 IPv4。 | 同上。 |
| `InternalDNS1` | 空 | 第一台指定 DNS；程序直接向它查询 `DNSResolveName` 的 A 记录。 | 留空：不测试指定服务器。 |
| `InternalDNS2` | 空 | 第二台指定 DNS。 | 同上。 |
| `DNS1` / `DNS2` | 空 | `InternalDNS1/2` 的兼容别名。 | 与正式键同时出现时，按文件顺序后者覆盖前者。 |
| `DNSResolveName` | `www.baidu.com` | 系统 DNS 和指定 DNS 都查询的名称；查询绕过缓存、hosts 和 NetBT。 | 留空：不执行 DNS 测试，包括指定内网 DNS。 |
| `HTTPS1` | `https://www.baidu.com` | HTTP / HTTPS URL，使用 HEAD；任意 100–599 状态码都算传输成功。 | 留空：禁用该 URL。 |
| `HTTPS2` / `HTTPS3` | 空 | 另外两个 HTTP / HTTPS 目标。 | 同上。 |
| `PingTimeoutMs` | `1500` | ICMP 超时；HTTPS 的 resolve / connect / send / receive 超时分别使用该值的 2 倍。 | 仅接受 500–10000；非法值保留调用前的值，通常为 1500。 |

### 3.4 容易踩的配置坑

1. **缺键与显式留空不同**
   缺少 `PublicIP1` 会保留默认值；写 `PublicIP1=` 会清空并禁用它。想恢复默认，可删除该行或填回默认地址。

2. **解析阶段不校验 IP / URL**
   填错的 IP 会在探测时失败，而不是提示“配置无效”。请只填 IPv4；不要把域名填入 `PublicIP`、`InternalDNS` 或参考地址。

3. **不要写行尾注释**

   ```ini
   ; 正确：整行注释
   PublicIP1=223.5.5.5

   ; 错误：值可能变成“223.5.5.5 ; 电信 DNS”
   PublicIP1=223.5.5.5 ; 电信 DNS
   ```

4. **数组容量不等于可配置键数量**
   内部部分数组有 4 个槽位，但 INI 只公开 `PublicIP1/2/3`、`HTTPS1/2/3`、`InternalDNS1/2`。新增 `PublicIP4` 等不会被解析。

5. **文本长度有限**
   每个文本值最多保存 255 个宽字符；单行最多读取 1023 个宽字符。普通 IPv4 / URL 足够，不要在 INI 中粘贴大段说明。

6. **不要保存任何凭据**
   此文件不需要、也不应填写交换机、VPN、域管理员、数据库或运营商账号密码。

7. **参考目标必须“长期在线且允许探测”**
   优先使用服务器、三层网关或明确允许 ICMP 的终端。普通电脑关机、防火墙禁 ping 都可能制造“不可达”的假线索。

---

## 4. 网络修复：会改什么、不会改什么

所有修复都应遵循“**先诊断、逐项确认、修复后重测**”。

| 级别 | 操作 | 实际行为 | 风险与限制 |
|---|---|---|---|
| 1 | **刷新 ARP/DNS** | `FlushIpNetTable(if_index)`；动态调用 `DnsFlushResolverCache`。两者都成功才显示完全成功。 | 不改 IP、DNS、路由、代理；ARP 刷新可能造成短暂的地址重新解析。 |
| 2 | **DHCP 续订** | 重新读取网卡 `Dhcpv4Enabled`，确认启用后调用 `IpReleaseAddress` / `IpRenewAddress`。 | 静态 IP 跳过；查询不到 DHCP 状态或状态不是启用时不执行。不要把它当成“改成静态 IP”的工具。 |
| 3 | **重启网卡** | `SetIfEntry` 先将管理状态设为 DOWN，3 秒后设为 UP；失败时等待 2 秒再重试启用一次。 | 会短暂断网；远程桌面 / 远程协助可能断开。若最终启用失败，需要人工到“网络连接”或设备管理器处理。 |
| 4 | **Winsock 重置** | 隐藏窗口执行 `netsh.exe winsock reset`。 | 可能影响 VPN、虚拟机、抓包、安全客户端或专用网络组件，通常需要重启。**不执行 `netsh int ip reset`。** |

### 4.1 明确不会做的事情

- 不删除静态 IP、DNS、默认网关或路由配置；
- 不自动改成公共 DNS；
- 不关闭系统代理、PAC / WPAD 或防火墙；
- 不禁用 VPN / 虚拟机网卡；
- 不修改交换机、VLAN、DHCP 服务器、DNS 服务器、运营商设备；
- 不执行交换机配置备份、远程命令、SNMP 写入或固件操作；
- 不删除网络配置文件；
- 不在无人确认时重启电脑。

### 4.2 UAC 与 helper 参数

未提权时，程序通过 `ShellExecuteExW` + `runas` 启动自身：

```text
ITDesktopToolbox.exe --net-helper <action> <if_index> "<log_path>"
```

- 合法 `action`：`flush`、`dhcp`、`restart`、`winsock`。
- 除 `winsock` 外，`if_index` 不能为 0。
- helper 会再次校验动作和接口索引。
- 父进程等待 helper 退出；先等 120 秒，超时后继续等待，避免并发网络修改。
- helper 日志路径只接受：
  - 直接位于 `%ProgramData%\PrinterRepair\Logs` 的 `.log` 文件；
  - 或直接位于 `%TEMP%`、文件名以 `PrinterRepair_` 开头的 `.log` 文件。
- 不合法的父日志路径不会被追加，helper 会创建自己的日志。该检查是词法白名单，**不是完整路径规范化、符号链接或 ACL 沙箱**。

---

## 5. 现场使用：打印机修复

### 5.1 启动后会发生什么

1. 从首页进入“打印机修复”。
2. 程序检查当前进程是否已提权，或是否能管理 `Spooler` 与 `LanmanServer`。
3. 权限不足时通过 `runas` 以 `--printer` 参数请求 UAC；用户取消则不执行修复。
4. 主窗口初始化后约 **80 ms 自动开始修复**，没有单独的“开始修复”按钮。
5. 修复在后台线程执行，期间不能关闭窗口中止任务，只能等待完成。
6. 完成后显示摘要、打印机列表和设备提示；可复制结果、打开日志、打开打印队列或检查当前用户打印首选项。

### 5.2 实际执行顺序

1. 开始日志并再次检查权限。
2. 查询 `Spooler` 和 `LanmanServer` 的状态、启动类型、退出码。
3. 枚举本机 **全部共享会话**，用于决定是否能安全重启 Server。
4. 确定后台打印目录：
   - 默认 `%Windows%\System32\spool\PRINTERS`；
   - 读取 `HKLM\SYSTEM\CurrentControlSet\Control\Print\Printers\DefaultSpoolDirectory`，存在时使用配置值；
   - 计算该目录是否属于允许自动清理的默认系统目录。
5. 初次枚举打印机并扫描队列文件；初次扫描结果**不直接用于删除决策**。
6. **无条件重启 Print Spooler 及其活动依赖服务**：
   - 记录活动依赖；
   - 先停依赖，再停 Spooler；
   - 无论停止是否完全成功，都尝试启动 Spooler；
   - 逆序尝试恢复依赖。
7. 再次枚举打印机、查询 Spooler 是否严格处于 `SERVICE_STOPPED`，并重新扫描队列。
8. 生成策略计划，按需进入队列清理。
9. 按需重启 / 启动 `LanmanServer`。
10. 最终查询服务、记录 USB 打印设备、枚举打印机并生成摘要。

### 5.3 队列清理：必须先看确认框

只有同时满足以下条件才可能删除队列文件：

- 策略计划包含 `PLAN_CLEAR_QUEUE`：重启后 Spooler 严格为 `SERVICE_STOPPED`，且扫描到队列文件；
- 队列目录通过默认系统目录白名单；
- 用户在确认框中明确选择“是”；
- 为清理再次停止 Spooler 及依赖成功。

删除范围非常窄：

- 只处理目标目录第一层，**不递归**；
- 只删除非目录、最终扩展名为 `.SPL` / `.SHD` 的文件；
- 不删除驱动、端口、打印机配置、注册表或其他文件；
- **不备份，不区分文件属于哪个打印任务，删除后需要重新打印。**

以下情况不会清理：

- 用户取消；
- 自定义后台目录、其他盘、父目录、路径穿越或不在白名单；
- 第二次停止 Spooler 失败；
- 队列扫描失败或状态未知；
- 没有扫描到匹配文件。

> **重要：当前“无法读取打印机状态，所以不会触发删除队列”和最终“队列文件未被擅自删除”的提示，并不总能代表实际执行路径。** 代码中的清理条件没有强制检查打印机枚举是否成功。维护者应优先修正这一语义或增加保护，不能只改文案。详见第 14 节。

### 5.4 LanmanServer 为什么可能跳过

- Server 最初在运行、会话枚举成功且没有会话：允许重启。
- 发现任意共享会话：跳过，避免打断其他用户访问共享。
- 首次枚举失败：不满足安全条件，跳过。
- 真正停止前还会重新枚举；重新枚举失败或发现会话也会跳过。
- Server 最初未运行：计划启动它，不再做“是否有人连接”的运行中检查。
- **Server 因共享会话或枚举失败而跳过，通常不影响最终“修复成功”判定。**

### 5.5 打印首选项与共享打印机

- “检查打印首选项”只读取当前用户默认 DEVMODE，不会自动修改。
- 打开前有确认提示；UAC 使用了不同管理员账号，或用户 / 会话查询失败时，该按钮会禁用，避免查看或修改另一账号的首选项。
- “共享 / 网络打印机”主要依据打印机名、`pServerName` 或端口中的 UNC 主机字符串进行**启发式判断**，并不是直接读取 `PRINTER_ATTRIBUTE_SHARED`。
- 对真正连接到另一台电脑或打印服务器的共享打印机，本机修复不能替代共享主机 / 服务器侧处理。

### 5.6 “修复成功”到底意味着什么

`repair_succeeded` 只有在以下条件全部满足时才为真：

- 最终 Spooler 为 `SERVICE_RUNNING`；
- 最终 `EnumPrintersW` 成功，即打印后台可响应；
- 无队列删除失败；
- 无清理前停止失败；
- 无 Spooler 停止过程失败；
- 无 Server 启动 / 停止错误；
- 无依赖服务恢复失败。

以下情况**不阻止成功**：

- Server 因共享会话被安全跳过；
- 用户取消队列清理；
- 仍有缺纸、离线、卡纸等人工设备提示；
- 没有枚举到打印机；
- USB 设备枚举失败；
- 打印机列表超过 UI 上限被截断。

因此，“服务已恢复”不等于“打印机硬件、驱动、网络和耗材都正常”。

---

## 6. 报告、日志与机房交接

### 6.1 网络报告包含什么

点击“保存报告”会生成 UTF-8 文本，默认文件名类似：

```text
network-report_20261213_153000.txt
```

内容包括：

- 报告时间、计算机名；
- 未诊断 / 已过期警告；
- 主结论文案与 `Findings: 0x........`；
- 网卡名称、描述、GUID、MAC；
- IPv4、掩码、网关、网关 ARP MAC；
- 接口索引、路由索引、修复目标是否确认；
- DHCP 开关、DHCP 服务器、DNS 列表；
- 配置的网关、同网段、两个其他内网目标及其 tested / reachable；
- 公网 IP、DNS、HTTPS 配置；
- 主要证据位；
- 完整日志路径（只引用，不复制日志正文）。

保存后程序会打开资源管理器并选中报告文件。若资源管理器调用失败，至少保留报告文件本身。

### 6.2 日志位置

首选：

```text
%ProgramData%\PrinterRepair\Logs\repair_YYYYMMDD_HHMMSS_PID.log
```

例如：

```text
C:\ProgramData\PrinterRepair\Logs\repair_20261213_153000_1234.log
```

首选位置无法打开时回退：

```text
%TEMP%\PrinterRepair_YYYYMMDD_HHMMSS_PID.log
```

- 日志为 UTF-8、追加写入，含 BOM、本地时间和毫秒。
- 记录计算机名、用户名、是否提权、服务状态、API 错误码、详细探测结果等。
- 每行刷新，便于程序异常退出后保留最后位置。
- 网络提权 helper 可追加到同一个合法日志。

### 6.3 隐私与外发注意事项

日志可能包含：

- 计算机名、Windows 用户名；
- 打印机名称、共享服务器、端口；
- 打印任务文档名和提交者用户名；
- 网卡 GUID、MAC、IP、DNS、网关、USB 设备路径和硬件 ID；
- 网络目标、代理字符串和错误信息。

**外发前先确认单位规定；不要把不需要的整份日志上传到公开仓库或公共网盘。** 项目源码和 `network-targets.ini` 模板不应包含真实密码、令牌、个人数据或敏感网络拓扑。

### 6.4 给网络管理员的交接模板

```text
故障时间：
计算机名 / 使用人：
故障网卡名称：
本机 MAC：
IPv4 / 掩码：
网关：
网关 ARP MAC：
DHCP 状态 / 服务器：
DNS：
同网段参考结果：
其他区域参考 1 / 2：
公网 IP / DNS / HTTPS 结果：
是否多网卡 / VPN：
程序主结论：
报告文件：
日志文件：
```

请管理员结合交换机 MAC 表、接入端口、VLAN、ARP 表、上联口、DHCP / DNS 服务和出口状态判断。**这些数据用于协助查询，不等于程序已经定位到某个端口。**

---

## 7. 它能定位到什么程度

### 7.1 可以较有把握地区分

- 网卡被禁用、链路未连接、没有正常 IPv4；
- Windows 报告 IP 地址冲突；
- 未采集到网关、DHCP 配置异常；
- 本机到网关 / 同网段 / 其他内网参考的探测差异；
- 公网 IP 与 DNS、HTTPS、代理之间的差异；
- 多网卡、VPN / 虚拟接口路由造成的诊断和修复歧义；
- 本机缓存、DHCP 续租、网卡管理状态、Winsock 等可尝试修复的层次。

### 7.2 不能仅凭单机证明

- 具体哪一台交换机、哪一个端口、哪一层楼损坏；
- 某个冲突域内所有电脑是否同时故障；
- 核心、汇聚、接入、VLAN、DHCP、DNS、出口或运营商中的哪一个是唯一根因；
- 某台被 ping 的服务器是“网络不通”还是“主机关机 / 禁 ping / 防火墙拦截”；
- 公网 ICMP 失败是否等于运营商中断；
- HTTPS 失败是否等于整个互联网断开；
- 修复后业务打印机、共享目录或业务系统一定恢复。

### 7.3 为什么不能远程修机房

当前没有机房设备的管理协议、凭据、授权模型、配置备份和回滚机制。即使同事愿意提供 SNMP / SSH 凭据，也不应把凭据写进 INI、EXE 或聊天记录。未来若增加机房侧能力，应作为独立、分权、可审计的模块设计，而不是把交换机密码塞进本机诊断工具。

---

## 8. 代码架构与文件地图

### 8.1 目录结构

```text
.
├── read.md                     # 本文档
├── LICENSE                     # 远端仓库原有 Apache-2.0 许可证
├── .gitignore                  # 忽略 build/dist、二进制和临时文件
├── build.sh                    # Linux + MinGW 构建与策略测试
├── network-targets.ini         # 网络目标配置模板
├── src/
│   ├── main.c                  # Windows 入口、打印机 GUI/UAC/单实例/命令行分发
│   ├── repair.[ch]             # 打印机修复编排、权限与最终成功判定
│   ├── repair_policy.[ch]      # 队列文件、目录白名单、修复计划等纯策略
│   ├── repair_services.[ch]    # SCM 服务控制、依赖恢复、共享会话
│   ├── repair_print.[ch]       # 打印机/作业/DEVMODE/USB/队列文件与目录
│   ├── repair_log.[ch]         # UTF-8 日志、进度、动态摘要
│   ├── device_policy.[ch]      # 设备状态、端口类型、UNC 主机纯策略
│   ├── net_policy.[ch]         # INI、网络结论、目标确认、helper 路径纯策略
│   ├── network.[ch]            # 网卡采集、ICMP/DNS/HTTP/ARP/报告
│   ├── network_repair.c        # 网络本机修复与提权 helper
│   ├── network_ui.[ch]         # 网络窗口、线程、按钮和报告保存
│   ├── toolbox_home.[ch]       # 工具箱首页
│   ├── app.rc                  # 版本资源与 manifest 引用
│   └── app.manifest            # x86、asInvoker、Win7+、Common Controls 6、DPI
└── tests/
    ├── test_policy.c           # 打印机队列/目录/计划测试
    ├── test_device_policy.c    # 设备状态/端口/UNC 测试
    └── test_net_policy.c       # INI、结论、目标确认、helper 路径测试
```

### 8.2 模块依赖关系

```text
main.c ───────────────┬─ toolbox_home.c ─ network_ui.c
                      │                         ├─ network.c ─ net_policy.c
                      │                         └─ network_repair.c
                      └─ 打印机 GUI
                            └─ repair.c
                               ├─ repair_policy.c
                               ├─ repair_services.c
                               ├─ repair_print.c ─ device_policy.c
                               └─ repair_log.c
```

- `net_policy.c` 不依赖 Winsock / Windows 网络 API，可在 Linux 用普通 C 编译器测试。
- `repair_policy.c`、`device_policy.c` 同样保持纯策略性质。
- `repair.h` 同时定义网络模块复用的 `RepairContext`，所以 `network.h` 会包含它。
- `network_ui.c` 使用单个静态 `NetWindow net`，不是多窗口 / 多文档架构。

### 8.3 重要共享常量

| 常量 | 值 / 含义 |
|---|---|
| `REPAIR_PATH_CCH` | 1024，路径与日志缓冲的宽字符容量。 |
| `REPAIR_SUMMARY_CCH` | 初始 2048，可动态增长。 |
| `REPAIR_MAX_PRINTERS` | 32，UI 打印机选择列表上限；日志可记录更多。 |
| `NET_TEXT_CCH` | 256，单个 INI 文本槽容量。 |
| `NET_MAX_TARGETS` | 4，内部部分目标数组容量；INI 不一定全部暴露。 |
| 其他内网参考 | 固定 2 个。 |
| 网络适配器显示缓冲 | 256 宽字符。 |
| 服务依赖跟踪上限 | 24 个。 |
| 本地作业显示 / 记录上限 | 64 个。 |

---

## 9. 程序入口、命令行与提权约定

### 9.1 `wWinMain` 分发顺序

位于 `src/main.c`：

1. `--printer`：第一个参数匹配时进入打印机模块。
2. `--net-helper <action> <if_index> <log_path>`：至少 5 个参数时进入网络 helper。
3. 无参数或其他参数：进入工具箱首页。

没有控制台模式、静默修复、自动确认、指定打印机、指定报告路径等参数。

### 9.2 权限模型

- `app.manifest` 为 `asInvoker`，不会一启动就强制 UAC。
- **打印机模块**：已提权，或能以 `SERVICE_QUERY_STATUS | SERVICE_START | SERVICE_STOP` 同时打开 Spooler 和 LanmanServer，即可继续；否则请求 `runas`，重启参数固定为 `--printer`。
- **网络诊断**：普通用户即可执行大部分只读采集；`SendARP`、`GetAdaptersAddresses`、ICMP、DNS、WinHTTP 不要求管理员。
- **网络修复**：具体操作时按需请求 UAC；helper 本身不会再次验证令牌是否提升，直接以普通身份调用时后续系统 API 可能失败。
- 不等待打印机 UAC 新进程结束，也不通过退出码传递修复结果；网络 helper 则等待退出码。

### 9.3 单实例与窗口

- 打印机模块使用互斥体 `Local\CompanyPrinterRepair_v1`，并按旧窗口类 / 标题查找已有窗口。
- 网络窗口通过 `net.hwnd` 和 `IsWindow` 防止重复打开，重复操作会前置已有窗口。
- 网络窗口打开时首页禁用，关闭后恢复；网络窗口未关闭时首页不能直接退出。

---

## 10. 网络诊断实现细节

### 10.1 网卡枚举与选择

只把以下接口视为物理网卡：

- `IF_TYPE_ETHERNET_CSMACD`：以太网；
- `IF_TYPE_IEEE80211`：无线。

VPN、虚拟机、隧道等不计入物理 / 活动物理网卡数量，但路由指向它们时会记录 `route_nonphysical`。

选择顺序：

1. 通过 `GetBestInterfaceEx` 查询到以下目标的最佳 IPv4 接口：
   - `PublicIP1`；
   - `SameSubnetReference`；
   - `OtherSiteReference1`；
   - 显式 `Gateway`（非 `auto`）。
2. 都无法获得时，查询到 `223.5.5.5` 的路由作为最后参考。
3. 路由接口是物理网卡：优先选择。
4. 只有一个活动物理网卡：选择它。
5. 否则按“已 Up 且有单播地址的以太网 3 分、无线 2 分”排序。
6. 最后回退到链表中的第一个物理网卡，用于展示禁用 / 未连接状态。

修复目标确认函数 `net_target_is_confirmed`：

- `if_index == 0`：不确认；
- 路由索引非 0：必须等于所选接口；
- 路由未知且只有一个物理网卡：确认；
- 路由未知且有多个物理网卡：只有一个活动网卡且选中它时才确认。

### 10.2 重要限制：探测没有绑定所选网卡

`IcmpSendEcho`、`DnsQuery_W`、WinHTTP **都没有指定源接口**。实际探测仍由 Windows 路由表决定。

因此：

- 报告中选中的网卡不一定承载所有 ping / DNS / HTTPS 流量；
- VPN 可能让公网探测走 VPN；
- “目标已确认”主要保护 DHCP / 网卡重启，并不证明所有探测都走该网卡；
- 多网卡现场最好先禁用无关 VPN / 虚拟 / 无线连接，再诊断。

### 10.3 IPv4、DHCP、冲突与网关采集

使用 `GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_INCLUDE_PREFIX)`：

- 最多 4 次缓冲重试，缓冲上限 16 MiB；
- `OperStatus == IfOperStatusUp` 视为链路 Up；
- `GetIfEntry` 的 `dwAdminStatus` 用于判断是否被管理禁用；查询失败时默认仍按启用处理；
- 首个非 `0.0.0.0`、非 `169.254.*` 地址成为报告 IPv4；
- APIPA 可与正常 IPv4 同时存在，只有 `valid_ip == 0` 时才进入 DHCP 主结论；
- `DadState == IpDadStateDuplicate` 时标记 IP 冲突，不是主动扫描整个网段；
- `Dhcpv4Server` 非空且非 `0.0.0.0` 时认为发现 DHCP 服务器；
- `gateway_count` 只统计**所选网卡**的 IPv4 网关数，不是整机所有网卡的网关总数；
- `SendARP` 获取当前网关 ARP MAC，只用于报告，不参与主结论；
- `GetAdaptersAddresses` 彻底失败时设置 `adapter_query_failed`，避免直接把“查询失败”说成“没插网线”。

### 10.4 ICMP

- 使用 `IcmpSendEcho`、32 字节固定载荷、TTL 64；
- 只有 `IP_SUCCESS` 算可达；
- 每个目标单独计时；
- 公网 IP、其他内网目标等均为“任一成功即该类证据成功”，但每个目标的细节写入日志；
- 显式 `Gateway` 即使不是当前网卡网关也会被 ping；
- ICMP 无回应可能来自禁 ping、防火墙、策略、路由或链路问题，不能单独作为根因。

### 10.5 DNS

`DnsQuery_W` 查询 A 记录，选项：

```text
DNS_QUERY_BYPASS_CACHE
DNS_QUERY_NO_HOSTS_FILE
DNS_QUERY_NO_NETBT
```

- 指定服务器：通过 `IP4_ARRAY` 传入一个 IPv4 DNS；
- 系统 DNS：服务器参数为 `NULL`；
- 任一指定内网 DNS 成功，`internal_dns_ok = 1`；
- 指定 DNS 查询失败后，额外 ping 该服务器，但 ping 结果不参与策略；
- 指定内网 DNS 成功、系统 DNS 失败时，增加 `NET_FINDING_DNS_CLIENT_MISMATCH`；
- 不测试 AAAA、DoH、DoT，也不逐台测试系统 DNS。

### 10.6 HTTP / HTTPS 与代理

- `WinHttpCrackUrl` 解析 URL；
- 发送 `HEAD`，路径为空时使用 `/`；
- 根据 URL scheme 决定是否 TLS；
- 超时为 `PingTimeoutMs * 2`，分别设置 resolve / connect / send / receive；
- **100–599 都算传输成功**，包括 401、403、404、500；
- 任一 URL 成功即 `https_reachable = 1`；
- Windows 6.3+ 使用 `WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY`；
- Win7 / 旧系统读取当前用户 IE 显式代理和 bypass，失败时回退默认代理配置；
- `collect_proxy` 动态读取 WinINET option 38；
- `proxy_enabled` 来自访问类型 3；`proxy_auto_config` 是对代理字符串中 `://` / `.pac` 的启发式判断，不是直接读取 `AutoConfigUrl`；
- WinINET 检测结果与 WinHTTP 实际使用的代理不能简单视为完全一致。

---

## 11. 结论判定顺序与 findings

### 11.1 先看 findings，再看 primary

- `NetEvidence`：采集到的原始/归类证据。
- `NetConclusion.findings`：位掩码，可同时包含多条线索。
- `NetConclusion.primary`：按固定优先级选出的一个主结论。
- `NetConclusion.scope`：对影响范围的谨慎分类。

**不要为了让文案“更合理”而随意调整分支顺序。** 在内网失败、公网成功、无网关、DNS / HTTPS 失败之间，顺序会直接改变结果。

### 11.2 当前主结论优先级

1. 网卡查询失败，且 HTTPS、公网 IP 均未成功 → `UNKNOWN`。
2. 网卡不存在、被禁用或链路未连接 → `LOCAL_LINK`。
3. IP 冲突 → `IP_CONFLICT`。
4. 无有效 IPv4 → `DHCP`。
5. 任一已测试的其他内网目标失败：
   - 有成功、有失败 → `INTRANET_PARTIAL`；
   - 全部失败 → `INTRANET_CORE`。
6. HTTPS 或公网 IP 至少一个成功：
   - HTTPS 成功 → `ONLINE`；
   - 否则系统 DNS 已测试且失败 → `DNS`；
   - 否则配置了 HTTPS 但失败 → `PROXY_OR_HTTPS`；
   - 否则 → `ONLINE`。
7. 未配置网关 → `LOCAL_CONFIG`。
8. 网关探测启用、网关无回应且 `other_ok == 0` → `GATEWAY_ACCESS`。
9. 配置公网 IP 且全部失败 → `EGRESS_OR_POLICY`。
10. 系统 DNS 已测试且失败 → `DNS`。
11. 配置 HTTPS 且失败 → `PROXY_OR_HTTPS`。
12. `valid_ip && gateway_reachable` → `INTRANET_OK_PUBLIC_UNKNOWN`。
13. 其余 → `UNKNOWN`。

### 11.3 findings 位表

| 位 | 宏 | 含义 |
|---|---|---|
| 0 | `NET_FINDING_LINK_DOWN` | 链路未连接。 |
| 1 | `NET_FINDING_ADAPTER_DISABLED` | 网卡被禁用。 |
| 2 | `NET_FINDING_APIPA` | 存在 169.254 地址；不一定没有正常地址。 |
| 3 | `NET_FINDING_NO_GATEWAY` | 未采集到网关。 |
| 4 | `NET_FINDING_GATEWAY_NO_REPLY` | 启用了网关探测但无回应。 |
| 5 | `NET_FINDING_SAME_SUBNET_NO_REPLY` | 配置的同网段参考无回应。 |
| 6 | `NET_FINDING_INTRANET_OUTAGE` | 其他内网参考全部失败。 |
| 7 | `NET_FINDING_PUBLIC_IP_FAIL` | 配置的公网 IP 全部失败。 |
| 8 | `NET_FINDING_DNS_FAIL` | 系统 DNS 测试失败。 |
| 9 | `NET_FINDING_HTTPS_FAIL` | 配置的 HTTPS / HTTP 目标全部失败。 |
| 10 | `NET_FINDING_PROXY` | 检测到代理或代理自动配置线索。 |
| 11 | `NET_FINDING_MULTI_GATEWAY` | 所选网卡有多个网关地址。 |
| 12 | `NET_FINDING_DHCP_NO_SERVER` | DHCP 启用且有有效 IP，但未发现 DHCP 服务器字段。 |
| 13 | `NET_FINDING_MULTIPLE_ADAPTERS` | 多个活动物理 / 无线网卡。 |
| 14 | `NET_FINDING_DNS_CLIENT_MISMATCH` | 指定内网 DNS 可解析，而系统 DNS 失败。 |
| 15 | `NET_FINDING_ADAPTER_QUERY_FAIL` | 网卡枚举 API 失败。 |
| 16 | `NET_FINDING_INTRANET_PARTIAL` | 其他内网参考部分失败。 |
| 17 | `NET_FINDING_ROUTE_NONPHYSICAL` | 路由使用 VPN、虚拟或其他非物理接口。 |

IP 冲突目前没有独立 finding 位，只体现在 `primary`、证据字段和摘要中。

### 11.4 scope 枚举

| 值 | 含义 |
|---|---|
| `NET_SCOPE_UNKNOWN` | 证据不足，不推断范围。 |
| `NET_SCOPE_THIS_PC_ONLY` | 更偏本机链路 / 配置；仍不排除网线、端口等外部因素。 |
| `NET_SCOPE_LOCAL_SEGMENT` | 本机到所在网段 / 接入层，可能涉及 DHCP、VLAN、地址冲突或端口。 |
| `NET_SCOPE_MULTIPLE_SEGMENTS` | 已配置的其他内网参考均失败，需查共同依赖。 |
| `NET_SCOPE_INTRANET_REFERENCE` | 部分内网参考异常，只代表这些参考点之间存在差异。 |
| `NET_SCOPE_PUBLIC_INTERNET` | 公网探测失败，可能涉及出口、运营商或策略。 |

---

## 12. 打印机修复实现细节

### 12.1 队列目录白名单

`repair_policy_spool_directory_allowed` 只允许：

```text
<Windows 目录>\System32\spool\PRINTERS
```

- 比较时去除末尾反斜杠；
- Windows 目录前缀匹配后，剩余路径必须严格等于 `\system32\spool\printers`；
- 仅 ASCII 大小写不敏感；
- 自定义 Spool 目录、其他盘、父目录、`.\` / `./`、路径穿越等都会拒绝；
- 32 位程序在 64 位 Windows 上会动态关闭 WOW64 文件系统重定向，并以 `KEY_WOW64_64KEY` 读注册表；
- 当前没有做真实路径、重解析点或符号链接解析。

### 12.2 服务控制

- 服务状态等待通常最长 30 秒，每 250 ms 轮询；
- 不修改服务启动类型，禁用服务只提示；
- 停止依赖前最多记录 24 个活动依赖；超出上限会在停止任何服务前中止停止树；
- 停止失败后仍尝试启动根服务并恢复已记录依赖；
- `restart_spooler` 曾将 `START_PENDING` 视为启动成功，但最终成功要求严格 `RUNNING`；
- 最终 `EnumPrintersW` 成功只说明后台可响应，不代表打印机硬件健康。

### 12.3 打印机枚举与设备状态

- 使用 `PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS` 和 `PRINTER_INFO_2W`；
- 最多 3 次缓冲重试；
- UI 下拉框最多 32 台，超出设置截断标记；日志可记录更多；
- 本地作业只枚举前 64 个；
- 仅对“非共享且端口为 USB / LPT / COM”的打印机报告部分作业状态；
- `USER_INTERVENTION` 不会被直接断言为卡纸；
- 普通 `ERROR` 只归为未知错误；
- `SERVER_UNKNOWN` 不会被直接称为离线；
- `SERVER_OFFLINE` 会给出离线提示；
- 不发送厂商复位指令，不执行拆机、取卡纸或耗材操作。

### 12.4 日志和摘要

- `RepairContext.summary` 动态增长，避免固定小缓冲截断所有打印机提示；
- 进度通过回调发送到 GUI；
- 网络模块复用同一日志与摘要机制；
- 打印机任务结束会关闭日志；
- 网络诊断日志通常保持到下次诊断或网络窗口销毁。

---

## 13. 构建、测试与发布

### 13.1 环境

已使用的构建环境：

- Linux；
- `i686-w64-mingw32-gcc`；
- `i686-w64-mingw32-windres`；
- `i686-w64-mingw32-strip`；
- 本机 C 编译器 `cc`，用于运行纯策略测试。

Debian / Ubuntu 系缺少 MinGW 时可安装：

```bash
sudo apt-get update
sudo apt-get install -y gcc-mingw-w64-i686
```

沙箱或精简系统可能在命令之间重置软件包，需要重新安装。

### 13.2 一键构建

```bash
cd /path/to/printer-repair
./build.sh
```

`build.sh` 会：

1. 用本机 `cc` 编译并运行三个策略测试；
2. 编译 `src/app.rc`；
3. 用 `-std=c99 -O2 -Wall -Wextra -Werror` 编译全部源码；
4. 定义 `UNICODE`、`_UNICODE`、`WINVER=0x0601`、`_WIN32_WINNT=0x0601`；
5. 静态链接 GCC 运行库，启用 NX、ASLR 和 Windows GUI 子系统；
6. 链接：
   - `advapi32`、`shell32`、`user32`、`gdi32`、`comctl32`；
   - `comdlg32`、`winspool`、`netapi32`、`ole32`、`setupapi`、`wtsapi32`；
   - `ws2_32`、`iphlpapi`、`winhttp`、`dnsapi`；
7. strip 后输出 `dist/ITDesktopToolbox.exe`；
8. 生成 SHA-256 并复制 `network-targets.ini`。

可覆盖 `CC`、`WINDRES`、`NATIVE_CC` 环境变量，但脚本末尾的 `i686-w64-mingw32-strip` 目前没有变量化。

### 13.3 单独运行测试

```bash
cc -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
  tests/test_policy.c src/repair_policy.c \
  -o build/test_policy
./build/test_policy

cc -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
  tests/test_device_policy.c src/device_policy.c \
  -o build/test_device_policy
./build/test_device_policy

cc -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
  tests/test_net_policy.c src/net_policy.c \
  -o build/test_net_policy
./build/test_net_policy
```

当前输出：

```text
打印机策略：27 行 PASS
设备策略：  34 行 PASS
网络策略： 109 行 PASS
合计：     170 行 PASS
```

“PASS 行”是测试打印的检查项数量，不等于完整代码覆盖率。

### 13.4 静态分析与 Sanitizer

此前执行并通过的检查：

```bash
# 全部 Windows 源码语法检查 + GCC 静态分析
i686-w64-mingw32-gcc -std=c99 -DUNICODE -D_UNICODE \
  -DWINVER=0x0601 -D_WIN32_WINNT=0x0601 -Isrc \
  -Wall -Wextra -Werror -fanalyzer -fsyntax-only src/*.c
```

```bash
# 纯策略测试的 ASan/UBSan 示例
cc -std=c99 -g -O1 -fsanitize=address,undefined \
  -fno-omit-frame-pointer -Isrc \
  tests/test_net_policy.c src/net_policy.c \
  -o /tmp/net_policy_asan
ASAN_OPTIONS=detect_leaks=1 /tmp/net_policy_asan
```

`src/*.c` 若包含平台不兼容的通配内容，应按 `build.sh` 中的源文件清单执行；当前所有 `src/*.c` 均为该项目的 Windows 源文件。

### 13.5 版本资源

发版时同步检查：

- `src/app.rc`：`FILEVERSION`、`PRODUCTVERSION`、文件版本字符串；
- `src/app.manifest`：`assemblyIdentity version`；
- `src/main.c`：打印机窗口标题；
- `src/toolbox_home.c`：首页标题；
- `src/repair_log.c`：日志版本；
- `network.c`：WinHTTP User-Agent；
- 本文档版本与变更说明。

当前为 **2.0.0.0**。

### 13.6 发布建议

1. 修改代码并补测试；
2. 运行 `./build.sh`；
3. 执行 `-fanalyzer` 和必要的 Sanitizer；
4. 检查 PE32 GUI、DLL 依赖、版本资源；
5. 在真实 Win7 SP1 / Win10 与测试网络验收；
6. 计算 EXE SHA-256；
7. 将 **EXE + INI** 打成部署 ZIP；
8. 源码和文档提交 Git；EXE / ZIP 不提交，发布到仓库 Releases、单位共享目录或其他受控分发位置；
9. 在发布说明中写明已知限制和实机验收范围。

---

## 14. 已知限制与维护风险

这一节是**有意保留的风险清单**。修改代码前请先阅读，避免把“看起来完成”误当成“已经可靠”。

### 14.1 高优先级：打印机提示与实际清理条件不一致

`repair_run` 在重启后打印机诊断失败时提示“这不会触发删除队列”，最终无法读取打印机列表时还可能提示“队列文件未被擅自删除”。

但清理决策实际只检查：

- `spooler_stopped`；
- `queue_files_present`；
- `directory_allowed`；
- 用户确认；
- 第二次停止服务是否成功。

**没有强制检查 `diagnose_error` 或 `spooler_responsive`。** 因此提示与实际行为可能不一致。建议后续：

- 明确“打印机枚举失败时禁止清理”是否为预期安全策略；
- 若是，把该条件加入计划输入和纯策略测试；
- 统一最终摘要，根据 `queue_cleared`、`queue_delete_failed`、`queue_cleanup_incomplete` 生成准确文案；
- 增加“枚举失败 + 有队列文件 + 用户同意”的回归测试。

### 14.2 网络探测没有绑定选定网卡

ICMP / DNS / WinHTTP 均由系统路由决定出口。VPN、虚拟网卡和多路由可能使报告中的“所选网卡”与实际探测路径不同。

后续可研究：

- `IcmpSendEcho2Ex` 指定源 IP；
- `DnsQueryEx` 与接口 / 自定义服务器；
- WinHTTP 绑定接口的可行性和 Win7 兼容性；
- 若无法可靠绑定，就在每条探测结果中明确“由系统路由决定”，不要暗示已绑定。

### 14.3 部分结论文案比证据更绝对

- `INTRANET_CORE` 写“网关可用”，但该分支可能在网关也无回应时先命中。
- `DNS` 写“公网 IP 正常”，但后面的 DNS 分支可能没有公网 IP 成功证据。
- `PROXY_OR_HTTPS` 写“域名可解析”，但未测试 DNS 时也可能进入。
- `ONLINE` 只代表配置目标成功，不代表全部业务正常。

建议将主结论文案改成与具体证据条件一致，或把文案拆成“已证实事实 + 可能原因”。

### 14.4 网络策略测试的 finding 断言偏弱

测试辅助函数当前只检查：

```c
(actual_findings & expected_mask) != 0
```

因此：

- 期望掩码中的多个位只要命中任意一个就通过；
- 不检查是否出现非预期 finding；
- `expected == 0` 时不检查实际 findings 是否为 0。

此外，`DHCP_NO_SERVER` 的实现要求 `dhcp_enabled && valid_ip && !dhcp_server_found`，而 APIPA 用例设置 `valid_ip = 0`，所以该用例并未证明 `DHCP_NO_SERVER` 位被置出。建议改为逐位断言并检查完整掩码，同时修正测试数据或实现。

### 14.5 其他已知限制

| 位置 | 限制 / 风险 |
|---|---|
| 网络报告 | `diagnosis_current = 0` 表示旧探测过期，但修复后并未清空全部旧 evidence；保存报告会显示 STALE 警告，同时仍输出部分旧证据。 |
| 网络报告 | 不直接包含 scope 长文案、每个公网目标单独结果、RTT、详细 DNS/HTTPS 错误；这些主要在完整日志。 |
| 网络采集 | `driver_version`、`report_truncated`、`NET_WORK_TIMEOUT` 等字段 / 常量未实际使用。 |
| 代理检测 | `proxy_auto_config` 是字符串启发式，不等于读取了真实 PAC / WPAD 配置。 |
| 网卡管理状态 | `GetIfEntry` 失败时默认启用，可能漏报禁用状态。 |
| 多网关 | 只统计所选网卡，不是整机所有默认网关。 |
| 未提权 flush | UI 文案称不绑定网卡，但 helper 对非 winsock 动作要求 `if_index != 0`；无网卡索引且未提权时会被拒绝。 |
| Winsock helper | 直接执行 `netsh` 的路径未做绝对路径 / 系统目录校验；等待 30 秒超时后不终止已启动进程。 |
| 打印机计划字段 | `PLAN_RESTART_SPOOLER`、`clear_requires_confirmation` 当前更像声明性字段，执行器未据此决定是否重启 / 是否确认；Spooler 总是重启，清理总是调用确认回调。 |
| 取消队列清理 | 恢复 Spooler 时使用新的空依赖列表，不会恢复本轮此前记录的依赖；其失败也不一定设置 `queue_cleanup_incomplete`。 |
| 共享打印机判断 | 基于名称 / 服务器 / 端口字符串，不是读取真实共享属性。 |
| 队列文件识别 | 不识别任务 ID、时间、所有者，也不判断是否仍可重新打印。 |
| 目录白名单 | 未解析符号链接 / 重解析点；不应把它描述为完整的安全沙箱。 |
| 日志路径白名单 | 只做词法检查，未处理 8.3 短路径、规范化路径、链接和 ACL。 |
| 日志隐私 | 可能含用户名、文档名、设备与网络标识，外发需谨慎。 |
| 实机验证 | 当前没有真实 Windows、DHCP、交换机、运营商、UAC 和 UI 自动化结果。 |

---

## 15. 实机验收清单

> 下列项目是**建议在正式下发前完成的现场验收**，不是已经执行并通过的测试。

### 15.1 基础兼容与启动

- [ ] Win7 SP1 x86 / x64、Win10 x64 均可启动；
- [ ] 中文界面无乱码、控件不被遮挡，常见 1366×768 分辨率可用；
- [ ] 首页、打印机页、网络页反复打开 / 关闭无句柄或字体明显泄漏；
- [ ] 网络窗口打开时首页禁用，关闭后恢复；
- [ ] 任务运行中关闭按钮和首页退出保护有效；
- [ ] 单实例行为符合预期；
- [ ] EXE 与含中文 / 空格的目录路径可正常运行；
- [ ] 企业杀软 / AppLocker / 软件限制策略下允许运行，或有明确放行流程。

### 15.2 网络诊断

- [ ] 正常联网：结论与实际一致，HTTPS 成功不会被网关禁 ping 误判；
- [ ] 拔除网线 / 禁用网卡：链路结论正确；
- [ ] 无 DHCP / 169.254 / 无有效 IP：DHCP 结论和交接信息正确；
- [ ] 静态 IP：不会被误当成 DHCP 续订；
- [ ] IP 冲突：Windows DAD 状态能被记录；
- [ ] 网关禁 ping 但可上网：不会误报断网；
- [ ] 同网段、其他内网目标分别成功 / 失败时，部分异常与全部异常正确；
- [ ] 公网 IP 失败但 HTTPS 成功：不会误判运营商断网；
- [ ] 内网 DNS 正常、系统 DNS 异常：能出现 DNS 客户端差异线索；
- [ ] 代理 / PAC / 证书 / 网站错误场景的提示不夸大；
- [ ] Wi‑Fi、有线、VPN、虚拟机多网卡场景的选择和禁用保护正确；
- [ ] 路由指向非物理接口时有明确提示；
- [ ] 保存报告、复制结果、中文路径、资源管理器选中文件均正常；
- [ ] UTF-8 BOM / 无 BOM、ANSI、UTF-16 LE INI 均可读取；
- [ ] 缺键、显式留空、非法超时、未知键、行尾注释的行为符合文档。

### 15.3 网络修复

- [ ] 刷新 ARP/DNS 成功与部分失败均有准确摘要；
- [ ] DHCP release / renew 在测试网卡上可恢复地址；
- [ ] 静态 IP 不被修改；
- [ ] 重启网卡后能恢复启用，远程场景的风险提示清晰；
- [ ] 网卡启用失败时提示人工处理，不出现“成功”假象；
- [ ] Winsock 重置的警告、UAC、退出码和重启提示正确；
- [ ] helper 可追加合法日志，非法路径不会被写入；
- [ ] UAC 取消、错误密码、不同管理员账号均有合理表现；
- [ ] helper 超时 / 挂起时不会并发执行第二个网络修复；
- [ ] 修复后旧结论标记 STALE，重新诊断后恢复 current；
- [ ] 全程未修改静态 IP、DNS、路由、代理（除非代码未来明确增加该功能）。

### 15.4 打印机回归

- [ ] 正常测试打印机：Spooler 重启、依赖恢复、列表枚举正常；
- [ ] 有活动共享会话：LanmanServer 被安全跳过，且摘要准确；
- [ ] 无共享会话：Server 按计划重启；
- [ ] 有卡住队列且用户选“否”：不删除文件，服务能恢复；
- [ ] 用户选“是”：只删除允许目录中的 `.SPL/.SHD`，其他文件保留；
- [ ] 自定义 Spool 目录：不清理；
- [ ] 队列扫描失败 / 服务状态未知：不清理；
- [ ] 打印机枚举失败时，实际行为与提示一致；
- [ ] 共享打印机、USB 打印机、网络打印机识别合理；
- [ ] 缺纸、离线、卡纸 / 人工干预状态提示不夸大；
- [ ] 打印首选项在不同 UAC 账号下不会误操作他人配置；
- [ ] 日志包含足够错误码，且外发前已完成隐私检查。

---

## 16. 二次开发检查清单

### 16.1 修改网络 INI

- [ ] 在 `NetConfig` 中确认容量；
- [ ] 在 `net_config_defaults` 中设置合理默认值；
- [ ] 在 `net_config_parse_ini` 中增加键、别名和边界校验；
- [ ] 在 `network-targets.ini` 中写中文注释和示例；
- [ ] 在 `network_save_text_report` 中决定是否输出；
- [ ] 在 `tests/test_net_policy.c` 中覆盖缺键、留空、非法值、重复键；
- [ ] 更新本文档的配置表；
- [ ] 不要把真实公司 IP、域名、账号或密码提交到公共仓库。

### 16.2 修改网络结论

- [ ] 先在 `test_net_policy.c` 写一个会失败的回归用例；
- [ ] 同时断言 `primary`、`scope` 和**完整 findings 掩码**；
- [ ] 检查正向证据是否被单项 ICMP / DNS 失败覆盖；
- [ ] 检查“未测试”和“测试失败”是否严格区分；
- [ ] 检查“全部失败 / 部分失败 / 未配置”是否区分；
- [ ] 检查链路、IP、内网、公网、DNS、HTTPS 的优先级；
- [ ] 同步修改主结论文本、scope 文案、报告字段和本文档；
- [ ] 用真实网络样本复核，而不只是构造理想证据。

### 16.3 修改网卡选择或修复

- [ ] 保持 `target_confirmed` 的保守策略；
- [ ] 不要在路由未知时对多网卡执行不可逆 / 高影响操作；
- [ ] 新增 helper action 时同步修改：
  - `main.c` 参数解析；
  - `network_helper_main` 白名单；
  - `run_helper` 参数；
  - UAC / 风险确认；
  - 日志路径权限；
  - 测试与本文档；
- [ ] 不要通过命令行传递密码或敏感信息；
- [ ] 修复后让旧诊断证据 / 结论失效；
- [ ] 确保工作线程不直接操作 HWND，UI 更新通过消息；
- [ ] 确保线程退出、窗口销毁、日志关闭和句柄关闭路径完整。

### 16.4 修改打印机清理 / 服务逻辑

- [ ] 先理解 `repair_run` 的真实顺序，不要只改 `repair_policy_make_plan`；
- [ ] 新增安全条件时，同时接入执行器，而不是只增加无人读取的字段；
- [ ] 保持默认目录白名单和用户明确确认；
- [ ] 考虑自定义 Spool 目录、WOW64、重解析点和路径规范化；
- [ ] 考虑服务停止失败、依赖恢复失败、超时和取消；
- [ ] 确保摘要准确区分“取消、跳过、失败、部分成功”；
- [ ] 增加故障注入 / 纯策略测试，并在测试打印机上实机验证。

### 16.5 C / Win32 兼容注意事项

- 本项目使用 C99 和宽字符 Unicode；不要把 `wchar_t` 当 UTF-8 `char` 混用。
- `wchar_t` 在 Windows 为 16 位，在 Linux 通常为 32 位；纯策略测试不要依赖 Windows 专属结构。
- `wcsncpy` 后必须显式 NUL 终止；`_snwprintf` 不保证总是终止。
- MinGW 头文件与新版 Windows SDK 可能不同；此前遇到过：
  - `IP_ADAPTER_ADDRESSES` 而非 `IP_ADAPTER_ADDRESSESW`；
  - `Dhcpv4Enabled`；
  - `IP_OPTION_INFORMATION` 没有 `Timeout` 字段，超时传给 `IcmpSendEcho`；
  - `AdapterName` 是 `PCHAR`，需要转换；
  - `DnsFlushResolverCache` 需要动态获取；
  - `wininet.h` 与 `winhttp.h` 的 URL 组件类型可能冲突，因此代理读取动态加载 WinINET 并使用自定义结构。
- `winsock2.h` 必须先于 `windows.h`；`network.h` 已处理包含顺序，不要在其他头文件中破坏它。
- `GetAdaptersAddresses` 缓冲区溢出后必须按新 `size` 重新分配。
- 不要假设高版本 SDK 的 API 在 Win7 可用；新增 API 要查最低系统要求，必要时 `GetProcAddress` 动态加载并提供降级路径。
- 版本资源、manifest 和窗口标题要同步。

---

## 17. 常见问题

### Q1：为什么 EXE 只有几百 KB，是否需要安装运行库？

当前使用 MinGW 并静态链接 GCC 运行库，目标是单 EXE、无 .NET / Python / PowerShell 依赖。但仍依赖 Windows 自带的系统 DLL；企业精简系统若缺少必要组件，需要根据实际加载错误排查。

### Q2：为什么配置了 `InternalDNS1`，程序没有查询？

检查 `DNSResolveName` 是否被清空。为空时，指定内网 DNS 和系统 DNS 都不会执行实际名称查询。

### Q3：为什么内网参考填了，却没有范围结论？

- 检查是否位于 `[Targets]` 节；
- 检查 IP 是否合法、目标是否允许 ping；
- 只有 `OtherSiteReference1/2` 会分别记录两个其他区域结果；
- `SameSubnetReference` 与 `OtherSiteReference` 的作用不同；
- 若更高优先级的链路 / IP / 部分内网分支先命中，主结论可能不是你预期的那一项。

### Q4：为什么“公网 IP 能 ping 通”，HTTPS 仍失败？

ICMP、DNS、TCP、TLS、HTTP、代理和网站策略是不同层次。公网 IP 成功只说明相应 ICMP 路径可能可用。

### Q5：为什么 HTTPS 打开了一个 404 / 500，却显示传输成功？

程序只把 HTTP 状态码当作“DNS / TCP / TLS / HTTP 传输是否可用”的证据，不判断网页内容或业务是否正常。401、403、404、500 都可能是目标网站自身的问题。

### Q6：为什么不直接 `netsh int ip reset`？

该命令影响更大，可能清除或重置网络配置。当前高级修复只保留 Winsock 重置，并明确提示 VPN、虚拟机和专用客户端风险。

### Q7：能不能让工具自动远程修复交换机？

当前不能。没有机房管理授权、协议、凭据保管、配置备份、回滚和审计设计。现有程序只提供机房交接所需的本机与网络证据。

### Q8：为什么日志路径在 `ProgramData\PrinterRepair`，名字还是 PrinterRepair？

这是 v1.x 沿用下来的目录，目的是保持日志位置和权限行为兼容。虽然产品已改名为桌面运维工具箱，当前没有迁移到新目录；修改时要同时考虑旧日志、权限和 helper 白名单。

### Q9：为什么仓库里没有 EXE？

`.gitignore` 已忽略 `build/`、`dist/`、EXE、ZIP、SHA256 等可再生成产物。源码可通过 `build.sh` 重建；正式 EXE / 部署包应通过 Releases 或单位受控分发渠道保存，并核对 SHA-256。

### Q10：`read.md` 为什么不是 `README.md`？

按本次要求使用小写 `read.md`。部分 Git 平台可能不会自动把它识别为仓库首页 README，但文件内容可正常阅读；若以后需要平台自动展示，可再调整文件名或增加指向本文档的 `README.md`。

---

## 18. 版本与许可证

### 18.1 版本摘要

- **v2.0.0.0**
  - 工具箱首页与打印机 / 网络双入口；
  - 新增 INI 分层网络诊断、DNS / HTTPS / 代理 / ARP / 多网卡证据；
  - 新增 ARP/DNS、DHCP、网卡重启、Winsock 分级修复；
  - 新增提权 helper、报告保存、机房交接信息；
  - 保留打印机修复并同步版本、日志和窗口标题。
- **v1.1.0.0**
  - 打印机连接修复工具；
  - 服务、队列、设备策略和共享会话保护等基础能力。

### 18.2 许可证

仓库保留远端初始化时的 **Apache License 2.0**，见 [LICENSE](LICENSE)。新增源码与文档的提交应遵守该许可证及单位内部代码管理要求。

---

## 最后提醒

> **网络排障的核心是“分层取证和对照”，不是把所有修复按钮点一遍。**
> 先保存报告和日志，再做影响明确的本机修复；涉及共享打印机、远程会话、DHCP、网卡重启和 Winsock 时，先告知可能受影响的用户。
> 任何关于楼层、冲突域、交换机端口、核心或运营商的结论，都需要机房和其他电脑的交叉证据。
