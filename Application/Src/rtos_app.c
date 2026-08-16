/**
 * @file    rtos_app.c
 * @brief   FreeRTOS 应用层:定义全部系统任务(启动、应用、RTC、显示、
 *          按键输入、日志、看门狗监控),通过消息队列与事件标志组
 *          完成任务间通信。所有任务与队列均使用静态内存分配,
 *          避免在嵌入式环境中动态申请堆内存带来的不确定性。
 */
#include "rtos_app.h"

#include "EPAPER.h"
#include "FreeRTOS.h"
#include "app_time.h"
#include "command_parser.h"
#include "ds1302.h"
#include "iwdg.h"
#include "main.h"
#include "myfreertos.h"
#include "myusart.h"
#include "refresh_policy.h"
#include "task.h"
#include "usart.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---------------------------- 队列深度定义 ---------------------------- */
#define COMMAND_QUEUE_DEPTH 16u   /* 命令队列:接收按键/语音/串口命令 */
#define RTC_QUEUE_DEPTH 4u        /* RTC 时间样本队列与请求队列 */
#define UI_QUEUE_DEPTH 3u         /* 界面快照队列:应用任务 → 显示任务 */
#define LOG_QUEUE_DEPTH 8u        /* 日志队列:各任务 → 日志任务 */
#define LOG_LINE_LENGTH 96u       /* 单条日志最大长度 */

/* ------------------ 看门狗"心跳"事件位(各任务周期上报) ------------------ */
#define HEARTBEAT_APP      (1u << 0)   /* 应用任务存活 */
#define HEARTBEAT_RTC      (1u << 1)   /* RTC 任务存活 */
#define HEARTBEAT_DISPLAY  (1u << 2)   /* 显示任务存活 */
#define HEARTBEAT_INPUT    (1u << 3)   /* 输入任务存活 */
#define HEARTBEAT_LOGGER   (1u << 4)   /* 日志任务存活 */
/* 看门狗刷新要求全部心跳位同时置位 */
#define HEARTBEAT_REQUIRED (HEARTBEAT_APP | HEARTBEAT_RTC | HEARTBEAT_DISPLAY | HEARTBEAT_INPUT | HEARTBEAT_LOGGER)

/* 日志消息(固定长度,便于队列元素大小恒定) */
typedef struct {
    char text[LOG_LINE_LENGTH];
} LogMessage;

/* RTC 任务收到的请求类型 */
typedef enum {
    RTC_REQ_SET_TIME = 0,   /* 写时间到 DS1302 */
    RTC_REQ_SAVE_COUNTERS   /* 将刷新计数保存到 DS1302 RAM */
} RtcRequestType;

/* RTC 任务请求载荷 */
typedef struct {
    RtcRequestType type;
    RtcTime time;           /* RTC_REQ_SET_TIME 时携带的目标时间 */
    uint32_t partial_count; /* RTC_REQ_SAVE_COUNTERS 时携带的局部刷新次数 */
    uint32_t full_count;    /* RTC_REQ_SAVE_COUNTERS 时携带的全屏刷新次数 */
} RtcRequest;

/* 掉电保存区结构(存放在 DS1302 内置 RAM 中) */
typedef struct {
    uint32_t magic;         /* 校验魔数,判断保存区是否有效 */
    uint32_t partial_count; /* 累计局部刷新次数 */
    uint32_t full_count;    /* 累计全屏刷新次数 */
    uint8_t crc;            /* 前 12 字节的 CRC8 校验 */
} __attribute__((packed)) RefreshStore;

/* 保存区魔数 "EPD2" */
#define REFRESH_STORE_MAGIC 0x45504432u

/* ---------------------------- 静态对象声明 ---------------------------- */
static osMessageQueueId_t command_queue;      /* 命令队列句柄 */
static osMessageQueueId_t rtc_sample_queue;   /* RTC 时间样本队列(RTC→应用) */
static osMessageQueueId_t rtc_request_queue;  /* RTC 请求队列(应用/显示→RTC) */
static osMessageQueueId_t ui_queue;           /* 界面快照队列(应用→显示) */
static osMessageQueueId_t log_queue;          /* 日志队列(各任务→日志) */
static osEventFlagsId_t system_events;        /* 系统事件标志组 */
static osEventFlagsId_t heartbeat_events;     /* 看门狗心跳事件标志组 */
static osThreadId_t input_task_id;            /* 输入任务 ID(供按键中断使用) */
static osThreadId_t app_task_id, rtc_task_id, display_task_id, logger_task_id, supervisor_task_id;
/* 队列水位峰值统计(供 APP_CMD_STATS 命令查询) */
static volatile uint32_t command_queue_peak, ui_queue_peak, log_queue_peak;

/* 队列与事件标志组的静态控制块与存储区(不依赖堆) */
static StaticQueue_t command_queue_cb, rtc_sample_queue_cb, rtc_request_queue_cb, ui_queue_cb, log_queue_cb;
static uint8_t command_queue_mem[COMMAND_QUEUE_DEPTH * sizeof(AppCommand)];
static uint8_t rtc_sample_queue_mem[RTC_QUEUE_DEPTH * sizeof(RtcTime)];
static uint8_t rtc_request_queue_mem[RTC_QUEUE_DEPTH * sizeof(RtcRequest)];
static uint8_t ui_queue_mem[UI_QUEUE_DEPTH * sizeof(UiSnapshot)];
static uint8_t log_queue_mem[LOG_QUEUE_DEPTH * sizeof(LogMessage)];
static StaticEventGroup_t system_events_cb, heartbeat_events_cb;

/* 宏:声明一个静态任务的控制块与栈(栈以 32 位字为单位) */
#define DECLARE_TASK_STORAGE(name, words) \
    static StaticTask_t name##_cb; \
    static uint32_t name##_stack[(words)]

/* 各任务栈大小(字)。注意:显示任务栈最大,因为其调用较深的绘图代码 */
DECLARE_TASK_STORAGE(bootstrap, 192);
DECLARE_TASK_STORAGE(app, 224);
DECLARE_TASK_STORAGE(rtc, 128);
DECLARE_TASK_STORAGE(display, 256);
DECLARE_TASK_STORAGE(input, 96);
DECLARE_TASK_STORAGE(logger, 128);
DECLARE_TASK_STORAGE(supervisor, 128);

/* 上电时从 DS1302 RAM 恢复的刷新计数与初始时间 */
static uint32_t initial_partial_count;
static uint32_t initial_full_count;
static RtcTime boot_time;

/**
 * @brief  CRC8 校验(多项式 0x07),用于掉电保存区完整性校验
 * @param  data:   待校验数据
 * @param  length: 数据长度
 * @return 8 位校验值
 */
static uint8_t crc8(const uint8_t *data, size_t length)
{
    uint8_t crc = 0u;
    for (size_t i = 0u; i < length; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0u; bit < 8u; ++bit) {
            crc = (crc & 0x80u) != 0u
                ? (uint8_t)((uint8_t)(crc << 1u) ^ 0x07u)
                : (uint8_t)(crc << 1u);
        }
    }
    return crc;
}

/**
 * @brief  从 DS1302 内置 RAM 读取上次保存的刷新计数
 * @note   校验魔数与 CRC,通过才使用;否则保持默认 0
 */
static void load_refresh_store(void)
{
    RefreshStore store = {0};
    if (ds1302_ram_read(0u, (uint8_t *)&store, sizeof store) == DRIVER_OK &&
        store.magic == REFRESH_STORE_MAGIC &&
        store.crc == crc8((const uint8_t *)&store, sizeof store - 1u)) {
        initial_partial_count = store.partial_count;
        initial_full_count = store.full_count;
    }
}

/**
 * @brief  将当前刷新计数写入 DS1302 内置 RAM(掉电不丢失)
 * @param  partial: 局部刷新次数
 * @param  full:    全屏刷新次数
 */
static void save_refresh_store(uint32_t partial, uint32_t full)
{
    RefreshStore store = {
        .magic = REFRESH_STORE_MAGIC,
        .partial_count = partial,
        .full_count = full,
        .crc = 0u
    };
    store.crc = crc8((const uint8_t *)&store, sizeof store - 1u);
    (void)ds1302_ram_write(0u, (const uint8_t *)&store, sizeof store);
}

/**
 * @brief  格式化日志并投递到日志队列(供各任务调用)
 * @param  format: printf 风格格式串
 * @note   队列满时静默丢弃;日志由 logger_task 通过串口 1 输出
 */
void app_log(const char *format, ...)
{
    if (log_queue == NULL || format == NULL) return;
    LogMessage message = {{0}};
    va_list args;
    va_start(args, format);
    (void)vsnprintf(message.text, sizeof message.text, format, args);
    va_end(args);
    if (osMessageQueuePut(log_queue, &message, 0u, 0u) == osOK) {
        const uint32_t count = osMessageQueueGetCount(log_queue);
        if (count > log_queue_peak) log_queue_peak = count;
    }
}

/**
 * @brief  向命令队列投递一条命令并唤醒应用任务(任务上下文)
 * @param  command: 待执行的命令
 * @return true 投递成功;队列满或命令为 APP_CMD_NONE 时返回 false
 */
bool rtos_app_post_command(AppCommand command)
{
    if (command == APP_CMD_NONE || command_queue == NULL) return false;
    if (osMessageQueuePut(command_queue, &command, 0u, 0u) != osOK) return false;
    const uint32_t count = osMessageQueueGetCount(command_queue);
    if (count > command_queue_peak) command_queue_peak = count;
    (void)osEventFlagsSet(system_events, SYS_EVT_APP_INPUT);
    return true;
}

/**
 * @brief  向命令队列投递命令(中断上下文版本)
 * @param  command: 待执行的命令
 * @return true 投递成功
 * @note   由串口接收回调调用;osMessageQueuePut 本身即中断安全接口
 */
bool rtos_app_post_command_isr(AppCommand command)
{
    return rtos_app_post_command(command);
}

/**
 * @brief  按键外部中断回调:根据引脚号置位对应线程标志,唤醒输入任务
 * @param  gpio_pin: 触发中断的引脚(BTN_SCENE / BTN_CONFIRM / BTN_REFRESH)
 * @note   中断中只做"置标志",消抖与读取在输入任务中完成
 */
void rtos_app_button_isr(uint16_t gpio_pin)
{
    uint32_t flag = 0u;
    if (gpio_pin == BTN_SCENE_Pin) flag = 1u << 0;
    else if (gpio_pin == BTN_CONFIRM_Pin) flag = 1u << 1;
    else if (gpio_pin == BTN_REFRESH_Pin) flag = 1u << 2;
    if (flag != 0u && input_task_id != NULL) (void)osThreadFlagsSet(input_task_id, flag);
}

/**
 * @brief  HAL 外部中断统一回调(被 EXTI15_10_IRQHandler 调用)
 * @param  GPIO_Pin: 触发中断的引脚
 */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    rtos_app_button_isr(GPIO_Pin);
}

/**
 * @brief  将应用状态打包为界面快照并投递到显示队列
 * @param  state:      当前应用状态
 * @param  force_full: true 表示本次需要全屏刷新(切场景/手动刷新)
 * @note   队列满时丢弃最旧的快照再投递,保证显示的是最新状态
 */
static void publish_ui(const AppState *state, bool force_full)
{
    UiSnapshot snapshot = {
        .now = state->now,
        .relationship_start = state->relationship_start,
        .hotpot_last = state->hotpot_last,
        .scene = state->scene,
        .fault_flags = state->fault_flags,
        .force_full_refresh = force_full
    };
    memcpy(snapshot.event_dates, state->event_dates, sizeof snapshot.event_dates);
    if (osMessageQueuePut(ui_queue, &snapshot, 0u, 0u) != osOK) {
        /* 队列满:先取出一条旧快照,再写入最新快照 */
        UiSnapshot discarded;
        (void)osMessageQueueGet(ui_queue, &discarded, NULL, 0u);
        (void)osMessageQueuePut(ui_queue, &snapshot, 0u, 0u);
    }
    const uint32_t count = osMessageQueueGetCount(ui_queue);
    if (count > ui_queue_peak) ui_queue_peak = count;
}

/**
 * @brief  判断命令是否为时间调整类命令
 * @param  command: 命令
 * @return 属于 APP_CMD_TIME_YEAR_INC ~ APP_CMD_TIME_MINUTE_DEC 区间返回 true
 */
static bool command_changes_time(AppCommand command)
{
    return command >= APP_CMD_TIME_YEAR_INC && command <= APP_CMD_TIME_MINUTE_DEC;
}

/**
 * @brief  执行一条命令,更新应用状态
 * @param  state:   应用状态指针(原地更新)
 * @param  command: 待执行命令
 * @note   大部分命令执行后触发一次界面刷新;查询类命令只输出日志,
 *         APP_CMD_REBOOT 直接复位芯片
 */
static void apply_command(AppState *state, AppCommand command)
{
    bool refresh = true;
    /* 打卡类:记录事件发生时间 */
    if (command == APP_CMD_RECORD_DIARY) state->event_dates[0] = state->now;
    else if (command == APP_CMD_RECORD_READING) state->event_dates[1] = state->now;
    else if (command == APP_CMD_RECORD_WATER_JAR) state->event_dates[2] = state->now;
    else if (command == APP_CMD_RECORD_WATER_FLOWER) state->event_dates[3] = state->now;
    else if (command == APP_CMD_RECORD_HOTPOT) state->hotpot_last = state->now;
    /* 场景切换:1~4 循环 */
    else if (command == APP_CMD_SCENE_NEXT) state->scene = (uint8_t)((state->scene % 4u) + 1u);
    /* 时间调整:先本地调整,再异步写回 DS1302 */
    else if (command_changes_time(command)) {
        RtcTime adjusted = state->now;
        if (app_time_adjust(command, &adjusted)) {
            RtcRequest request = {.type = RTC_REQ_SET_TIME, .time = adjusted};
            (void)osMessageQueuePut(rtc_request_queue, &request, 0u, 0u);
            state->now = adjusted;
        }
    /* 查询类:输出系统信息,不刷新屏幕 */
    } else if (command == APP_CMD_STATS) {
        app_log("heap_free=%lu min_heap=%lu queues=%lu/%u,%lu/%u,%lu/%u\r\n",
                (unsigned long)xPortGetFreeHeapSize(),
                (unsigned long)xPortGetMinimumEverFreeHeapSize(),
                (unsigned long)command_queue_peak, COMMAND_QUEUE_DEPTH,
                (unsigned long)ui_queue_peak, UI_QUEUE_DEPTH,
                (unsigned long)log_queue_peak, LOG_QUEUE_DEPTH);
        app_log("stack_words app=%lu rtc=%lu display=%lu input=%lu logger=%lu supervisor=%lu\r\n",
                (unsigned long)uxTaskGetStackHighWaterMark((TaskHandle_t)app_task_id),
                (unsigned long)uxTaskGetStackHighWaterMark((TaskHandle_t)rtc_task_id),
                (unsigned long)uxTaskGetStackHighWaterMark((TaskHandle_t)display_task_id),
                (unsigned long)uxTaskGetStackHighWaterMark((TaskHandle_t)input_task_id),
                (unsigned long)uxTaskGetStackHighWaterMark((TaskHandle_t)logger_task_id),
                (unsigned long)uxTaskGetStackHighWaterMark((TaskHandle_t)supervisor_task_id));
        refresh = false;
    } else if (command == APP_CMD_TIME) {
        app_log("time=%04u-%02u-%02u %02u:%02u:%02u week=%u valid=%u\r\n",
                state->now.year, state->now.month, state->now.day, state->now.hour,
                state->now.minute, state->now.second, state->now.weekday, state->rtc_valid);
        refresh = false;
    } else if (command == APP_CMD_FAULT) {
        app_log("fault_flags=0x%08lx events=0x%08lx\r\n",
                (unsigned long)state->fault_flags,
                (unsigned long)osEventFlagsGet(system_events));
        refresh = false;
    } else if (command == APP_CMD_REBOOT) {
        NVIC_SystemReset();
    } else if (command != APP_CMD_REFRESH) {
        /* 未知命令:不刷新 */
        refresh = false;
    }
    if (refresh) publish_ui(state, command == APP_CMD_SCENE_NEXT || command == APP_CMD_REFRESH);
}

/**
 * @brief  启动任务:完成上电初始化后自我销毁
 * @param  argument: 未使用
 * @note   流程:启动串口接收 → 读取 DS1302 时间(RTC 故障时用编译时间
 *         兜底并置故障标志)→ 恢复刷新计数 → 初始化旧版全局状态 →
 *         首次绘制画面 → 置 SYS_EVT_READY 后退出
 */
static void bootstrap_task(void *argument)
{
    (void)argument;
    myusart_start();
    RtcTime initial = {0};
    DriverStatus rtc_status = ds1302_read_checked(&initial);
    if (rtc_status != DRIVER_OK) {
        /* RTC 读失败:以编译时间初始化 DS1302,并标记 RTC 故障 */
        if (app_time_from_compile_strings(__DATE__, __TIME__, &initial)) {
            (void)ds1302_write_checked(&initial);
        }
        (void)osEventFlagsSet(system_events, SYS_EVT_RTC_FAULT | SYS_EVT_DEGRADED);
    }
    load_refresh_store();
    boot_time = initial;

    /* 同步到旧版全局时间结构(供旧绘图代码使用) */
    Time_now = (TIMEData){initial.year, initial.month, initial.day, initial.hour,
                          initial.minute, initial.second, initial.weekday};
    Time_haidilao = Time_now;
    for (uint8_t i = 0u; i < 4u; ++i) 
        event_power[i] = Time_now;
    update_time();
    init_show();
    if (!Epaper_LastOperationOk()) {
        (void)osEventFlagsSet(system_events, SYS_EVT_EPD_FAULT | SYS_EVT_DEGRADED);
    }
    (void)osEventFlagsSet(system_events, SYS_EVT_READY);
    app_log("boot complete, reset_flags=0x%08lx\r\n", (unsigned long)RCC->CSR);
    __HAL_RCC_CLEAR_RESET_FLAGS();
    osThreadExit();
}

/**
 * @brief  应用任务:维护应用状态并执行命令(系统核心状态机)
 * @param  argument: 未使用
 * @note   每 1 秒醒来一次:消费 RTC 样本更新当前时间;分钟变化时
 *         发布界面快照;处理命令队列中的全部待执行命令
 */
static void app_task(void *argument)
{
    (void)argument;
    /* 等待启动任务完成初始化 */
    (void)osEventFlagsWait(system_events, SYS_EVT_READY, osFlagsWaitAny | osFlagsNoClear, osWaitForever);
    AppState state = {
        .relationship_start = {2019, 3, 8, 18, 0, 0, 5},
        .scene = 1u
    };
    RtcTime sample;
    state.now = boot_time;
    state.hotpot_last = state.now;
    for (uint8_t i = 0u; i < 4u; ++i) 
        state.event_dates[i] = state.now;
    /* 上电先强制全屏刷新一次 */
    publish_ui(&state, true);

    uint8_t last_minute = UINT8_MAX;
    for (;;) {
        /* 等待输入事件或 RTC 样本;最多阻塞 1 秒,保证分钟检测周期 */
        (void)osEventFlagsWait(system_events, SYS_EVT_APP_INPUT | SYS_EVT_RTC_INPUT,
                               osFlagsWaitAny, 1000u);
        /* 消费全部 RTC 时间样本,取最新 */
        while (osMessageQueueGet(rtc_sample_queue, &sample, NULL, 0u) == osOK) {
            state.now = sample;
            state.rtc_valid = true;
        }
        /* 分钟变化时更新一次显示(每秒轮询,每分钟至多刷新一次) */
        if (state.now.minute != last_minute) {
            last_minute = state.now.minute;
            publish_ui(&state, false);
        }
        /* 汇总当前故障标志供界面/日志使用 */
        state.fault_flags = osEventFlagsGet(system_events) &
                            (SYS_EVT_RTC_FAULT | SYS_EVT_EPD_FAULT | SYS_EVT_DEGRADED);
        /* 消费全部待执行命令 */
        AppCommand command;
        while (osMessageQueueGet(command_queue, &command, NULL, 0u) == osOK) {
            apply_command(&state, command);
        }
        (void)osEventFlagsSet(heartbeat_events, HEARTBEAT_APP);
    }
}

/**
 * @brief  RTC 任务:周期性读取 DS1302 时间并处理写入请求
 * @param  argument: 未使用
 * @note   每 1 秒:先处理 rtc_request_queue 中的写时间/保存计数请求,
 *         再读取一次当前时间投递给应用任务;读取失败置 RTC 故障标志
 */
static void rtc_task(void *argument)
{
    (void)argument;
    (void)osEventFlagsWait(system_events, SYS_EVT_READY, osFlagsWaitAny | osFlagsNoClear, osWaitForever);
    uint32_t next = osKernelGetTickCount();
    for (;;) {
        /* 处理请求队列(写时间 / 保存刷新计数) */
        RtcRequest request;
        while (osMessageQueueGet(rtc_request_queue, &request, NULL, 0u) == osOK) {
            if (request.type == RTC_REQ_SET_TIME) (void)ds1302_write_checked(&request.time);
            else save_refresh_store(request.partial_count, request.full_count);
        }
        /* 读取当前时间并投递 */
        RtcTime sample;
        if (ds1302_read_checked(&sample) == DRIVER_OK) {
            (void)osMessageQueuePut(rtc_sample_queue, &sample, 0u, 0u);
            (void)osEventFlagsSet(system_events, SYS_EVT_RTC_INPUT);
        } else {
            (void)osEventFlagsSet(system_events, SYS_EVT_RTC_FAULT | SYS_EVT_DEGRADED);
        }
        (void)osEventFlagsSet(heartbeat_events, HEARTBEAT_RTC);
        /* 精确 1 秒周期(osDelayUntil 不受任务执行时间抖动影响) */
        next += 1000u;
        (void)osDelayUntil(next);
    }
}

/**
 * @brief  将界面快照同步到旧版全局时间结构,供旧绘图代码渲染
 * @param  snapshot: 界面快照
 */
static void copy_snapshot_to_legacy(const UiSnapshot *snapshot)
{
    ui_set_active_scene(snapshot->scene);
    Time_now = (TIMEData){snapshot->now.year, snapshot->now.month, snapshot->now.day,
                          snapshot->now.hour, snapshot->now.minute, snapshot->now.second,
                          snapshot->now.weekday};
    Time_start = (TIMEData){snapshot->relationship_start.year, snapshot->relationship_start.month,
                            snapshot->relationship_start.day, snapshot->relationship_start.hour,
                            snapshot->relationship_start.minute, snapshot->relationship_start.second,
                            snapshot->relationship_start.weekday};
    Time_haidilao = (TIMEData){snapshot->hotpot_last.year, snapshot->hotpot_last.month,
                               snapshot->hotpot_last.day, snapshot->hotpot_last.hour,
                               snapshot->hotpot_last.minute, snapshot->hotpot_last.second,
                               snapshot->hotpot_last.weekday};
    for (uint8_t i = 0u; i < 4u; ++i) {
        event_power[i] = (TIMEData){snapshot->event_dates[i].year, snapshot->event_dates[i].month,
                                    snapshot->event_dates[i].day, snapshot->event_dates[i].hour,
                                    snapshot->event_dates[i].minute, snapshot->event_dates[i].second,
                                    snapshot->event_dates[i].weekday};
    }
    update_time();
}

/**
 * @brief  显示任务:消费界面快照,按刷新策略执行屏幕刷新
 * @param  argument: 未使用
 * @note   每次取最新快照;由 refresh_policy 决定全屏/局部/不刷新;
 *         刷新成功后更新计数并异步保存到 DS1302 RAM;
 *         刷新失败(EPD 通信异常)置故障标志
 */
static void display_task(void *argument)
{
    (void)argument;
    (void)osEventFlagsWait(system_events, SYS_EVT_READY, osFlagsWaitAny | osFlagsNoClear, osWaitForever);
    RefreshPolicy policy;
    refresh_policy_init(&policy, initial_partial_count, initial_full_count);
    UiSnapshot snapshot;
    for (;;) {
        /* 等待快照;超时(1 秒)时仅上报心跳 */
        if (osMessageQueueGet(ui_queue, &snapshot, NULL, 1000u) == osOK) {
            /* 丢弃队列中积压的旧快照,只保留最新一帧 */
            UiSnapshot newer;
            while (osMessageQueueGet(ui_queue, &newer, NULL, 0u) == osOK) snapshot = newer;
            const RefreshDecision decision = refresh_policy_decide(
                &policy, &snapshot.now, snapshot.force_full_refresh, snapshot.force_full_refresh);
            if (decision != REFRESH_NONE) {
                copy_snapshot_to_legacy(&snapshot);
                if (decision == REFRESH_FULL) init_show();
                else update_show();
                if (Epaper_LastOperationOk()) {
                    /* 记录本次刷新,并检查是否达到寿命告警/降级阈值 */
                    const uint32_t previous_total = refresh_policy_total(&policy);
                    refresh_policy_record(&policy, decision, &snapshot.now);
                    if (previous_total < 800000u && refresh_policy_warning(&policy))
                        app_log("warning: epaper refresh count reached 800000\r\n");
                    if (previous_total < 900000u && refresh_policy_degraded(&policy))
                        app_log("warning: epaper switched to 5-minute schedule\r\n");
                    /* 异步保存计数到 DS1302 RAM(掉电不丢失) */
                    RtcRequest save = {.type = RTC_REQ_SAVE_COUNTERS,
                                       .partial_count = policy.partial_count,
                                       .full_count = policy.full_count};
                    (void)osMessageQueuePut(rtc_request_queue, &save, 0u, 0u);
                } else {
                    (void)osEventFlagsSet(system_events, SYS_EVT_EPD_FAULT | SYS_EVT_DEGRADED);
                }
            }
        }
        (void)osEventFlagsSet(heartbeat_events, HEARTBEAT_DISPLAY);
    }
}

/**
 * @brief  输入任务:处理三个按键(消抖后转换为命令)
 * @param  argument: 未使用
 * @note   按键中断只负责置线程标志;本任务延迟 30ms 消抖,
 *         再确认按键仍为按下状态后才投递对应命令
 */
static void input_task(void *argument)
{
    (void)argument;
    for (;;) {
        const uint32_t flags = osThreadFlagsWait(0x7u, osFlagsWaitAny, 1000u);
        if ((flags & osFlagsError) == 0u) {
            (void)osDelay(30u); /* 消抖 */
            if ((flags & (1u << 0)) && HAL_GPIO_ReadPin(BTN_SCENE_GPIO_Port, BTN_SCENE_Pin) == GPIO_PIN_RESET)
                (void)rtos_app_post_command(APP_CMD_SCENE_NEXT);
            if ((flags & (1u << 1)) && HAL_GPIO_ReadPin(BTN_CONFIRM_GPIO_Port, BTN_CONFIRM_Pin) == GPIO_PIN_RESET)
                (void)rtos_app_post_command(APP_CMD_RECORD_DIARY);
            if ((flags & (1u << 2)) && HAL_GPIO_ReadPin(BTN_REFRESH_GPIO_Port, BTN_REFRESH_Pin) == GPIO_PIN_RESET)
                (void)rtos_app_post_command(APP_CMD_REFRESH);
        }
        (void)osEventFlagsSet(heartbeat_events, HEARTBEAT_INPUT);
    }
}

/**
 * @brief  日志任务:从日志队列取消息并通过串口 1 输出
 * @param  argument: 未使用
 */
static void logger_task(void *argument)
{
    (void)argument;
    LogMessage message;
    for (;;) {
        if (osMessageQueueGet(log_queue, &message, NULL, 1000u) == osOK) {
            (void)HAL_UART_Transmit(&huart1, (uint8_t *)message.text,
                                   (uint16_t)strnlen(message.text, sizeof message.text), 100u);
        }
        (void)osEventFlagsSet(heartbeat_events, HEARTBEAT_LOGGER);
    }
}

/**
 * @brief  监控任务:汇总各任务心跳,喂独立看门狗(IWDG)
 * @param  argument: 未使用
 * @note   每 2.5 秒检查一次;仅当全部 5 个任务心跳位齐全时刷新 IWDG,
 *         否则让看门狗超时复位,避免单个任务卡死导致系统静默失效
 */
static void supervisor_task(void *argument)
{
    (void)argument;
    (void)osEventFlagsWait(system_events, SYS_EVT_READY, osFlagsWaitAny | osFlagsNoClear, osWaitForever);
    const bool watchdog_ready = (MX_IWDG_Init() == HAL_OK);
    for (;;) {
        const uint32_t health = osEventFlagsWait(heartbeat_events, HEARTBEAT_REQUIRED,
                                                 osFlagsWaitAll, 2500u);
        if (watchdog_ready && (health & HEARTBEAT_REQUIRED) == HEARTBEAT_REQUIRED) {
            (void)HAL_IWDG_Refresh(&hiwdg);
        }
    }
}

/**
 * @brief  创建静态内存分配的 FreeRTOS 任务
 * @param  name:       任务名(调试用)
 * @param  function:   任务入口函数
 * @param  priority:   任务优先级
 * @param  cb:         任务控制块静态存储
 * @param  stack:      任务栈静态存储
 * @param  stack_size: 栈大小(字节)
 * @return 任务句柄;创建失败返回 NULL
 */
static osThreadId_t create_static_task(const char *name, osThreadFunc_t function,
                                       osPriority_t priority, StaticTask_t *cb,
                                       uint32_t *stack, size_t stack_size)
{
    const osThreadAttr_t attr = {
        .name = name, .cb_mem = cb, .cb_size = sizeof *cb,
        .stack_mem = stack, .stack_size = stack_size, .priority = priority
    };
    return osThreadNew(function, NULL, &attr);
}

/**
 * @brief  初始化全部静态队列/事件标志组并创建所有系统任务
 * @note   由 MX_FREERTOS_Init() 在调度器启动前调用;
 *         任一对象创建失败都会进入 Error_Handler
 */
void rtos_app_init(void)
{
    /* 队列与事件标志组的静态属性(使用预先分配的存储,不占用堆) */
    const osMessageQueueAttr_t command_attr = {.name="commands", .cb_mem=&command_queue_cb, .cb_size=sizeof command_queue_cb, .mq_mem=command_queue_mem, .mq_size=sizeof command_queue_mem};
    const osMessageQueueAttr_t sample_attr = {.name="rtc_samples", .cb_mem=&rtc_sample_queue_cb, .cb_size=sizeof rtc_sample_queue_cb, .mq_mem=rtc_sample_queue_mem, .mq_size=sizeof rtc_sample_queue_mem};
    const osMessageQueueAttr_t request_attr = {.name="rtc_requests", .cb_mem=&rtc_request_queue_cb, .cb_size=sizeof rtc_request_queue_cb, .mq_mem=rtc_request_queue_mem, .mq_size=sizeof rtc_request_queue_mem};
    const osMessageQueueAttr_t ui_attr = {.name="ui", .cb_mem=&ui_queue_cb, .cb_size=sizeof ui_queue_cb, .mq_mem=ui_queue_mem, .mq_size=sizeof ui_queue_mem};
    const osMessageQueueAttr_t log_attr = {.name="logs", .cb_mem=&log_queue_cb, .cb_size=sizeof log_queue_cb, .mq_mem=log_queue_mem, .mq_size=sizeof log_queue_mem};
    const osEventFlagsAttr_t system_attr = {.name="system", .cb_mem=&system_events_cb, .cb_size=sizeof system_events_cb};
    const osEventFlagsAttr_t heartbeat_attr = {.name="heartbeat", .cb_mem=&heartbeat_events_cb, .cb_size=sizeof heartbeat_events_cb};

    command_queue = osMessageQueueNew(COMMAND_QUEUE_DEPTH, sizeof(AppCommand), &command_attr);
    rtc_sample_queue = osMessageQueueNew(RTC_QUEUE_DEPTH, sizeof(RtcTime), &sample_attr);
    rtc_request_queue = osMessageQueueNew(RTC_QUEUE_DEPTH, sizeof(RtcRequest), &request_attr);
    ui_queue = osMessageQueueNew(UI_QUEUE_DEPTH, sizeof(UiSnapshot), &ui_attr);
    log_queue = osMessageQueueNew(LOG_QUEUE_DEPTH, sizeof(LogMessage), &log_attr);
    system_events = osEventFlagsNew(&system_attr);
    heartbeat_events = osEventFlagsNew(&heartbeat_attr);

    if (command_queue == NULL || rtc_sample_queue == NULL || rtc_request_queue == NULL ||
        ui_queue == NULL || log_queue == NULL || system_events == NULL || heartbeat_events == NULL) {
        Error_Handler();
    }

    /* 创建各任务(优先级:bootstrap 最高,logger 最低) */
    const osThreadId_t bootstrap_task_id = create_static_task("bootstrap", bootstrap_task, osPriorityHigh, &bootstrap_cb, bootstrap_stack, sizeof bootstrap_stack);
    app_task_id = create_static_task("app", app_task, osPriorityAboveNormal, &app_cb, app_stack, sizeof app_stack);
    rtc_task_id = create_static_task("rtc", rtc_task, osPriorityNormal, &rtc_cb, rtc_stack, sizeof rtc_stack);
    display_task_id = create_static_task("display", display_task, osPriorityBelowNormal, &display_cb, display_stack, sizeof display_stack);
    input_task_id = create_static_task("input", input_task, osPriorityAboveNormal, &input_cb, input_stack, sizeof input_stack);
    logger_task_id = create_static_task("logger", logger_task, osPriorityLow, &logger_cb, logger_stack, sizeof logger_stack);
    supervisor_task_id = create_static_task("supervisor", supervisor_task, osPriorityNormal, &supervisor_cb, supervisor_stack, sizeof supervisor_stack);
    if (bootstrap_task_id == NULL || app_task_id == NULL || rtc_task_id == NULL ||
        display_task_id == NULL || input_task_id == NULL || logger_task_id == NULL ||
        supervisor_task_id == NULL) {
        Error_Handler();
    }
}
