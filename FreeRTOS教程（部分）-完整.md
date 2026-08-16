# STM32 HAL + FreeRTOS 常用知识教程

适用环境：STM32F103 + HAL + FreeRTOS 10.x。每章同时展示原生 FreeRTOS API 与 CMSIS-RTOS2 API。

阅读方式：先理解实际问题，再看代码，然后阅读本章函数参数说明，最后完成练习。

# 第 1 课详细版：互斥锁

## 1. 先回答一个实际问题

假设 `appTask` 和 `loggerTask` 都调用 `HAL_UART_Transmit()` 输出日志：

```c
HAL_UART_Transmit(&huart1, (uint8_t *)"time=12:30\r\n", 11, 100);
HAL_UART_Transmit(&huart1, (uint8_t *)"scene=2\r\n", 9, 100);
```

如果两个任务在相近时间运行，串口输出可能交错，变成一行不可解析的内容。原因不是 UART 硬件坏了，而是两个任务同时使用了同一个共享资源。

这时需要规定：同一时刻只能有一个任务进入“发送日志”这段代码。互斥锁就是用来表达这个规则的。

## 2. 互斥锁是什么

互斥锁（mutex，mutual exclusion）是一种带有“拥有者”概念的锁：

- 任务获取成功后，成为锁的拥有者；
- 其他任务获取同一把锁时会阻塞；
- 只有拥有者才能释放它；
- FreeRTOS 会在适用时使用优先级继承，降低优先级反转的影响。

它保护的是一段临界资源，而不是传递一个事件。

## 3. 它和二进制信号量的区别

二进制信号量更像“事件通知”：中断或任务可以释放它，另一个任务获取它。它没有严格的拥有者概念，也不提供优先级继承。

- “某件事发生了，请唤醒任务” -> 二进制信号量；
- “这段资源一次只能一个任务使用” -> 互斥锁。

不要用互斥锁等待 GPIO 中断，也不要用二进制信号量保护长期共享的 UART、SPI 或文件对象。

## 4. 原生 FreeRTOS API 示例

```c
#include "FreeRTOS.h"
#include "semphr.h"
#include "usart.h"
#include <string.h>

static SemaphoreHandle_t uart_mutex;

void log_mutex_init(void)
{
    uart_mutex = xSemaphoreCreateMutex();
    configASSERT(uart_mutex != NULL);
}

void log_printf(const char *text)
{
    if (xSemaphoreTake(uart_mutex, pdMS_TO_TICKS(100)) == pdPASS) {
        HAL_UART_Transmit(&huart1, (uint8_t *)text,
                          (uint16_t)strlen(text), 100);
        xSemaphoreGive(uart_mutex);
    } else {
        /* 锁超时：记录丢失、计数或进入错误处理 */
    }
}
```

关键原则是“拿锁后尽快释放”。不要在持锁期间 `vTaskDelay()`、等待另一个锁，或执行不需要保护的慢速工作。若使用静态分配，可使用 `xSemaphoreCreateMutexStatic()`，避免创建锁时申请堆内存。

## 5. 当前工程的 CMSIS-RTOS2 写法

```c
#include "cmsis_os2.h"

static osMutexId_t uart_mutex;

void log_mutex_init_cmsis(void)
{
    uart_mutex = osMutexNew(NULL);
    configASSERT(uart_mutex != NULL);
}

void log_printf_cmsis(const char *text)
{
    if (osMutexAcquire(uart_mutex, 100) == osOK) {
        HAL_UART_Transmit(&huart1, (uint8_t *)text,
                          (uint16_t)strlen(text), 100);
        osMutexRelease(uart_mutex);
    }
}
```

| 目的 | 原生 FreeRTOS | CMSIS-RTOS2 |
|---|---|---|
| 创建 | `xSemaphoreCreateMutex()` | `osMutexNew()` |
| 获取 | `xSemaphoreTake()` | `osMutexAcquire()` |
| 释放 | `xSemaphoreGive()` | `osMutexRelease()` |
| 删除 | `vSemaphoreDelete()` | `osMutexDelete()` |

## 6. 优先级反转

如果低优先级 `loggerTask` 持有 SPI 锁，高优先级 `displayTask` 等待 SPI，而中优先级 `inputTask` 持续运行，`loggerTask` 可能迟迟拿不到 CPU 来释放锁，这就是优先级反转。FreeRTOS 互斥锁会临时提升持锁任务的优先级，使其尽快释放锁；二进制信号量没有这个特性。

优先级继承不是万能的。持锁时间过长、锁嵌套太多，仍然会导致响应变慢。

## 7. 常见错误

### 错误一：在中断中使用互斥锁

互斥锁可能阻塞，不能在 ISR 中调用 `xSemaphoreTake()` 或 `osMutexAcquire()`。中断应使用 `...FromISR` API 或任务通知。

### 错误二：一个任务获取、另一个任务释放

这违反互斥锁的拥有者规则。需要任务间通知时，应使用队列、任务通知或二进制信号量。

### 错误三：锁嵌套导致死锁

如果任务 A 先锁 UART 再锁 SPI，而任务 B 先锁 SPI 再锁 UART，两个任务可能互相等待。必须统一加锁顺序，或把操作集中到一个外设所有者任务。

## 8. 为什么当前工程更适合“单一所有者”

你的项目让 `displayTask` 独占墨水屏，让 `rtcTask` 独占 DS1302，其他任务通过队列发送请求。这样能避免多个任务同时改变 GPIO 方向、SPI 时序或 DS1302 状态；互斥锁只用于确实短小且必须共享的资源，例如调试串口。

## 9. 练习

1. 找到 `rtos_app.c` 中 `app_log()` 和 `loggerTask`，解释为什么项目通过 `log_queue` 串行化日志。
2. 假设两个任务必须直接发送 UART，设计一把 `osMutexId_t`，最大等待时间为 100 ms。
3. 让一个任务持锁后延时 500 ms，观察另一个任务的响应，再改为只保护真正的 UART 调用。
4. 检查所有错误返回路径，确认成功获取锁后一定会释放。

---

## 本章函数参数速查
互斥锁

### `xSemaphoreCreateMutex()`

```c
SemaphoreHandle_t xSemaphoreCreateMutex(void);
```

- 作用：创建一把带优先级继承的互斥锁。
- 参数：无。
- 返回值：成功返回互斥锁句柄；堆内存不足返回 `NULL`。
- 注意：必须在调度器启动前或任务上下文中创建，不能在 ISR 中创建。

### `xSemaphoreTake(mutex, ticks_to_wait)`

- `mutex`：要获取的信号量/互斥锁句柄。
- `ticks_to_wait`：最多等待多少个系统 tick；`0` 表示立即返回，`portMAX_DELAY` 表示长时间等待。
- 返回值：`pdPASS` 表示获得锁，`pdFAIL` 表示超时。
- 注意：互斥锁必须由获取它的同一个任务释放。

### `xSemaphoreGive(mutex)`

- `mutex`：要释放的句柄。
- 返回值：成功为 `pdPASS`；句柄非法或释放规则错误时失败。
- 注意：不要在没有成功 `Take` 的路径中调用。

### `xSemaphoreCreateMutexStatic(buffer)`

- `buffer`：调用者提供的 `StaticSemaphore_t` 控制块地址。
- 返回值：互斥锁句柄；不会从 FreeRTOS heap 申请内存。

### CMSIS：`osMutexNew(attr)`

- `attr`：属性结构体指针；传 `NULL` 使用默认属性。
- 返回值：`osMutexId_t` 句柄；失败返回 `NULL`。
- 常用属性：`attr_bits` 可设置递归锁、优先级继承等，初学阶段使用 `NULL` 即可。

### CMSIS：`osMutexAcquire(mutex, timeout)`

- `mutex`：`osMutexNew` 返回的句柄。
- `timeout`：等待 tick 数；`0` 立即返回，`osWaitForever` 一直等待。在本工程中 100 tick 等于 100 ms。
- 返回值：成功 `osOK`；超时 `osErrorTimeout`。

### CMSIS：`osMutexRelease(mutex)`

- `mutex`：要释放的句柄。
- 返回值：成功 `osOK`；不是拥有者或句柄无效时返回错误。



---

# 第 2 课详细版：计数信号量

## 1. 先回答一个实际问题

假设系统有 3 个可重复使用的 DMA 缓冲区。任务拿到一个空闲缓冲区后填充数据，DMA 完成后归还。如果只用二进制信号量，只能表达“有/没有”，不能表达“还剩 0、1、2、3 个”。计数信号量内部保存的正是这个数量。

它还可用于累计事件：ISR 连续产生 3 次采样完成事件，任务稍后运行时可以连续 `Take` 3 次，而不会因为事件只保存一个二进制状态而丢失次数。

## 2. 原生 FreeRTOS：资源池

```c
#include "FreeRTOS.h"
#include "semphr.h"

#define BUFFER_COUNT 3u
static SemaphoreHandle_t free_buffers;

void dma_pool_init(void)
{
    /* 最大计数 3，初始有 3 个空闲资源 */
    free_buffers = xSemaphoreCreateCounting(BUFFER_COUNT, BUFFER_COUNT);
    configASSERT(free_buffers != NULL);
}

bool acquire_buffer(void)
{
    return xSemaphoreTake(free_buffers, pdMS_TO_TICKS(50)) == pdPASS;
}

void release_buffer(void)
{
    xSemaphoreGive(free_buffers);
}
```

注意：信号量只记录数量，不保存缓冲区地址。真正的缓冲区仍需由数组、队列或内存池管理。

## 3. CMSIS-RTOS2 对照

```c
#include "cmsis_os2.h"

static osSemaphoreId_t free_buffers;

void dma_pool_init_cmsis(void)
{
    free_buffers = osSemaphoreNew(3u, 3u, NULL);
    configASSERT(free_buffers != NULL);
}

bool acquire_buffer_cmsis(void)
{
    return osSemaphoreAcquire(free_buffers, 50u) == osOK;
}

void release_buffer_cmsis(void)
{
    (void)osSemaphoreRelease(free_buffers);
}
```

`osSemaphoreNew(max_count, initial_count, attr)` 的两个数字不要写反：最大值决定上限，初始值决定刚创建时可获取几次。

## 4. 与二进制信号量比较

二进制信号量的计数上限是 1，连续两次 `Give` 不会留下两个可消费事件；计数信号量可以累计到上限。两者都没有互斥锁的拥有者和优先级继承，因此不能用来保护复杂共享结构体。

## 5. 常见错误与练习

- 归还次数超过获取次数，计数会回到上限，掩盖资源管理 bug。
- 把“空闲资源计数”和“已完成事件计数”混在同一个信号量里。
- ISR 中使用 `xSemaphoreGive()` 而不是 `xSemaphoreGiveFromISR()`。

练习：设计一个深度为 4 的 SPI DMA 缓冲池，写出“申请超时后丢弃数据”和“归还缓冲区”的处理路径，并说明队列还需要保存什么信息。

---

## 本章函数参数速查
计数信号量

### `xSemaphoreCreateCounting(maximum_count, initial_count)`

- `maximum_count`：计数器允许达到的最大值。
- `initial_count`：创建后当前可获取的数量，必须不大于最大值。
- 返回值：信号量句柄；失败返回 `NULL`。

### CMSIS：`osSemaphoreNew(max_count, initial_count, attr)`

- `max_count`：最大计数。
- `initial_count`：初始计数。
- `attr`：属性指针，通常传 `NULL`。
- 返回值：句柄；失败返回 `NULL`。

### `osSemaphoreAcquire(id, timeout)` / `osSemaphoreRelease(id)`

- `id`：信号量句柄。
- `timeout`：等待毫秒数，仅 `Acquire` 使用。
- `Release` 无等待参数；释放成功会使计数加一，超过最大值会失败。



---

# 第 3 课详细版：任务通知

## 1. 它解决什么问题

任务通知是直接放在任务控制块里的 32 位通知值。它不需要额外创建队列或信号量，因此 RAM 和执行开销都较低。代价是：一个通知对象只能有一个明确的接收任务，不能像队列一样保存多条结构化消息。

典型场景是按键 EXTI、UART 接收完成、DMA 完成：ISR 只通知对应任务，任务负责消抖、解析和调用 HAL。

## 2. 原生 API：按位事件

```c
static TaskHandle_t input_task_handle;

void button_isr(uint16_t pin)
{
    BaseType_t woken = pdFALSE;
    uint32_t bit = (pin == BTN_SCENE_Pin) ? (1u << 0) : (1u << 1);
    xTaskNotifyFromISR(input_task_handle, bit, eSetBits, &woken);
    portYIELD_FROM_ISR(woken);
}

void input_task(void *arg)
{
    uint32_t flags;
    for (;;) {
        if (xTaskNotifyWait(0u, UINT32_MAX, &flags, portMAX_DELAY) == pdPASS) {
            if ((flags & (1u << 0)) != 0u) handle_scene_button();
            if ((flags & (1u << 1)) != 0u) handle_confirm_button();
        }
    }
}
```

`eSetBits` 适合多个独立事件；`eSetValueWithOverwrite` 适合“只关心最新值”；`eIncrement` 适合累计次数。选择错误会造成覆盖或丢事件。

## 3. CMSIS-RTOS2 对照

```c
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    uint32_t flags = (pin == BTN_SCENE_Pin) ? (1u << 0) : (1u << 1);
    (void)osThreadFlagsSet(input_task_id, flags);
}

void input_task_cmsis(void *arg)
{
    for (;;) {
        uint32_t flags = osThreadFlagsWait(0x3u, osFlagsWaitAny,
                                            osWaitForever);
        if ((flags & (1u << 0)) != 0u) handle_scene_button();
        if ((flags & (1u << 1)) != 0u) handle_confirm_button();
    }
}
```

CMSIS 的线程标志就是任务通知的一种包装；当前项目的 `rtos_app_button_isr()` 已经采用这个模型。

## 4. 与队列的边界

一条通知只能携带一个 32 位值；需要传递 `RtcRequest`、`UiSnapshot` 等结构体时继续使用队列。通知的接收者固定为一个任务；需要广播给多个任务时使用事件组。

## 5. 常见错误与练习

- 没有保存正确的任务句柄，通知发给了错误任务。
- 用覆盖模式传递计数，导致快速连续中断丢失次数。
- 在通知值中混用状态位和数值，导致清除逻辑不清晰。

练习：把当前按键通知路径画成“EXTI → inputTask → command_queue”，标出每个阶段允许执行的 HAL 调用。

---

## 本章函数参数速查
任务通知

### `xTaskNotifyFromISR(task, value, action, higher_priority_task_woken)`

- `task`：目标任务句柄。
- `value`：要写入、累加或按位合并的 32 位值。
- `action`：通知值处理方式：
  - `eSetBits`：按位 OR，适合多个事件标志；
  - `eIncrement`：加一，适合累计次数；
  - `eSetValueWithOverwrite`：直接覆盖旧值；
  - `eSetValueWithoutOverwrite`：只有旧通知已被取走时才写入。
- `higher_priority_task_woken`：输出参数，若唤醒了更高优先级任务则置为 `pdTRUE`。
- 返回值：通常为 `pdPASS`；使用不覆盖模式且已有通知时可能返回失败。

### `xTaskNotifyWait(bits_clear_on_entry, bits_clear_on_exit, value, ticks_to_wait)`

- `bits_clear_on_entry`：开始等待前清除通知值中的哪些位。
- `bits_clear_on_exit`：成功取出后清除哪些位。
- `value`：输出参数，保存取到的通知值。
- `ticks_to_wait`：最长等待 tick 数。
- 返回值：收到通知为 `pdTRUE`，超时为 `pdFALSE`。

### CMSIS：`osThreadFlagsSet(thread_id, flags)`

- `thread_id`：目标线程句柄。
- `flags`：要置位的 31 位线程标志；最高位由 CMSIS 保留给错误码。
- 返回值：新的标志值，出错时返回带 `osFlagsError` 的值。

### CMSIS：`osThreadFlagsWait(flags, options, timeout)`

- `flags`：要等待的位集合。
- `options`：`osFlagsWaitAny` 等待任意一位，`osFlagsWaitAll` 等待全部；可与 `osFlagsNoClear` 组合保留标志。
- `timeout`：等待 tick 数，`osWaitForever` 表示永久等待。在本工程中 1000 tick 等于 1 秒。
- 返回值：满足条件的标志；错误或超时返回带最高位的错误值。



---

# 第 4 课详细版：事件组

## 1. 事件组是什么

事件组是一个位图，每一位代表一个状态或事件。例如启动阶段需要等待 RTC 和墨水屏都初始化完成，任务可以一次等待两个位都被置位。它传递的是状态集合，不是带顺序的消息。

## 2. 原生 API：等待全部条件

```c
#define EVT_RTC_READY  (1u << 0)
#define EVT_EPD_READY  (1u << 1)
#define EVT_INPUT_READY (1u << 2)
static EventGroupHandle_t system_events;

void init_events(void)
{
    system_events = xEventGroupCreate();
    configASSERT(system_events != NULL);
}

void supervisor_task(void *arg)
{
    EventBits_t bits = xEventGroupWaitBits(
        system_events, EVT_RTC_READY | EVT_EPD_READY,
        pdFALSE, pdTRUE, pdMS_TO_TICKS(5000));
    if ((bits & (EVT_RTC_READY | EVT_EPD_READY)) ==
        (EVT_RTC_READY | EVT_EPD_READY)) {
        start_normal_work();
    } else {
        enter_degraded_mode();
    }
}
```

第四个参数 `pdTRUE` 表示必须全部满足，`pdFALSE` 表示任意一个即可；第三个参数决定成功后是否自动清除这些位。

## 3. CMSIS-RTOS2 对照

```c
static osEventFlagsId_t events;

void init_events_cmsis(void)
{
    events = osEventFlagsNew(NULL);
}

void supervisor_cmsis(void *arg)
{
    uint32_t result = osEventFlagsWait(
        events, (1u << 0) | (1u << 1),
        osFlagsWaitAll, 5000u);
    if ((result & 0x80000000u) == 0u) start_normal_work();
}
```

## 4. 当前工程联系

项目已经有 `system_events` 和 `heartbeat_events`。系统事件适合表示 `READY`、`FAULT`、`APP_INPUT` 等状态；心跳事件由各任务置位，监督任务等待所有必需位后再喂狗。心跳位必须按周期清理，否则一个任务死掉后旧位仍可能保留。

## 5. 常见错误与练习

- 把事件组当队列，误以为能保存每次发生的顺序。
- 需要全部事件却写成 `WaitAny`。
- 忘记自动清除或手动清除，导致下一轮误判。

练习：假设 `displayTask` 初始化失败，设计 `EPD_FAULT` 位，使 supervisor 进入降级模式但仍允许 `time` 命令工作。

---

## 本章函数参数速查
事件组

### `xEventGroupCreate()`

- 作用：创建事件组。
- 参数：无。
- 返回值：`EventGroupHandle_t`；失败返回 `NULL`。

### `xEventGroupSetBits(group, bits)`

- `group`：事件组句柄。
- `bits`：要置 1 的位掩码，例如 `1u << 0`。
- 返回值：设置后的事件位。
- 注意：ISR 中不能调用它；ISR 应使用 `xEventGroupSetBitsFromISR()`。

### `xEventGroupWaitBits(group, bits_to_wait_for, clear_on_exit, wait_for_all, ticks_to_wait)`

- `group`：事件组句柄。
- `bits_to_wait_for`：关心的位。
- `clear_on_exit`：满足条件后是否自动清除这些位。
- `wait_for_all`：`pdTRUE` 等待全部，`pdFALSE` 等待任意一个。
- `ticks_to_wait`：最长等待 tick 数。
- 返回值：调用结束时的事件位，可通过按位与判断是否超时。

### CMSIS：`osEventFlagsWait(id, flags, options, timeout)`

- `id`：事件标志组句柄。
- `flags`：要等待的位。
- `options`：`osFlagsWaitAny`/`osFlagsWaitAll`，以及可选的 `osFlagsNoClear`。
- `timeout`：等待 tick 数或 `osWaitForever`。
- 返回值：事件位或错误码。



---

# 第 5 课详细版：软件定时器

## 1. 先回答一个实际问题

如果每个任务都自己创建一个“每秒检查”的循环，系统会出现许多重复的延时和调度逻辑。软件定时器让 FreeRTOS 定时器任务在到期时调用回调，适合轻量、时间驱动的动作。

软件定时器回调运行在定时器任务上下文，不是中断上下文，也不是专属新任务。因此回调不能长时间阻塞。

## 2. 原生 API

```c
static TimerHandle_t refresh_timer;

static void refresh_timer_callback(TimerHandle_t timer)
{
    (void)timer;
    /* 只发送请求，真正的 SPI 刷屏由 displayTask 完成 */
    (void)xTaskNotify(display_task_handle, 1u, eSetBits);
}

void timer_init(void)
{
    refresh_timer = xTimerCreate("refresh", pdMS_TO_TICKS(1000),
                                 pdTRUE, NULL, refresh_timer_callback);
    configASSERT(refresh_timer != NULL);
    configASSERT(xTimerStart(refresh_timer, 0) == pdPASS);
}
```

单次定时器的 `auto_reload` 参数传 `pdFALSE`。修改周期可使用 `xTimerChangePeriod()`，停止使用 `xTimerStop()`。

## 3. CMSIS-RTOS2 对照

```c
static osTimerId_t refresh_timer;

static void refresh_timer_callback(void *argument)
{
    (void)argument;
    (void)osThreadFlagsSet(display_task_id, 1u);
}

void timer_init_cmsis(void)
{
    refresh_timer = osTimerNew(refresh_timer_callback,
                               osTimerPeriodic, NULL, NULL);
    osTimerStart(refresh_timer, 1000u);
}
```

## 4. 定时器和周期任务的选择

`vTaskDelayUntil()` 适合需要自己执行一整段周期工作的任务，例如 `rtcTask` 每秒读一次 DS1302；软件定时器适合许多短小的超时回调。墨水屏刷新、串口发送、DS1302 读写都不应直接放入回调。

## 5. 常见错误与练习

- 在回调中调用 `HAL_Delay()` 或等待互斥锁。
- 回调执行时间超过下一个定时器事件，拖慢所有软件定时器。
- 没检查 `xTimerCreate()` 的返回值。

练习：设计一个 5 秒单次定时器，超时后向 `displayTask` 发送“刷新超时”通知，而不是直接操作墨水屏。

---

## 本章函数参数速查
软件定时器

### `xTimerCreate(name, period, auto_reload, timer_id, callback)`

- `name`：调试用名称字符串。
- `period`：定时周期，单位 tick。
- `auto_reload`：`pdTRUE` 周期定时器，`pdFALSE` 单次定时器。
- `timer_id`：用户自定义指针，可用 `pvTimerGetTimerID()` 取回。
- `callback`：到期回调函数，原型为 `void callback(TimerHandle_t timer)`。
- 返回值：定时器句柄；失败返回 `NULL`。

### `xTimerStart(timer, ticks_to_wait)`

- `timer`：定时器句柄。
- `ticks_to_wait`：向定时器命令队列发送“启动”命令时的等待时间。
- 返回值：命令成功放入队列为 `pdPASS`。

### CMSIS：`osTimerNew(func, type, argument, attr)`

- `func`：回调函数，原型为 `void func(void *argument)`。
- `type`：`osTimerPeriodic` 或 `osTimerOnce`。
- `argument`：回调需要的用户参数。
- `attr`：属性指针，通常传 `NULL`。
- 返回值：`osTimerId_t`；失败返回 `NULL`。

### CMSIS：`osTimerStart(timer, ticks)`

- `timer`：定时器句柄。
- `ticks`：定时器周期的内核 tick 数；本工程中 1000 tick 等于 1 秒。
- 返回值：成功 `osOK`，失败返回错误状态。



---

# 第 6 课详细版：任务调度与生命周期

## 1. 任务状态

运行态表示正在 CPU 上执行；就绪态表示可以执行但暂时没拿到 CPU；阻塞态表示等待队列、信号量、通知或延时；挂起态是被明确暂停；删除态表示任务不再调度。

## 2. 周期任务：避免漂移

```c
void rtc_task(void *arg)
{
    TickType_t next = xTaskGetTickCount();
    for (;;) {
        read_rtc_once();
        vTaskDelayUntil(&next, pdMS_TO_TICKS(1000));
    }
}
```

如果使用 `vTaskDelay(1000)`，本次读 RTC 的执行时间会累加到周期中，周期逐渐漂移；`vTaskDelayUntil()` 按固定节拍计算下一次唤醒时间。

## 3. CMSIS-RTOS2 对照

```c
void rtc_task_cmsis(void *arg)
{
    uint32_t next = osKernelGetTickCount();
    for (;;) {
        read_rtc_once();
        next += 1000u;
        osDelayUntil(next);
    }
}
```

高优先级任务也必须阻塞或延时；一个永不阻塞的高优先级循环会让低优先级任务无法运行。任务优先级应按响应需求设置，而不是全部设成最高。

## 4. 挂起、恢复和删除

`vTaskSuspend()`/`vTaskResume()` 适合人工暂停，例如停止一个可选功能；正常的“等待数据”应使用队列或通知，否则容易出现恢复时机丢失。任务自删除可调用 `vTaskDelete(NULL)`，但动态任务的资源回收依赖空闲任务，静态任务的栈由调用者管理。

练习：观察项目中每个任务的优先级和等待对象，说明它们为什么不会一直占用 CPU。

---

## 本章函数参数速查
任务调度

### `xTaskGetTickCount()`

- 作用：读取当前系统 tick 计数。
- 参数：无。
- 返回值：`TickType_t` 当前 tick 值，可用于计算相对或绝对时间。

### `vTaskDelay(ticks_to_delay)`

- `ticks_to_delay`：阻塞当前任务的 tick 数。
- 返回值：无。
- 注意：它不是精确的“执行完后再等这么久”，因此周期任务容易漂移。

### `vTaskDelayUntil(previous_wake_time, time_increment)`

- `previous_wake_time`：输入/输出参数，保存上一次计划唤醒时间。
- `time_increment`：周期 tick 数。
- 返回值：无。
- 注意：第一次调用前应把 `previous_wake_time` 初始化为 `xTaskGetTickCount()`。

### CMSIS：`osDelay(ticks)` / `osDelayUntil(tick)`

- `osDelay`：阻塞当前线程指定的内核 tick 数。
- `osDelayUntil`：阻塞到指定的系统 tick 时间。
- 返回值：成功通常为 `osOK`；参数错误返回错误码。



---

# 第 7 课详细版：中断与 FreeRTOS

## 1. ISR 的职责

中断服务函数应尽量短：读取必要的硬件状态、清除中断标志、投递一个事件，然后退出。消抖、协议解析、日志格式化、慢速 HAL 操作放到任务中。

## 2. 原生 API 与立即切换

```c
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    BaseType_t woken = pdFALSE;
    uint32_t bit = (pin == BTN_SCENE_Pin) ? 1u : 2u;
    xTaskNotifyFromISR(input_task_handle, bit, eSetBits, &woken);
    portYIELD_FROM_ISR(woken);
}
```

`woken` 表示是否有更高优先级任务因本次操作变为就绪。`portYIELD_FROM_ISR()` 允许 ISR 返回前立即切换，减少响应延迟。

## 3. 中断优先级限制

在 Cortex-M 上，数值越小优先级越高。只有优先级不高于（数值不小于）`configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY` 的中断，才能调用 FreeRTOS 的 ISR 安全 API。你的配置中该值为 5，因此优先级 0～4 的中断不能调用这些 API。

CMSIS 的 `osThreadFlagsSet()`、`osMessageQueuePut()` 是否可在 ISR 使用，要以当前 CMSIS-RTOS2 适配层和 API 文档为准；不确定时从 ISR 调用原生 `FromISR` API。

练习：检查按键 EXTI 的 NVIC 优先级，确认它满足配置，再画出“ISR 设置标志、inputTask 消抖、command_queue 传递命令”的链路。

---

## 本章函数参数速查
中断安全 API

### `portYIELD_FROM_ISR(higher_priority_task_woken)`

- 参数：由 `...FromISR` API 设置的布尔变量。
- 作用：如果 ISR 唤醒了更高优先级任务，请求在退出中断后立即切换到它。
- 返回值：无。

### `xSemaphoreGiveFromISR(semaphore, higher_priority_task_woken)`

- `semaphore`：要释放的二进制/计数信号量句柄。
- `higher_priority_task_woken`：输出参数。
- 返回值：成功为 `pdPASS`。
- 注意：互斥锁没有对应的 ISR 获取/释放接口。



---

# 第 8 课详细版：内存与稳定性

## 1. 任务栈高水位

```c
UBaseType_t free_words = uxTaskGetStackHighWaterMark(task_handle);
size_t heap_now = xPortGetFreeHeapSize();
size_t heap_min = xPortGetMinimumEverFreeHeapSize();
```

高水位值是历史最小剩余栈空间，单位通常是 `StackType_t` 个数，不是字节。应在最深调用路径、日志 `printf`、异常处理都运行过后观察它。不要把它误认为“当前已经使用的栈”。

## 2. 静态和动态分配

静态任务需要 `StaticTask_t` 控制块和栈数组，生命周期明确、不会产生堆碎片；动态任务使用 `xTaskCreate()`，灵活但必须检查返回值。你的项目已经为任务、队列和事件组准备静态存储，适合资源受限的 STM32F103。

## 3. 钩子和队列容量

`vApplicationStackOverflowHook()` 用于处理栈溢出，`vApplicationMallocFailedHook()` 用于处理堆分配失败。进入钩子后应停止正常调度并保留故障证据。队列容量应按峰值估计，队列满时明确采用阻塞、丢弃最新、丢弃最旧或统计错误的策略。

当前项目的 `stats` 命令会输出堆余量、最小堆余量、任务栈高水位和队列峰值，建议把它作为每次改动后的回归检查。

练习：给每个任务记录高水位最小值，连续触发 `scene`、`refresh`、`stats` 和串口日志后比较哪个任务最接近栈边界。

---

## 本章函数参数速查
内存和诊断

### `uxTaskGetStackHighWaterMark(task)`

- `task`：要查询的任务句柄；传 `NULL` 表示当前任务。
- 返回值：历史最小剩余栈空间，单位是栈字（通常不是字节）。数值越小越危险。

### `xPortGetFreeHeapSize()`

- 参数：无。
- 返回值：当前尚未使用的 FreeRTOS heap 字节数。

### `xPortGetMinimumEverFreeHeapSize()`

- 参数：无。
- 返回值：系统启动以来堆剩余空间的历史最低值，用于判断峰值内存压力。

所有诊断值都应在真实压力场景下观察，例如连续刷新墨水屏、发送日志、触发按键和执行 `stats`，不能只在空闲启动阶段测量。


---

# 第 9 课详细版：实战选型与单一所有者

## 1. 先分类，再选工具

| 问题 | 推荐机制 | 原因 |
|---|---|---|
| 传递 `RtcRequest`、`UiSnapshot` | 队列 | 保存有顺序的结构化副本 |
| 唤醒一个任务一次 | 二进制信号量/任务通知 | 不需要保存复杂数据 |
| 统计空闲缓冲区或累计事件 | 计数信号量 | 内部有计数 |
| 等待多个初始化状态 | 事件组 | 用位图表达组合条件 |
| 保护短时间共享 UART | 互斥锁 | 有拥有者和优先级继承 |
| 管理复杂外设 | 单一所有者任务 + 队列 | 避免多任务共享状态和锁顺序 |

## 2. 墨水屏项目的应用

`appTask` 只修改 `AppState`，然后发送不可变的 `UiSnapshot`；`displayTask` 独占 SPI、BUSY 和刷新策略。`rtcTask` 独占 DS1302，其他任务把写入请求放入 `rtc_request_queue`。这种设计减少了互斥锁数量，也避免“任务 A 持有 SPI 锁等待 RTC、任务 B 持有 RTC 锁等待 SPI”的死锁。

## 3. 设计检查清单

1. 数据是消息、事件还是共享资源？
2. 接收者是一个还是多个？
3. 操作会不会阻塞或耗时？
4. 队列满、超时、外设失败时如何处理？
5. 能否让一个任务独占外设，其他任务只发请求？

最终目标不是使用更多同步对象，而是让数据所有权、阻塞点和错误路径都能被清楚说明。建议你在每个新模块开始编码前，先画出任务、ISR、队列和外设的所有权图。

---

---

## 学习建议

先在电脑上理解 API 的阻塞、所有权和返回值，再回到 STM32 工程中观察任务、队列、事件和中断的实际调用链。每次只改一个同步对象，并通过 stats、串口日志和示波器/逻辑分析仪验证行为。
