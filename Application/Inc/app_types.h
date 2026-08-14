/**
 * @file    app_types.h
 * @brief   应用层公共类型定义:驱动状态、时间结构、命令枚举、
 *          应用状态/界面快照结构以及系统事件标志位。
 *          各应用模块共用此头,避免重复定义。
 */
#ifndef APP_TYPES_H
#define APP_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief 驱动(DS1302 等)操作返回状态
 */
typedef enum {
    DRIVER_OK = 0,          /* 操作成功 */
    DRIVER_TIMEOUT,         /* 操作超时 */
    DRIVER_INVALID_DATA,    /* 数据非法(参数错误/校验失败) */
    DRIVER_NOT_READY,       /* 设备未就绪 */
    DRIVER_IO_ERROR         /* 通信/IO 错误 */
} DriverStatus;

/**
 * @brief 统一时间结构(全系统通用,年份为完整 4 位)
 */
typedef struct {
    uint16_t year;    /* 年份 2000~2099 */
    uint8_t month;    /* 月份 1~12 */
    uint8_t day;      /* 日 1~31 */
    uint8_t hour;     /* 时 0~23 */
    uint8_t minute;   /* 分 0~59 */
    uint8_t second;   /* 秒 0~59 */
    uint8_t weekday;  /* 星期 0~7(0 表示未知) */
} RtcTime;

/**
 * @brief 内部命令枚举:按键/语音/串口输入统一转换为该枚举
 * @note   TIME_YEAR_INC 起至 TIME_MINUTE_DEC 为连续区间,
 *         时间调整类命令的判断依赖该连续性(见 command_changes_time)
 */
typedef enum {
    APP_CMD_NONE = 0,           /* 空命令 */
    APP_CMD_RECORD_DIARY,       /* 打卡:写日记 */
    APP_CMD_RECORD_READING,     /* 打卡:读书 */
    APP_CMD_RECORD_WATER_FLOWER,/* 打卡:浇花 */
    APP_CMD_RECORD_WATER_JAR,   /* 打卡:换水 */
    APP_CMD_RECORD_HOTPOT,      /* 打卡:吃火锅 */
    APP_CMD_TIME_YEAR_INC,      /* 时间调整:年 +1 */
    APP_CMD_TIME_YEAR_DEC,      /* 时间调整:年 -1 */
    APP_CMD_TIME_MONTH_INC,     /* 时间调整:月 +1 */
    APP_CMD_TIME_MONTH_DEC,     /* 时间调整:月 -1 */
    APP_CMD_TIME_DAY_INC,       /* 时间调整:日 +1 */
    APP_CMD_TIME_DAY_DEC,       /* 时间调整:日 -1 */
    APP_CMD_TIME_HOUR_INC,      /* 时间调整:时 +1 */
    APP_CMD_TIME_HOUR_DEC,      /* 时间调整:时 -1 */
    APP_CMD_TIME_MINUTE_INC,    /* 时间调整:分 +1 */
    APP_CMD_TIME_MINUTE_DEC,    /* 时间调整:分 -1 */
    APP_CMD_SCENE_NEXT,         /* 切换到下一个场景 */
    APP_CMD_REFRESH,            /* 手动全屏刷新 */
    APP_CMD_STATS,              /* 查询系统统计(堆/队列/栈) */
    APP_CMD_TIME,               /* 查询当前时间 */
    APP_CMD_FAULT,              /* 查询故障标志 */
    APP_CMD_REBOOT              /* 复位系统 */
} AppCommand;

/**
 * @brief 应用任务维护的完整系统状态
 */
typedef struct {
    RtcTime now;                 /* 当前时间 */
    RtcTime event_dates[4];      /* 四个打卡事件最近发生时间(日记/读书/换水/浇花) */
    RtcTime relationship_start;  /* 纪念日:关系开始时间 */
    RtcTime hotpot_last;         /* 上次吃火锅时间 */
    uint8_t scene;               /* 当前场景编号 1~4 */
    uint32_t fault_flags;        /* 故障标志(系统事件标志组中的故障位快照) */
    bool rtc_valid;              /* RTC 是否读取成功 */
} AppState;

/**
 * @brief 界面快照:应用任务 → 显示任务 传递的只读状态
 * @note   force_full_refresh 为 true 时显示任务强制全屏刷新
 */
typedef struct {
    RtcTime now;                 /* 当前时间 */
    RtcTime event_dates[4];      /* 四个打卡事件最近发生时间 */
    RtcTime relationship_start;  /* 纪念日 */
    RtcTime hotpot_last;         /* 上次吃火锅时间 */
    uint8_t scene;               /* 场景编号 */
    uint32_t fault_flags;        /* 故障标志 */
    bool force_full_refresh;     /* 是否强制全屏刷新 */
} UiSnapshot;

/**
 * @brief 系统事件标志位(事件标志组 system_events 使用)
 */
enum {
    SYS_EVT_READY       = 1u << 0,  /* 启动任务完成初始化 */
    SYS_EVT_RTC_FAULT   = 1u << 1,  /* RTC 读取故障 */
    SYS_EVT_EPD_FAULT   = 1u << 2,  /* 墨水屏通信故障 */
    SYS_EVT_DEGRADED    = 1u << 3,  /* 系统降级运行(存在未恢复故障) */
    SYS_EVT_APP_INPUT   = 1u << 4,  /* 命令队列有新命令,唤醒应用任务 */
    SYS_EVT_RTC_INPUT   = 1u << 5   /* RTC 样本队列有新样本,唤醒应用任务 */
};

#endif
