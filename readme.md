# 桌面运维综合工具箱

> 一个运行在 Windows 电脑上的原生小工具，帮助**使用者**自行处理常见打印机和网络问题，也帮助**运维者**采集证据、定位复杂网络故障。
>
> **使用者和运维者都不需要编程、不需要安装 Python / .NET / PowerShell，也不需要自己编译。**
>
> 当前发布程序为 32 位 EXE，面向 Windows 7 SP1 / Windows 10；不依赖机房设备，也不会远程修改交换机或服务器。

## 先按角色选择阅读位置

| 角色 | 你是谁 | 你主要关心什么 | 直接阅读 |
|---|---|---|---|
| **使用者** | 接受运维服务的普通电脑使用者 | 怎么下载、怎么自助修复、什么时候必须找运维者、怎样把结果交给运维者 | [第一部分：使用者指南](#第一部分使用者指南) |
| **运维者** | 与开发者同部门、负责服务使用者的 IT / 运维人员 | 怎么部署和配置、如何判断故障层、如何指导使用者、如何向网络 / 机房管理员交接 | [第二部分：运维者指南](#第二部分运维者指南) |
| **开发者** | 维护源码、构建发布版本的人 | 架构、结论规则、修复边界、Windows 构建、测试和二次开发风险 | [第三部分：开发者指南](#第三部分开发者指南) |

### 下载现成程序

- [下载 ITDesktopToolbox.exe](dist/ITDesktopToolbox.exe)
- [下载配套 network-targets.ini](dist/network-targets.ini)
- [下载完整部署 ZIP](dist/ITDesktopToolbox-deploy.zip)
- [查看 EXE 的 SHA-256](dist/ITDesktopToolbox.exe.sha256)

> **最简单的分发方式：把部署 ZIP 发给使用者，解压后双击 EXE。**
>
> 如果只发 EXE 也能启动，并使用内置默认探测目标；但要使用公司内网对照目标，必须把 `network-targets.ini` 放在 EXE 同一目录。

### 最重要的一句话

**本工具不会自动把诊断报告发送给运维者。**

- “复制结果”只是把文字复制到 Windows 剪贴板；
- “保存报告”只是把文本保存到本机；
- 使用者需要通过微信、飞书、邮件等方式**手动粘贴或发送文件**，或者打电话把结论读给运维者；
- 诊断过程中会向配置的网关、DNS、公网 IP、网站等发起探测，但**不会上传报告、日志、计算机名或使用人信息到运维平台**。

---

# 第一部分：使用者指南

本部分只讲怎么用。不需要理解代码、命令或网络协议。

## 1. 这个工具能帮你做什么

它有两个功能：

| 功能 | 可以自助处理的问题 | 仍需要运维者处理的情况 |
|---|---|---|
| **网络诊断** | 查看网线 / 无线是否连接、是否取得 IP、DNS 和网页访问是否异常；在指导下刷新缓存、续租 DHCP、重启网卡 | 整层楼或多个区域断网、交换机 / 机房 / 出口故障、IP 冲突排查、VPN 和复杂代理问题 |
| **打印机修复** | 重启打印服务、处理卡住的打印队列、查看缺纸 / 离线等提示、打开打印队列或打印首选项 | 打印机硬件损坏、卡纸、耗材、网络或共享主机故障、驱动异常、服务权限不足 |

程序给出的“结论”是**根据本次检测得到的线索**，不是对整栋楼或整个集团故障的最终认定。

## 2. 第一次使用：下载与启动

### 2.1 获取程序

优先使用运维者提供的部署 ZIP。如果从仓库下载：

1. 打开 [部署 ZIP](dist/ITDesktopToolbox-deploy.zip)，下载并解压；
2. 确认解压后的文件夹中至少有：
   - `ITDesktopToolbox.exe`
   - `network-targets.ini`
3. 双击 `ITDesktopToolbox.exe`。

如果只下载了 EXE，请把它放在一个单独文件夹中；运维者之后提供 INI 时，把 INI 放到同一个文件夹。

### 2.2 Windows 提示安全警告怎么办

当前程序没有购买商业代码签名证书，因此可能出现“未知发布者”或 SmartScreen 提示。

- 如果程序来自运维者提供的内部地址，且单位已有白名单或放行流程，按单位规定运行；
- 如果无法确认文件来源，**不要绕过安全警告，也不要关闭杀毒软件**，先联系运维者；
- 不要从陌生网站下载同名程序。

### 2.3 程序会不会自己改东西

- **开始网络诊断**：主要是读取网卡信息并执行 ping、DNS、网页探测，不会修改 IP、DNS、路由或代理。
- **网络修复**：只有点击相应按钮并确认后才会执行；需要管理员权限时会弹出 UAC。
- **打印机修复**：进入该功能后会请求必要权限并自动开始，可能重启打印服务；删除卡住的打印任务前会单独询问。

## 3. 网络自助诊断：一步步操作

### 3.1 开始诊断

1. 在首页点击 **“网络诊断”**；
2. 点击 **“开始诊断”**；
3. 等待检测完成。目标较多时可能需要几十秒；
4. 先看窗口上方或结果末尾的：
   - **结论**；
   - **影响范围**；
   - **网卡、IP、网关等交接信息**；
   - **需要人工处理的提示**。

“复制结果”和“保存报告”在诊断过程中不可用，等检测结束后再操作。

### 3.2 诊断结束后，你可以怎么做

| 你看到的情况 | 建议操作 |
|---|---|
| 结论显示所配置的网络探测正常，但某个业务系统 / 打印机仍不能用 | 不要反复点击修复。把具体不能用的系统或打印机名称告诉运维者，可能是业务系统、共享主机或打印机自身问题。 |
| 网线 / 无线连接异常 | 可以先检查网线是否插紧、无线是否连接；不确定时联系运维者，不要自行拆机或改网卡配置。 |
| 未能正常从 DHCP 获取地址 | 可以在运维者指导下尝试“续订 DHCP”；不要自行把 IP 改成猜测的地址。 |
| 检测到 IP 地址冲突 | 不要自行换 IP。保存报告并联系运维者，由运维者协调机房管理人员核对冲突设备。 |
| DNS 检测失败 | 可以尝试“刷新 ARP/DNS”；不要自行把 DNS 改成公共 DNS，除非运维者明确要求。 |
| HTTPS / 代理异常 | 不要自行关闭代理、防火墙或杀毒软件；把结果交给运维者。 |
| 多个网卡、VPN 或虚拟网卡提示 | 先不要重启网卡或续订 DHCP；如有 VPN，可按运维者要求断开无关 VPN 后重新诊断。 |
| 只有这一台电脑异常 | 可以把报告发给运维者，并说明同位置其他电脑是否正常。 |
| 同一楼层 / 同一办公室多台电脑同时异常 | 立即联系运维者，说明影响范围；不需要每台电脑都反复执行高级修复。 |

### 3.3 哪些按钮可以点，哪些先问运维者

| 按钮 | 使用者是否可以自助操作 | 注意事项 |
|---|---|---|
| **开始诊断** | 可以 | 只读检测为主。修复后应重新诊断。 |
| **刷新 ARP/DNS** | 可以按页面提示尝试 | 不改 IP、DNS、路由或代理；UAC 出现时，确认是本工具后再按单位要求授权。 |
| **续订 DHCP** | 建议在运维者指导下使用 | 只对自动获取 IP 的网卡执行；静态 IP 会跳过。过程中可能短暂断网。 |
| **重启网卡** | 先确认没有远程桌面 / 远程协助，且未在提交重要工作 | 会短暂断网；远程连接可能中断。多网卡或目标不明确时按钮会禁用。 |
| **高级修复** | **请交给运维者** | 会重置 Winsock，可能影响 VPN、虚拟机、抓包或安全客户端，通常需要重启。 |
| **复制结果** | 可以 | 只复制到剪贴板，不会自动发送。 |
| **保存报告** | 可以 | 自己选择保存位置；随后可手动作为附件发送。 |
| **关闭** | 没有任务运行时可以 | 任务运行中请等待，不要强制结束程序。 |

每次修复完成后，程序会提示**旧结论已失效**。如果需要确认网络是否恢复，请再次点击“开始诊断”。

## 4. 打印机自助修复：一步步操作

### 4.1 开始修复前

- 如果这台电脑连接了共享打印机并提供给其他人使用，先告知正在使用打印共享的人；
- 如果有重要文档正在打印，先保存工作；
- 如果打印机正在卡纸、异响、冒烟或提示硬件错误，不要反复重启服务，先联系运维者。

### 4.2 执行修复

1. 在首页点击 **“打印机修复”**；
2. 如果出现 UAC，按单位权限要求确认；
3. 程序会自动开始，不需要再找“开始”按钮；
4. 等待服务检查、重启和打印机枚举完成；
5. 查看最终摘要和打印机状态提示。

### 4.3 出现“是否删除卡住的打印队列”时

程序会明确询问是否清理打印任务。

- **选“否”**：保留任务，不删除队列文件；
- **选“是”**：删除允许清理的后台队列文件，**这些任务通常需要重新打印，且不会备份**；
- 如果有尚未保存或必须保留的打印内容，不确定时先选“否”，再联系运维者；
- 程序不会删除打印机驱动、打印机端口或打印机配置。

### 4.4 修复后仍不能打印

可以继续使用窗口中的功能：

- **打开打印队列**：查看任务是否暂停、报错或离线；
- **检查打印首选项**：只查看当前 Windows 用户的默认设置，不会自动修改；
- **复制结果 / 打开日志位置**：把信息提供给运维者。

如果提示缺纸、盖子未关、卡纸、离线或需要人工干预，请按打印机面板提示处理；不熟悉大型复合机时不要强行拆机或抽纸。

## 5. 怎样把结果交给运维者

### 5.1 方式一：发送文字（推荐用于微信 / 飞书 / 邮件）

1. 诊断完成后点击 **“复制结果”**；
2. 打开微信、飞书、邮件等沟通工具；
3. 在与运维者的对话中粘贴并发送；
4. 补充说明：
   - 电脑所在楼层 / 办公室 / 工位；
   - 故障开始时间；
   - 是有线还是无线；
   - 同办公室其他电脑是否正常；
   - 是否使用 VPN、代理或远程桌面；
   - 具体不能访问的网站、系统或打印机名称。

**“复制结果”不会自己打开微信，也不会自动选择联系人或发送消息。**

### 5.2 方式二：发送报告文件（推荐用于复杂故障）

1. 点击 **“保存报告”**；
2. 选择桌面或容易找到的位置；
3. 在微信、飞书或邮件中把这个 `.txt` 文件作为附件手动发送给运维者；
4. 如果运维者还需要完整日志，按窗口中的日志路径找到 `.log` 文件，经运维者确认后再发送。

### 5.3 方式三：打电话

如果无法发送文字，请至少告诉运维者：

1. 窗口最上方的**主结论**；
2. 是否显示网卡、IP、网关、DHCP、DNS 或冲突异常；
3. 同办公室其他电脑是否正常；
4. 自己是否已经点击过修复、是否出现 UAC 或错误提示。

如有条件，可按运维者要求念出报告中的 **IPv4、网关、MAC 和日志路径**。

## 6. 使用者不要做的事

- 不要自行把 IP、网关、DNS 改成网上常见的地址；
- 不要自行删除网卡、打印机驱动、打印端口或注册表项；
- 不要为了运行本工具关闭杀毒软件、防火墙或全局 SmartScreen；
- 不要在远程桌面中贸然重启网卡；
- 不要在多台电脑上反复执行 Winsock 重置；
- 不要把包含用户名、文档名、MAC、IP 的完整日志发到公开群或互联网。

---

# 第二部分：运维者指南

本部分面向负责部署、指导使用者和定位故障的运维者。

## 7. 部署与开箱即用

### 7.1 最小部署包

建议向使用者分发：

```text
ITDesktopToolbox-deploy.zip
├── ITDesktopToolbox.exe
└── network-targets.ini
```

当前发布文件位于仓库 `dist/`：

- `ITDesktopToolbox.exe`：可直接运行的 32 位 Windows GUI 程序；
- `network-targets.ini`：目标配置；
- `ITDesktopToolbox.exe.sha256`：EXE 的 SHA-256；
- `ITDesktopToolbox-deploy.zip`：现成部署包。

**EXE 和 INI 必须放在同一目录，INI 才会生效。** 程序从 EXE 所在目录读取配置，而不是从当前命令行工作目录或 `%ProgramData%` 读取。

### 7.2 运行环境与权限

- 使用者系统：Windows 7 SP1 / Windows 10，32 位程序可在 x86 / x64 上运行；
- 运行时不需要 Python、.NET、PowerShell、MinGW 或任何编译环境；
- 网络诊断通常不需要管理员权限；
- 打印机修复会检查服务管理权限，不足时请求 UAC；
- 网络修复按需请求 UAC；
- 未做商业代码签名，企业内建议通过软件白名单、哈希校验和受控分发降低误报与冒用风险。

可在 Windows 命令行校验哈希：

```bat
certutil -hashfile ITDesktopToolbox.exe SHA256
```

将输出与 `ITDesktopToolbox.exe.sha256` 中的值比较。

### 7.3 建议的推广方式

1. 运维者先在测试电脑验证；
2. 根据公司网络填写 INI；
3. 重新打包 EXE + INI；
4. 放到单位内部软件下载点或共享目录；
5. 告诉使用者：**诊断结果需要手动发送，不会自动上报**；
6. 对“重启网卡、Winsock、删除打印队列”建立远程指导或上门处理流程。

## 8. 配置公司网络目标

### 8.1 配置文件编码与读取规则

- 文件名固定为 `network-targets.ini`；
- 文件不存在、为空、超过 1 MiB 或读取失败时，保留内置默认值；
- 支持 UTF-8（含 / 不含 BOM）、带 BOM 的 UTF-16 LE；
- UTF-8 转换失败时回退当前 Windows ANSI 代码页；
- 不支持 UTF-16 BE；建议用记事本保存为 **UTF-8** 或 **ANSI**；
- 修改后重新点击“开始诊断”即可，不必重启程序。

### 8.2 推荐先补齐的目标

默认公网 IP、百度 DNS 解析和 HTTPS 只能提供基础公网对照。要判断楼层、网段和内网区域问题，至少建议配置：

- `SameSubnetReference`：与故障电脑同网段、长期在线且允许 ping 的另一台主机或网关；
- `OtherSiteReference1`：另一个楼层 / 公司 / 冲突域的稳定目标；
- `OtherSiteReference2`：第二个不同区域的稳定目标；
- `InternalDNS1/2`：公司内网 DNS。

参考目标优先选择服务器、三层网关或明确允许 ICMP 的终端。普通电脑关机、防火墙禁 ping 都会产生假的“不可达”。

### 8.3 完整配置示例

```ini
[Targets]

; auto = 使用所选网卡的第一个 IPv4 网关；留空 = 不探测网关
Gateway=auto

; 同网段稳定参考
SameSubnetReference=10.20.1.254

; 两个其他楼层 / 公司 / 网段参考
OtherSiteReference1=10.30.1.1
OtherSiteReference2=10.40.1.1

; 公网 IPv4
PublicIP1=223.5.5.5
PublicIP2=114.114.114.114
PublicIP3=

; 公司内网 DNS，程序会实际查询 DNSResolveName
InternalDNS1=10.20.0.53
InternalDNS2=10.20.0.54

; DNS1 / DNS2 是兼容别名，等价于 InternalDNS1 / InternalDNS2
; DNS1=
; DNS2=

; 系统 DNS 和指定内网 DNS 查询的 A 记录名称
DNSResolveName=www.baidu.com

; HTTP / HTTPS 目标；任意 100–599 状态码都算传输可达
HTTPS1=https://www.baidu.com
HTTPS2=
HTTPS3=

; ICMP 超时，500–10000 毫秒；HTTPS 各阶段超时为其两倍
PingTimeoutMs=1500
```

以上 IP 仅为示例，请替换为公司真实且获授权的目标。

### 8.4 键值与默认值详表

| 键 | 默认值 | 作用与边界 |
|---|---|---|
| `Gateway` | `auto` | `auto` 使用所选网卡第一个 IPv4 网关；显式 IPv4 可指定其他探测目标；留空关闭网关 ping。显式值不一定是本机真实网关，填错会误导。 |
| `SameSubnetReference` | 空 | 单个同网段 IPv4 参考，用于区分本网段局部连通和网关 / 路由问题。 |
| `OtherSiteReference1/2` | 空 | 两个其他区域 IPv4 参考，分别记录 tested / reachable。 |
| `PublicIP1` | `223.5.5.5` | 第一个公网 IPv4。 |
| `PublicIP2` | `114.114.114.114` | 第二个公网 IPv4。 |
| `PublicIP3` | 空 | 第三个公网 IPv4。 |
| `InternalDNS1/2` | 空 | 直接向指定 DNS 查询 `DNSResolveName` 的 A 记录；不是只 ping DNS。 |
| `DNS1/2` | 空 | `InternalDNS1/2` 的别名；同时出现时按文件顺序后者覆盖前者。 |
| `DNSResolveName` | `www.baidu.com` | 系统 DNS 与指定 DNS 查询名称；留空会跳过所有 DNS 实际查询。 |
| `HTTPS1` | `https://www.baidu.com` | 第一个 HTTP / HTTPS URL，使用 HEAD。 |
| `HTTPS2/3` | 空 | 另外两个 URL。 |
| `PingTimeoutMs` | `1500` | 仅接受 500–10000；非法值保留调用前的值，通常为 1500。 |

### 8.5 配置解析的坑

1. **缺键与显式留空不同**：删除 `PublicIP1` 会恢复默认；写 `PublicIP1=` 会禁用该项。
2. **不校验 IP / URL 格式**：填错后会在探测时失败，而不是提示配置无效。
3. **不支持行尾注释**：`PublicIP1=1.2.3.4 ; 注释` 会把注释带入值；注释必须单独一行，以 `;` 或 `#` 开头。
4. **只解析已公开的键**：内部部分数组有 4 个槽位，但没有 `PublicIP4`、`HTTPS4`、`InternalDNS3/4` 配置项。
5. **长度限制**：每个值最多保存 255 个宽字符，单行最多读取 1023 个宽字符。
6. **未知键忽略，重复键通常后值覆盖前值**；键名和 `[Targets]` 节名不区分大小写。
7. **不要填写任何账号、密码、令牌或设备凭据。**

## 9. 如何解读网络结论

### 9.1 先区分 findings 和主结论

- **findings**：同时记录的多条线索，例如 APIPA、网关无回应、DNS 失败、代理、多网卡；
- **主结论**：按固定优先级选出的一个当前最主要判断；
- **影响范围**：本机、本网段、多个内网参考、部分内网参考或公网出口等初步分类。

主结论不是根因证明。必须结合：

- 同网段其他电脑；
- 其他楼层 / 公司 / 冲突域；
- 网关、核心、VLAN、DHCP、DNS、出口和运营商状态；
- 交换机 MAC 表、ARP 表、接入端口和上联信息。

### 9.2 结论处置表

| 主结论 | 运维者下一步 |
|---|---|
| **所配置的网络探测均正常** | 不建议继续盲目修复网络。检查具体业务系统、打印机、共享主机、代理和网站自身。 |
| **本机网卡、网线或无线连接存在问题** | 查网卡禁用、驱动、链路、网线、墙上模块和接入端口；网卡枚举 API 失败时会单独显示证据不足。 |
| **未能正常从 DHCP 获取地址** | 查本机 DHCP 状态、接入端口、VLAN、DHCP 服务、地址池和中继；不要直接改静态 IP。 |
| **检测到 IP 地址冲突** | 记录 IP / MAC / 时间，查 ARP 表、私设静态地址和 DHCP 地址池。程序不会自动换 IP。 |
| **本机到网关或本网段的连接缺乏响应** | 结合同网段参考、网关 ARP、其他电脑和端口数据；网关禁 ping 不能直接判定故障。 |
| **本机 IP、网关或路由配置异常** | 核对 DHCP 下发、静态网关、路由和网卡选择；注意当前未采集全部路由表。 |
| **其他内网参考目标均不可达** | 查这些区域共同依赖的核心、路由、VLAN、上行或防火墙，也排除目标主机关机 / 禁 ping。 |
| **部分其他内网参考目标不可达** | 分别核对两个目标所在区域、主机状态和路由；不能直接断言某个楼层或冲突域故障。 |
| **内网正常，公网 IP 探测失败……** | 结合多部门、多公网目标、出口策略和运营商线路；ICMP 被丢弃不等于运营商中断。 |
| **公网 IP 正常，但域名解析失败** | 核对系统 DNS、公司 DNS 和查询策略；指定内网 DNS 成功而系统失败时，更偏本机 DNS 配置 / 缓存 / 策略。 |
| **域名可解析，但 HTTPS 访问失败……** | 查代理、PAC / WPAD、证书、防火墙、网站状态和访问策略；未实际测试 DNS 时该文案也可能出现。 |
| **基础连通正常，但缺少公网端到端探测** | 补齐公网 IP、DNS 名称和 HTTP / HTTPS 目标后重测。 |
| **证据不足，无法确定故障层** | 查看完整日志、补齐参考目标、建立其他电脑对照组；不要强行下结论。 |

### 9.3 建立对照组的建议

| 对照现象 | 优先排查方向 |
|---|---|
| 仅一台电脑异常，同位置其他电脑正常 | 本机、网线、墙上模块、接入端口、IP / DNS。 |
| 同一楼层 / 冲突域多台异常，其他区域正常 | 该区域接入交换机、VLAN、网关、上联。 |
| 多个区域同时异常，内网参考也失败 | 核心、路由、VLAN、公共网关或机房共同依赖。 |
| 多个区域内网正常，多个公网目标失败 | 出口、运营商、防火墙或公网访问策略。 |
| 公网 IP 通而域名不通 | DNS 服务、DNS 配置或查询策略。 |
| IP 和 DNS 正常但 HTTPS 失败 | 代理、证书、防火墙、网站或终端策略。 |
| 任务栏地球 / 电脑图标异常 | 只作为线索，不能替代分层检测。 |

## 10. 网络修复的运维边界

| 操作 | 实际动作 | 什么时候建议使用 | 风险 / 限制 |
|---|---|---|---|
| **刷新 ARP/DNS** | 刷新当前接口 ARP 表和 Windows DNS 解析缓存 | DNS 缓存、ARP 线索异常时 | 不改 IP、DNS、路由、代理；两项都成功才显示完全成功。 |
| **续订 DHCP** | 重新确认网卡启用 DHCP 后执行 release / renew | 自动获取地址失败或租约异常时 | 静态 IP 跳过；无法重新确认 DHCP 状态时不执行。 |
| **重启网卡** | 管理状态 DOWN，3 秒后 UP；失败时 2 秒后再试启用 | 怀疑网卡状态、驱动或接入协商异常时 | 短暂断网，远程桌面 / 协助可能中断；目标网卡未确认时禁用。 |
| **Winsock 重置** | 执行 `netsh.exe winsock reset` | 其他证据指向 Winsock / 网络目录异常时 | 可能影响 VPN、虚拟机、抓包和安全客户端；通常需要重启。 |

明确不做：

- 不执行 `netsh int ip reset`；
- 不删除静态 IP、DNS、网关、路由或代理；
- 不自动更换公共 DNS；
- 不禁用 VPN / 虚拟网卡；
- 不修改防火墙；
- 不远程写入交换机、VLAN、DHCP / DNS 服务器或运营商设备；
- 不自动重启电脑。

### 10.1 多网卡保护

程序只把有线以太网和 Wi‑Fi 视为物理网卡，但会识别 VPN / 虚拟接口路由。

- 已取得路由索引时，路由接口必须与所选物理接口一致，才允许 DHCP 续订和网卡重启；
- 路由未知时，只有单物理网卡或唯一活动物理网卡才能确认目标；
- 多网卡、VPN 接管路由时，DHCP 和重启按钮可能禁用；
- **ping、DNS、HTTPS 探测本身没有强制绑定所选网卡**，仍由 Windows 路由决定出口。因此排查 VPN 场景时，最好先断开无关 VPN / 虚拟连接再测。

### 10.2 UAC 与 helper

未提权时，网络修复通过以下形式启动自身：

```text
ITDesktopToolbox.exe --net-helper <action> <if_index> "<log_path>"
```

- 合法动作只有 `flush`、`dhcp`、`restart`、`winsock`；
- 除 `winsock` 外，接口索引不能为 0；
- 父进程会等待 helper 结束，避免并发执行多项修复；
- helper 只允许向 `%ProgramData%\PrinterRepair\Logs` 或 `%TEMP%` 中符合命名规则的 `.log` 追加；不合法时创建自己的日志；
- 该路径检查是词法白名单，不是完整的路径规范化、链接或 ACL 沙箱。

## 11. 报告、日志与机房交接

### 11.1 报告不会自动发送

“复制结果”只进入剪贴板，“保存报告”只写本机文件。运维者需要让使用者手动粘贴 / 附件发送，或由运维者在现场读取。

### 11.2 报告内容

文本报告包含：

- 时间、计算机名、是否已完成 / 是否过期；
- 主结论与 findings 十六进制位；
- 网卡名称、描述、GUID、本机 MAC；
- IPv4、掩码、网关、网关 ARP MAC；
- 接口索引、路由索引、修复目标确认状态；
- DHCP 开关 / 服务器、DNS 列表；
- 网关、同网段、两个其他内网目标的配置与逐个结果；
- 公网 IP、DNS、HTTPS 配置；
- 主要证据位和完整日志路径。

报告保存后会打开资源管理器并选中文件。报告引用日志路径，但不会自动把整份日志复制进报告。

### 11.3 日志位置

首选：

```text
%ProgramData%\PrinterRepair\Logs\repair_YYYYMMDD_HHMMSS_PID.log
```

无法写入时回退：

```text
%TEMP%\PrinterRepair_YYYYMMDD_HHMMSS_PID.log
```

目录名沿用既有打印工具的路径，以便复用原有权限和日志收集习惯。日志为 UTF-8，包含：

- 计算机名、Windows 用户名、是否提权；
- 服务状态和 Win32 / DNS 错误码；
- 每个网卡的枚举信息；
- 每个 ping 目标的 RTT、状态；
- DNS 查询状态、HTTP 结果、代理信息；
- 打印机、端口、驱动、作业、USB 设备和队列文件处理结果；
- helper 执行结果。

### 11.4 隐私提醒

日志可能包含 Windows 用户名、打印文档名、共享路径、MAC、IP、设备路径等。外发前应按单位规定检查，不要直接上传到公开仓库或公开网盘。

### 11.5 给网络 / 机房管理员的交接字段

```text
故障时间：
计算机名 / 使用人：
楼层 / 办公室 / 工位：
网卡名称与 MAC：
IPv4 / 掩码：
网关与网关 ARP MAC：
DHCP 状态 / 服务器：
DNS：
同网段参考结果：
其他区域参考 1 / 2：
公网 IP / DNS / HTTPS 结果：
是否多网卡 / VPN / 代理：
程序主结论：
报告与日志文件：
```

请运维者将下列信息交给负责机房 / 网络设备的管理人员，由其结合交换机 MAC 表、接入端口、VLAN、ARP 表、上联口、DHCP / DNS 服务和出口状态进一步确认。**这些信息用于辅助查询，不等于程序已定位到具体端口。**

## 12. 打印机修复的运维注意事项

### 12.1 执行顺序

1. 检查权限，查询 Spooler 和 LanmanServer；
2. 枚举全部共享会话；
3. 确定实际后台打印目录；
4. 初次枚举打印机和扫描队列；
5. 重启 Spooler 及其活动依赖，并尝试恢复依赖；
6. 再次枚举打印机、检查 Spooler 停止状态、重新扫描队列；
7. 按条件清理队列；
8. 按共享会话安全策略决定是否重启 / 启动 LanmanServer；
9. 最终查询服务、记录 USB 设备、枚举打印机并生成摘要。

### 12.2 队列清理的严格范围

只有以下条件同时满足才会进入删除流程：

- 重启后 Spooler 严格为 `SERVICE_STOPPED`；
- 扫描到队列文件；
- 目录通过默认系统 Spool 目录白名单；
- 使用者明确选择“是”；
- 为清理再次停止 Spooler 和依赖成功。

删除时只处理目标目录第一层、最终扩展名为 `.SPL` / `.SHD` 的非目录文件，不递归，不区分任务 ID、时间或所有者。不删除驱动、端口、打印机配置和其他文件，也不备份任务。

自定义 Spool 目录、其他盘、父目录、路径穿越或无法确认的目录不会自动清理。

### 12.3 LanmanServer 何时跳过

- Server 正在运行且发现任意共享会话：跳过重启；
- 会话枚举失败：为安全起见跳过；
- 真正停止前会再次检查，失败或有会话仍跳过；
- Server 原本未运行时会尝试启动；
- 因共享会话而跳过 Server，不必然导致最终修复失败。

### 12.4 成功状态的含义

最终“修复成功”要求 Spooler 正在运行、打印机枚举成功，并且没有队列删除、停止、Server 或依赖恢复错误。

以下情况不阻止显示成功：

- Server 因共享会话被跳过；
- 使用者取消队列清理；
- 仍有缺纸、离线等人工提示；
- 没有枚举到打印机；
- USB 枚举失败。

因此“打印服务已恢复”不等于打印机硬件、网络、驱动和共享主机全部正常。

### 12.5 当前必须注意的提示不一致

打印机模块在“重启后无法读取打印机状态”时，部分提示会让人以为绝不会删除队列；但实际清理条件没有强制要求打印机枚举成功。最终“队列文件未被擅自删除”的文案也可能与实际清理路径不一致。

运维者在遇到打印机枚举失败时，应：

1. 先保存完整日志；
2. 不要仅凭提示判断队列是否被删除；
3. 查看日志中的 `DeleteFileW` / 删除计数和 `queue_cleared` 等记录；
4. 将该问题反馈给开发者，优先修正安全条件和提示。

## 13. 现场验收清单

正式大规模下发前，建议运维者在测试电脑和测试网络完成：

### 网络

- [ ] 正常联网、拔网线、禁用网卡、无有效 IP、IP 冲突；
- [ ] 网关禁 ping 但 HTTPS 正常，不误判为断网；
- [ ] 同网段和两个其他内网目标分别成功 / 失败；
- [ ] 公网 IP 失败但 HTTPS 成功，不误判为运营商故障；
- [ ] 内网 DNS 正常、系统 DNS 异常；
- [ ] 有线 / Wi‑Fi / VPN / 虚拟机多网卡；
- [ ] 代理、PAC、证书和网站异常；
- [ ] 静态 IP 不被 DHCP 续订修改；
- [ ] 网卡重启后能恢复，远程场景风险提示有效；
- [ ] 修复后旧结论标记过期，重新诊断后恢复；
- [ ] INI 的 UTF-8、ANSI、UTF-16 LE 编码和显式留空行为。

### 打印机

- [ ] 正常测试打印机的 Spooler 和依赖恢复；
- [ ] 有共享会话时 Server 被安全跳过；
- [ ] 无共享会话时 Server 按计划处理；
- [ ] 队列清理选“否”不删除，选“是”只删除匹配文件；
- [ ] 自定义 Spool 目录不清理；
- [ ] 枚举失败时的真实删除行为与提示一致；
- [ ] 共享、USB、网络打印机状态提示合理；
- [ ] 不同 UAC 账号下不会误操作其他使用者的打印首选项。

### 交付

- [ ] EXE 哈希与 `.sha256` 一致；
- [ ] ZIP 解压后 EXE 与 INI 同目录；
- [ ] 报告可复制、可保存、可手动发送；
- [ ] 日志外发前完成隐私检查；
- [ ] 杀软 / 应用控制策略允许，且未通过关闭安全软件绕过。

---

# 第三部分：开发者指南

## 14. 代码结构与模块职责

```text
.
├── readme.md
├── LICENSE
├── .gitignore
├── build.sh
├── network-targets.ini
├── dist/                         # 随仓库发布的现成 Windows 程序
│   ├── ITDesktopToolbox.exe
│   ├── ITDesktopToolbox.exe.sha256
│   ├── network-targets.ini
│   └── ITDesktopToolbox-deploy.zip
├── src/
│   ├── main.c                  # Windows 入口、打印机 GUI、UAC、单实例、参数分发
│   ├── repair.[ch]             # 打印机修复编排与最终成功判定
│   ├── repair_policy.[ch]      # 队列文件、目录白名单、修复计划纯策略
│   ├── repair_services.[ch]    # SCM、依赖服务、共享会话
│   ├── repair_print.[ch]       # 打印机、作业、DEVMODE、USB、队列目录与文件
│   ├── repair_log.[ch]         # UTF-8 日志、进度和动态摘要
│   ├── device_policy.[ch]      # 设备状态、端口类型、UNC 主机纯策略
│   ├── net_policy.[ch]         # INI、结论、目标确认、helper 路径纯策略
│   ├── network.[ch]            # 网卡、ICMP、DNS、HTTP、ARP、报告
│   ├── network_repair.c        # 网络修复与提权 helper
│   ├── network_ui.[ch]         # 网络窗口、工作线程、按钮和报告保存
│   ├── toolbox_home.[ch]       # 工具箱首页
│   ├── app.rc                  # 版本资源和 manifest 引用
│   └── app.manifest            # x86、asInvoker、Win7+、Common Controls 6、DPI
└── tests/
    ├── test_policy.c
    ├── test_device_policy.c
    └── test_net_policy.c
```

依赖关系：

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

`net_policy.c`、`repair_policy.c`、`device_policy.c` 可在非 Windows 主机上做纯 C 策略测试；`network.c`、`network_repair.c`、`network_ui.c`、`main.c` 依赖 Windows API。

## 15. 入口、命令行和权限

`wWinMain` 按以下顺序分发：

1. `--printer`：进入打印机模块；
2. `--net-helper <action> <if_index> <log_path>`：进入网络 helper；
3. 无参数或其他参数：进入工具箱首页。

没有静默修复、自动确认、指定打印机、指定报告路径等命令行功能。

manifest 使用 `asInvoker`，不会启动即强制 UAC。

- 打印机模块：已提权，或能以服务查询 / 启动 / 停止权限同时打开 Spooler 和 LanmanServer；否则通过 `runas` 以 `--printer` 重启自身；
- 网络诊断：普通权限执行大部分采集；
- 网络修复：按需 `runas`，helper 不再次验证令牌是否已提升；
- 打印机提权新进程不等待退出码；网络 helper 等待退出码。

网络窗口使用静态全局 `NetWindow net` 保持单实例；后台线程通过 `WM_NET_PROGRESS` 和 `WM_NET_DONE` 更新 UI。窗口运行中禁止关闭，首页在网络窗口打开时禁用。

## 16. 网络采集实现细节

### 16.1 网卡选择

只把以太网和 IEEE 802.11 视为物理网卡。选择顺序：

1. `GetBestInterfaceEx` 依次查询到 `PublicIP1`、`SameSubnetReference`、`OtherSiteReference1`、显式网关的路由；
2. 都失败时查询到 `223.5.5.5` 的路由；
3. 路由指向物理网卡时优先选择；
4. 只有一个活动物理网卡时选择它；
5. 否则按“已 Up 且有单播地址的以太网 3 分、Wi‑Fi 2 分”排序；
6. 最后回退到第一个物理网卡，用于展示禁用 / 未连接状态。

`net_target_is_confirmed` 的规则：

- 接口索引为 0：不确认；
- 路由索引非 0：必须与所选接口相同；
- 路由未知且只有一个物理网卡：确认；
- 路由未知且有多个物理网卡：只有一个活动网卡且选中它时确认。

### 16.2 地址、DHCP、冲突和 ARP

`GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_INCLUDE_PREFIX)`：

- 最多 4 次缓冲重试，上限 16 MiB；
- `OperStatus == IfOperStatusUp` 表示链路 Up；
- `GetIfEntry` 读取管理状态；查询失败时默认按启用处理；
- 首个非 `0.0.0.0`、非 APIPA 地址作为报告 IPv4；
- APIPA 可与正常 IPv4 并存；只有 `valid_ip == 0` 才进入 DHCP 主结论；
- `DadState == IpDadStateDuplicate` 标记冲突，不是主动全网 ARP 扫描；
- `Dhcpv4Server` 非空且非 `0.0.0.0` 表示发现 DHCP 服务器；
- `gateway_count` 只统计所选网卡；
- `SendARP` 获取网关 MAC，仅用于报告；
- 网卡枚举彻底失败设置 `adapter_query_failed`。

### 16.3 ICMP

- `IcmpSendEcho`，32 字节载荷、TTL 64；
- 只有 `IP_SUCCESS` 算成功；
- 每目标独立超时；
- 同类公网 / 其他内网目标通常为“任一成功即该类成功”，逐目标详细结果写日志；
- 未绑定源接口。

### 16.4 DNS

`DnsQuery_W` 查询 A 记录，使用：

```text
DNS_QUERY_BYPASS_CACHE
DNS_QUERY_NO_HOSTS_FILE
DNS_QUERY_NO_NETBT
```

指定服务器通过 `IP4_ARRAY` 传入；系统 DNS 使用 `NULL`。不测试 AAAA、DoH、DoT，也不逐台测试系统 DNS。指定 DNS 失败后会额外 ping，但 ping 结果不参与策略。

### 16.5 HTTP / HTTPS 和代理

- `WinHttpCrackUrl` 解析 URL，发送 HEAD；
- 接受 `http://` 和 `https://`；
- 超时为 `PingTimeoutMs * 2`，分别用于 resolve / connect / send / receive；
- 100–599 均视为传输成功；
- Windows 6.3+ 使用自动代理；旧系统读取当前用户 IE 显式代理及 bypass；
- WinINET option 38 动态读取代理；
- `proxy_auto_config` 来自代理字符串中 `://` 或 `.pac` 的启发式判断，并非直接读取 `AutoConfigUrl`；
- WinINET 检测结果与 WinHTTP 实际代理不能视为完全一致。

## 17. 网络结论优先级和 findings

### 17.1 主结论顺序

修改前必须补回归测试。当前顺序：

1. 网卡查询失败且 HTTPS、公网 IP 均未成功 → `UNKNOWN`；
2. 网卡不存在、禁用或链路未连接 → `LOCAL_LINK`；
3. IP 冲突 → `IP_CONFLICT`；
4. 无有效 IPv4 → `DHCP`；
5. 任一其他内网参考失败：部分失败 → `INTRANET_PARTIAL`，全部失败 → `INTRANET_CORE`；
6. HTTPS 或公网 IP 成功：
   - HTTPS 成功 → `ONLINE`；
   - 否则 DNS 已测且失败 → `DNS`；
   - 否则配置 HTTPS 但失败 → `PROXY_OR_HTTPS`；
   - 否则 → `ONLINE`；
7. 无网关 → `LOCAL_CONFIG`；
8. 网关探测启用、无回应且没有其他内网成功参考 → `GATEWAY_ACCESS`；
9. 公网 IP 全失败 → `EGRESS_OR_POLICY`；
10. DNS 失败 → `DNS`；
11. HTTPS 失败 → `PROXY_OR_HTTPS`；
12. 有效 IP 且网关可达 → `INTRANET_OK_PUBLIC_UNKNOWN`；
13. 其余 → `UNKNOWN`。

### 17.2 findings 位

| 位 | 宏 | 含义 |
|---|---|---|
| 0 | `NET_FINDING_LINK_DOWN` | 链路断开 |
| 1 | `NET_FINDING_ADAPTER_DISABLED` | 网卡禁用 |
| 2 | `NET_FINDING_APIPA` | 存在 APIPA 地址 |
| 3 | `NET_FINDING_NO_GATEWAY` | 未采集到网关 |
| 4 | `NET_FINDING_GATEWAY_NO_REPLY` | 网关无回应 |
| 5 | `NET_FINDING_SAME_SUBNET_NO_REPLY` | 同网段参考无回应 |
| 6 | `NET_FINDING_INTRANET_OUTAGE` | 其他内网参考全部失败 |
| 7 | `NET_FINDING_PUBLIC_IP_FAIL` | 公网 IP 全部失败 |
| 8 | `NET_FINDING_DNS_FAIL` | 系统 DNS 失败 |
| 9 | `NET_FINDING_HTTPS_FAIL` | HTTP / HTTPS 全部失败 |
| 10 | `NET_FINDING_PROXY` | 代理或自动配置线索 |
| 11 | `NET_FINDING_MULTI_GATEWAY` | 所选网卡多网关 |
| 12 | `NET_FINDING_DHCP_NO_SERVER` | DHCP 启用、IP 有效但未见服务器字段 |
| 13 | `NET_FINDING_MULTIPLE_ADAPTERS` | 多个活动物理 / 无线网卡 |
| 14 | `NET_FINDING_DNS_CLIENT_MISMATCH` | 指定内网 DNS 成功而系统 DNS 失败 |
| 15 | `NET_FINDING_ADAPTER_QUERY_FAIL` | 网卡枚举失败 |
| 16 | `NET_FINDING_INTRANET_PARTIAL` | 其他内网参考部分失败 |
| 17 | `NET_FINDING_ROUTE_NONPHYSICAL` | 路由指向非物理接口 |

IP 冲突目前没有独立 finding 位。

## 18. 打印机实现细节与维护陷阱

### 18.1 队列目录白名单

只允许：

```text
<Windows 目录>\System32\spool\PRINTERS
```

去除末尾反斜杠后，剩余路径必须严格匹配 `\system32\spool\printers`；仅 ASCII 大小写不敏感。自定义目录、其他盘、父目录和路径穿越均拒绝。WOW64 下会关闭文件系统重定向，并以 `KEY_WOW64_64KEY` 读注册表。未解析符号链接 / 重解析点。

### 18.2 服务和枚举

- 服务状态等待通常最长 30 秒，每 250 ms 轮询；
- 不修改服务启动类型；
- 最多跟踪 24 个活动依赖，超限时在停止服务前中止停止树；
- 停止失败后仍尝试启动根服务并恢复已记录依赖；
- 最终成功要求 Spooler 严格 `SERVICE_RUNNING`；
- 打印机枚举使用 `PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS`、`PRINTER_INFO_2W`，最多 3 次缓冲重试；
- UI 最多显示 32 台，日志可记录更多；
- 本地作业最多枚举 64 个；
- 共享判断主要依据名称、`pServerName` 和端口中的 UNC 字符串，不是读取真实共享属性；
- 不会根据 `USER_INTERVENTION` 直接断言卡纸，也不会把普通 `ERROR` 直接称为离线。

### 18.3 需要优先修正的问题

1. **打印机枚举失败与队列清理 / 摘要不一致**：把安全条件真正接入执行器，并补“枚举失败 + 有队列文件 + 用户同意”的测试。
2. **网络探测未绑定网卡**：不要假设 `if_index` 决定 ICMP / DNS / HTTP 出口。
3. **部分结论文案超过证据**：例如“网关可用”“公网 IP 正常”“域名可解析”并不总是已证实。
4. **网络 findings 测试断言偏弱**：当前 `evaluate` 只检查期望掩码与实际掩码的交集非零；多位期望可能只验证一位，`expected == 0` 时也未检查实际为 0。应逐位比较完整掩码。
5. **DHCP_NO_SERVER 测试数据不匹配**：实现要求 `dhcp_enabled && valid_ip && !dhcp_server_found`，但 APIPA 用例设置了 `valid_ip = 0`，不能证明该位。
6. **修复后证据未全部清空**：`diagnosis_current = 0` 使报告标记 STALE，但旧 evidence 仍可能输出；维护时应明确哪些字段已重采、哪些已过期。
7. **取消队列清理后的依赖恢复**：使用新的空依赖列表，且部分失败可能未设置 `queue_cleanup_incomplete`。
8. **声明性计划字段**：`PLAN_RESTART_SPOOLER` 和 `clear_requires_confirmation` 当前没有被执行器完整读取；修改它们不会自动改变行为。
9. **未使用字段 / 常量**：如 `driver_version`、`report_truncated`、`NET_WORK_TIMEOUT`，不要误以为已有采集或超时控制。
10. **Winsock helper**：`netsh` 未使用绝对系统路径；30 秒等待超时后不会终止已启动进程。

## 19. 在 Windows 上构建（开发者）

**公司电脑使用 Windows；使用者和运维者不需要执行本节。** 只有修改源码或重新发布 EXE 的开发者需要构建环境。

### 19.1 推荐：Windows + MSYS2 / MinGW

1. 按 MSYS2 官方文档安装并更新 MSYS2；
2. 打开 **MINGW32** 终端；
3. 安装 32 位 MinGW GCC 与 Binutils：

```bash
pacman -S --needed mingw-w64-i686-gcc mingw-w64-i686-binutils
```

4. 进入项目目录并执行：

```bash
./build.sh
```

`build.sh` 是 Bash 脚本，因此在 MSYS2 终端运行；**最终产物仍是原生 Windows EXE，运行它不需要 MSYS2。**

### 19.2 备选：WSL / Linux 交叉编译

```bash
sudo apt-get update
sudo apt-get install -y gcc-mingw-w64-i686
./build.sh
```

也可覆盖工具变量：

```bash
CC=i686-w64-mingw32-gcc \
WINDRES=i686-w64-mingw32-windres \
STRIP=i686-w64-mingw32-strip \
NATIVE_CC=cc \
./build.sh
```

### 19.3 构建脚本做了什么

1. 用 `NATIVE_CC` 编译并运行三个策略测试；
2. 编译 `src/app.rc`；
3. 以 C99、Unicode、`WINVER=0x0601`、`_WIN32_WINNT=0x0601` 编译全部源码；
4. 静态链接 GCC 运行库，启用 NX、ASLR 和 Windows GUI 子系统；
5. 链接 Winsock、IP Helper、WinHTTP、DNS、WinSpool、NetAPI、SetupAPI 等系统库；
6. strip 后输出 `dist/ITDesktopToolbox.exe`；
7. 生成 `dist/ITDesktopToolbox.exe.sha256`，并把根目录 INI 复制到 `dist/network-targets.ini`。

当前策略测试共有 **170 行 PASS**：

- 打印机策略 27；
- 设备策略 34；
- 网络策略 109。

PASS 行数不是代码覆盖率，也不能证明真实 Windows API、UAC、UI、DHCP、交换机或运营商行为已经验证。

### 19.4 静态分析与 Sanitizer

```bash
i686-w64-mingw32-gcc -std=c99 -DUNICODE -D_UNICODE \
  -DWINVER=0x0601 -D_WIN32_WINNT=0x0601 -Isrc \
  -Wall -Wextra -Werror -fanalyzer -fsyntax-only \
  src/main.c src/repair.c src/repair_log.c src/repair_services.c \
  src/repair_print.c src/repair_policy.c src/device_policy.c \
  src/net_policy.c src/network.c src/network_repair.c \
  src/network_ui.c src/toolbox_home.c
```

纯策略测试可在 Linux 上使用 ASan / UBSan：

```bash
cc -std=c99 -g -O1 -fsanitize=address,undefined \
  -fno-omit-frame-pointer -Isrc \
  tests/test_net_policy.c src/net_policy.c \
  -o /tmp/net_policy_asan
ASAN_OPTIONS=detect_leaks=1 /tmp/net_policy_asan
```

## 20. 发布流程

当前仓库**有意跟踪已编译的 EXE、INI、SHA-256 和部署 ZIP**，方便使用者直接下载。每次修改 Windows 源码后：

1. 修改或补充测试；
2. 在 Windows / MSYS2 或交叉编译环境运行 `./build.sh`；
3. 运行 `-fanalyzer`，必要时运行 Sanitizer；
4. 检查 PE32 GUI、DLL 依赖和版本资源；
5. 在真实 Win7 SP1 / Win10 和测试网络完成验收；
6. 更新 `dist/ITDesktopToolbox.exe`、`dist/network-targets.ini`、`dist/ITDesktopToolbox.exe.sha256`；
7. 运行 `./package-release.sh` 重新生成部署 ZIP；脚本会校验 EXE 哈希，并把 ZIP 内 README 的下载链接改为同目录文件名；
8. 如哈希变化，同步发布说明或改为只引用 `.sha256` 文件；
9. 将源码、`readme.md`、`package-release.sh` 和发布产物一起提交到 `main`。

`package-release.sh` 需要 Bash、`sha256sum`、`sed` 和 `zip`。Windows 开发者可在 MSYS2 终端运行：

```bash
./package-release.sh
```

ZIP 中的 `readme.md` 是使用说明副本；仓库首页始终以根目录 `readme.md` 为准。

## 21. 二次开发检查清单

### 修改 INI

- [ ] 同步 `NetConfig` 容量、默认值、解析分支、示例 INI、报告和测试；
- [ ] 区分“缺键保留默认”和“显式留空禁用”；
- [ ] 测试非法值、重复键、别名、编码和长度边界；
- [ ] 不提交真实凭据或未经授权的敏感拓扑。

### 修改网络结论

- [ ] 先写失败的回归测试；
- [ ] 断言 `primary`、`scope` 和完整 findings 掩码；
- [ ] 区分“未配置”“未测试”“测试失败”“全部失败”“部分失败”；
- [ ] 检查正向 HTTPS / 公网证据与 ICMP / DNS 失败的优先级；
- [ ] 同步文案、报告和本文档；
- [ ] 用真实多网卡、VPN、代理和内网样本复核。

### 修改网络修复

- [ ] 保持目标网卡未确认时的保守策略；
- [ ] 新 helper action 同步参数解析、动作白名单、风险确认、日志路径和测试；
- [ ] 不通过命令行传递密码；
- [ ] 修复后使旧结论失效；
- [ ] 工作线程不得直接操作 HWND；
- [ ] 检查线程、句柄、日志和窗口销毁路径。

### 修改打印机清理 / 服务

- [ ] 先读 `repair_run` 的真实执行顺序；
- [ ] 新安全条件必须接入执行器，不能只增加无人读取的字段；
- [ ] 保留目录白名单、用户明确确认和服务停止成功条件；
- [ ] 检查自定义目录、WOW64、重解析点、依赖恢复、超时和用户取消；
- [ ] 摘要必须区分取消、跳过、部分失败和成功。

### Win32 / MinGW 兼容

- 使用 C99 和 Unicode 宽字符，不要把 `wchar_t` 当 UTF-8 `char`；
- Windows 的 `wchar_t` 为 16 位，Linux 通常为 32 位，纯策略测试不要依赖 Windows 结构；
- `wcsncpy`、`_snwprintf` 后必须确认 NUL 终止；
- `winsock2.h` 必须先于 `windows.h`；
- `GetAdaptersAddresses` 缓冲区溢出后按新 `size` 重新分配；
- 新 API 必须确认 Win7 可用性，必要时动态加载并降级；
- MinGW 头文件与 Windows SDK 可能存在结构 / 函数差异，此前已处理 `IP_ADAPTER_ADDRESSES`、`Dhcpv4Enabled`、`IP_OPTION_INFORMATION.Timeout`、`AdapterName`、`DnsFlushResolverCache` 和 WinINET / WinHTTP 类型冲突；
- 发版时同步 `app.rc`、`app.manifest`、窗口标题、日志版本、WinHTTP User-Agent 和本文档。

## 22. 常见问题

### 使用者：程序会不会自动把结果发给运维者？

不会。复制只到剪贴板，保存只写本机。需要使用者手动粘贴到微信 / 飞书 / 邮件，或把报告作为附件发送；打电话时可直接念主结论。

### 使用者：为什么只发 EXE 也能运行，还要 INI？

EXE 有内置默认目标；INI 用于增加公司同网段、其他楼层、内网 DNS 等检测点。需要这些对照结果时，必须让 INI 与 EXE 同目录。

### 运维者：为什么不能直接断定是交换机或运营商故障？

单台电脑只能看到本机到若干目标的探测结果。目标主机禁 ping、防火墙、VPN、代理、路由和局部接入故障都可能产生相似现象，必须结合其他电脑和机房数据。

### 运维者：为什么日志目录仍叫 `PrinterRepair`？

这是既有日志路径，为保持权限和收集习惯而沿用。修改目录会影响日志查找和 helper 白名单，不应只改显示名称。

### 开发者：仓库为什么提交 EXE？

为了让使用者和运维者开箱即用。EXE 属于发布产物，修改源码后必须重新构建并同步更新；`build/`、旧版 EXE、源码 ZIP、临时日志等仍被忽略。

### 开发者：运行时是否需要安装 MSYS2？

不需要。MSYS2 / MinGW 只用于开发者重新编译。使用者和运维者直接运行仓库中的 Windows EXE。

---

## 23. GitHub 与 Gitee 同步

- GitHub：<https://github.com/runqing1/the-ultimate-all-in-one-toolkit-for-windows-desktop-support>
- Gitee：<https://gitee.com/li-run-qing/the-ultimate-all-in-one-toolkit-for-windows-desktop-support>

GitHub 工作流 `.github/workflows/sync-gitee.yml` 会在 GitHub `main` 收到推送后，把**完整文件树**同步到 Gitee `main`；也可以在 GitHub Actions 页面手动运行 `Sync main to Gitee`。

首次启用需要仓库管理员在 GitHub 的 **Settings → Secrets and variables → Actions** 中添加：

```text
Name:  GITEE_TOKEN
Value: 具有 projects 权限的 Gitee 私人令牌
```

- 不要把令牌写入源码、INI、Git 远程 URL 或本 README；
- 未配置 `GITEE_TOKEN` 时，工作流会明确提示并跳过，不会误报同步成功；
- 同步任务保留 Gitee 的 Git 历史，只增删 / 更新文件，并在有变化时创建 `sync: GitHub <sha>` 提交；
- 如果 Gitee 上存在 GitHub 没有的独立修改，`git push` 会因非快进而失败，**不会强制覆盖**。此时应先把 Gitee 的修改合并到 GitHub，或由开发者确认后处理；
- 由于当前 GitHub 仓库与 Gitee 仓库的 Git 对象哈希格式不同（前者 SHA-256、后者 SHA-1），两端提交 SHA 不保证相同；同步以文件内容为准，不以提交 SHA 相同作为完成标准；
- EXE、ZIP 等二进制文件也会随文件树同步。GitHub Release / Gitee Release、Issue、PR 和 Star 不在此同步范围内。

## 24. 许可证

仓库保留 Apache License 2.0，详见 [LICENSE](LICENSE)。源码、文档和内部发布包的使用还应遵守所在单位的软件管理与信息安全规定。
