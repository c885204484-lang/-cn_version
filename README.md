# 墨水屏日历中文版：代码学习手册

本工程基于 Juno-cyber / Juno EDA 的 Xiaotian_Epaper 项目重构，用来学习 STM32、CMake、CMSIS-RTOS2 与 FreeRTOS。原作者工程保持不变；本目录是独立的中文版学习工程。

硬件为 STM32F103CBT6、DS1302、VC-02 离线语音模块和 2.9 寸墨水屏。固件最重要的设计原则是“单一所有权”：只有 `appTask` 能修改 `AppState`，只有 `rtcTask` 能访问 DS1302，只有 `displayTask` 能访问墨水屏。

## 先运行起来

需要 VS Code STM32 扩展附带的 STM32CubeCLT，或独立安装 CMake、Ninja、GNU Arm Embedded GCC 与 STM32CubeProgrammer。工具链会依次搜索 CubeCLT 环境、`STM32CubeCLT_PATH`、`ARM_GCC_ROOT` 和系统 `PATH`。

```powershell
cd Firmware
cmake --preset Debug
cmake --build --preset Debug
cmake --build --preset Debug --target flash
```

其他构建预设：

```powershell
cmake --preset Release
cmake --build --preset Release
cmake --preset RelWithDebInfo
cmake --build --preset RelWithDebInfo
```

黑白红屏为默认值；黑白屏使用：

```powershell
cmake --preset Debug -DEPAPER_TRICOLOR=OFF
```

ELF、HEX、BIN、MAP、反汇编列表、内存报告和 `compile_commands.json` 位于 `Firmware/out/build/<Preset>/`。

## 从哪里开始读代码

建议按以下顺序阅读：

1. `Firmware/Application/Inc/app_types.h`：先认识 `AppCommand`、`RtcTime`、`AppState`、`UiSnapshot` 和 `DriverStatus`。
2. `Firmware/Core/Src/main.c`：HAL 外设初始化、中断入口、启动 RTOS。
3. `Firmware/Application/Src/rtos_app.c`：任务、队列、事件标志、静态内存和所有权规则。
4. `Firmware/Application/Src/command_parser.c`：串口文本如何映射为命令。
5. `Firmware/Application/Src/app_time.c`：日期合法性、闰年、月末和时间调整。
6. `Firmware/Application/Src/refresh_policy.c`：刷新合并、静默时段和寿命降级。
7. `Firmware/Libraries/ds1302/ds1302.c`：微秒级三线时序与 BCD 校验。
8. `Firmware/Libraries/EPD_W21/EPAPER.c`：SPI1发送、BUSY超时和错误返回。

纯逻辑模块与 HAL 解耦，因此可在电脑上直接测试：

```powershell
cmake --preset HostTest
cmake --build --preset HostTest
ctest --preset HostTest
```

## 七个任务如何协作

```mermaid
flowchart LR
    ISR1["USART2 / 调试串口中断"] -->|"AppCommand"| CQ["command_queue"]
    ISR2["按键 EXTI"] -->|"线程标志"| INPUT["inputTask\n消抖"]
    INPUT -->|"AppCommand"| CQ
    CQ --> APP["appTask\n唯一修改 AppState"]
    RTC["rtcTask\n独占 DS1302"] -->|"RtcTime"| RQ["rtc_sample_queue"]
    APP -->|"RtcRequest"| RTC
    RQ --> APP
    APP -->|"只读 UiSnapshot"| UQ["ui_queue"]
    UQ --> DISPLAY["displayTask\n独占 EPD"]
    DISPLAY -->|"计数保存请求"| RTC
    APP --> LQ["log_queue"]
    DISPLAY --> LQ
    RTC --> LQ
    LQ --> LOGGER["loggerTask\n独占 USART1 输出"]
    APP --> HB["heartbeat_events"]
    RTC --> HB
    DISPLAY --> HB
    INPUT --> HB
    LOGGER --> HB
    HB --> SUP["supervisorTask\n喂独立看门狗"]
    BOOT["bootstrapTask\n初始化后退出"] --> APP
    BOOT --> RTC
    BOOT --> DISPLAY
```

这样拆分的目的不是“任务越多越好”，而是让慢速硬件操作有明确所有者。墨水屏刷新期间，RTC、输入和命令任务仍可被内核调度。

## 启动时序

```mermaid
sequenceDiagram
    participant Reset as Reset_Handler/main
    participant Kernel as CMSIS-RTOS2
    participant Boot as bootstrapTask
    participant RTC as rtcTask
    participant App as appTask
    participant EPD as displayTask
    Reset->>Reset: HAL、时钟、GPIO、SPI、UART、IWDG初始化
    Reset->>Kernel: osKernelInitialize()
    Reset->>Kernel: rtos_app_init()创建静态对象和任务
    Reset->>Kernel: osKernelStart()
    Kernel->>Boot: 运行高优先级启动任务
    Boot->>RTC: 初始化DS1302并读取刷新计数
    Boot->>EPD: 初始化屏幕，BUSY等待带超时
    alt 外设正常
        Boot->>Kernel: 设置SYS_EVT_READY
    else 外设故障
        Boot->>Kernel: 设置FAULT/DEGRADED后仍置READY
    end
    Boot->>Boot: osThreadExit()
    Kernel-->>RTC: 开始每秒采样
    Kernel-->>App: 消费时间和命令
    Kernel-->>EPD: 消费最新UiSnapshot
```

`bootstrapTask` 退出后释放的是任务运行资格；它的栈和控制块是静态数组，不涉及运行期堆释放。

## 命令如何走到屏幕

```mermaid
sequenceDiagram
    participant IRQ as UART/EXTI ISR
    participant Input as inputTask
    participant Q as command_queue
    participant App as appTask
    participant UIQ as ui_queue
    participant Display as displayTask
    participant EPD as 墨水屏
    alt UART或语音命令
        IRQ->>Q: 非阻塞投递AppCommand
    else 按键
        IRQ->>Input: 设置线程标志
        Input->>Input: 约20ms软件消抖并复读GPIO
        Input->>Q: 稳定按下一次只投递一个命令
    end
    Q->>App: 唤醒并批量取出命令
    App->>App: 修改唯一的AppState
    App->>UIQ: 发布只读UiSnapshot
    UIQ->>Display: 获取快照并丢弃更旧快照
    Display->>Display: refresh_policy_decide()
    alt 允许刷新
        Display->>EPD: 局刷或全刷
        EPD-->>Display: DRIVER_OK / TIMEOUT / IO_ERROR
    else 静默或限频
        Display->>Display: 保留状态，等待下一事件
    end
```

中断上下文不修改场景、日期或刷新计数。它只投递消息或通知，因此业务状态不会被任务和 ISR 同时写入。

## 每分钟刷新与夜间静默

```mermaid
sequenceDiagram
    participant RTC as rtcTask
    participant App as appTask
    participant Policy as refresh_policy
    participant EPD as displayTask
    loop 每秒
        RTC->>App: 校验后的RtcTime
        App->>Policy: UiSnapshot
        alt 08:00–23:59 且分钟变化
            Policy->>EPD: 局部更新时间区域
        else 00:00–07:59
            Policy-->>EPD: 定时分钟刷新=跳过
        else 语音/按键/重要事件
            Policy->>EPD: 允许交互刷新并执行限频合并
        end
        opt 累计30次局刷
            Policy->>EPD: 执行一次全刷消残影
        end
    end
```

刷新寿命策略：08:00–23:59 每天 960 次，两年约 `960 × 365 × 2 = 700,800` 次。达到 800,000 次输出预警；达到 900,000 次自动改为每 5 分钟刷新。100 万次来自原作者引用指标，本策略只是工程设计目标，不是屏幕厂商保证。

## 看门狗为什么不能由单个任务直接喂

```mermaid
sequenceDiagram
    participant Tasks as app/rtc/display/input/logger
    participant HB as heartbeat_events
    participant S as supervisorTask
    participant W as IWDG
    loop 监督周期
        Tasks->>HB: 各自置心跳位
        S->>HB: 等待全部HEARTBEAT_REQUIRED
        alt 所有必需任务均活跃
            S->>W: HAL_IWDG_Refresh()
        else 任一任务停止
            S--xW: 不喂狗，等待硬件复位
        end
    end
```

如果让任意一个正常运行的任务持续喂狗，其他任务死锁时系统也不会复位。集中监督能检测“局部活着、整体失效”。

## DS1302 单一所有权

```mermaid
flowchart LR
    App["appTask"] -->|"设置时间 RtcRequest"| Req["rtc_request_queue"]
    Display["displayTask"] -->|"保存刷新计数 RtcRequest"| Req
    Req --> RTC["rtcTask"]
    RTC -->|"唯一硬件访问者"| DS["DS1302寄存器/备用RAM"]
    DS --> RTC
    RTC -->|"合法RtcTime"| Samples["rtc_sample_queue"]
    Samples --> App
```

这消除了多个任务同时改变 GPIO 方向、CE 和 SCLK 时序的风险。DS1302 的 I/O 是双向单线数据，驱动会在读写阶段切换 GPIO 方向；这一段尤其不能并发。

## 关键数据类型

| 类型 | 含义 | 谁能修改 |
|---|---|---|
| `AppCommand` | 语音、按键和调试串口统一命令 | 生产者创建，`appTask`消费 |
| `RtcTime` | 已校验的公历时间 | `rtcTask`产生，纯逻辑函数可返回调整结果 |
| `AppState` | 当前时间、事件日期、场景和故障 | 仅`appTask` |
| `UiSnapshot` | 显示任务消费的不可变值拷贝 | `appTask`创建，`displayTask`只读 |
| `DriverStatus` | OK、超时、非法数据、未就绪、I/O错误 | 各驱动返回 |

`UiSnapshot` 使用值拷贝而不是共享指针。代价是队列中多复制几十字节，收益是显示刷新再慢也不会读到一半更新的状态。

## 串口调试命令

USART1 经 CH340N 作为调试串口。终端发送行命令：

| 命令 | 作用 |
|---|---|
| `stats` | 输出任务、队列高水位、刷新计数和资源诊断 |
| `time` | 输出当前 RTC 时间及有效性 |
| `scene` | 切换到下一显示场景 |
| `refresh` | 请求强制刷新 |
| `fault` | 输出故障标志和系统事件位 |
| `reboot` | 请求系统复位 |

命令解析器还负责把 VC-02 的识别结果映射到相同的 `AppCommand`，因此语音和串口不会形成两套业务分支。

## 可以照着做的 FreeRTOS 实验

1. 在 `appTask` 处理命令处打断点，观察 ISR 投递后任务何时被调度。
2. 连续发送 `scene`，观察 `command_queue` 高水位以及 `ui_queue` 只保留最新画面。
3. 临时让 EPD BUSY 固定为忙，确认超时后系统仍能响应 `time` 和 `fault`。
4. 暂停一个必需任务，观察 `supervisorTask` 不再喂 IWDG，随后检查复位原因。
5. 把时间设为 07:59:55，观察 08:00 恢复分钟刷新；再测试 23:59 到 00:00。
6. 在日期测试中加入 1900、2000、2100 年，理解“能被400整除”对世纪闰年的影响。
7. 将 SPI 阻塞发送替换为 DMA，使用任务通知等待完成，比较刷新期间 CPU 可用时间。

## 常见故障定位

| 现象 | 首先检查 |
|---|---|
| CMake 找不到编译器 | VS Code是否载入CubeCLT环境；`STM32CubeCLT_PATH`或`ARM_GCC_ROOT` |
| ST-Link无法烧录 | SWDIO、SWCLK、NRST、GND和目标3.3V参考；降低SWD频率 |
| 屏幕永久无响应 | J2实际针序、3.3V、RST、BUSY电平；串口`fault`输出 |
| 时间跳变或非法 | 32.768kHz晶振、VCC1电池、三线GPIO和BCD校验结果 |
| 语音无命令 | VC-02具体型号、5V供电、PA2/PA3交叉连接及串口波特率 |
| 高频重启 | 读取复位原因；检查缺失的任务心跳、栈溢出和IWDG周期 |

## 硬件资料

`Hardware/Schematic/墨水屏日历_cn_version_详细原理图.pdf` 是 7 页 A3 横向参考原理图；同目录还有 BOM、逐网连接表和引脚表。它用于学习、评审和重画 PCB，不是自动通过 ERC 的 EDA 源文件。制板前必须按实际采购的墨水屏转接板、VC-02 子型号和 CH340N 料号复核封装、电气参数与接插件针序。

## 许可证与来源

软件保留 GPLv3 和原作者署名；硬件资料按 CC BY-NC-SA 4.0。详细文本与来源说明位于 `LICENSES/`。
