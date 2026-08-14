/**
 * @file    legacy_state.c
 * @brief   旧版(裸机/单文件)代码的全局状态与新架构的桥接层。
 *          集中定义显示任务与旧绘图代码共同使用的全局时间/日期缓冲,
 *          并提供日期差值、字符串格式化等兼容接口。
 */
#include "myfreertos.h"
#include "app_time.h"

/* 串口收发缓冲(旧版遗留,保留以供兼容) */
uint8_t txBuffer[RTX_BUFFER_SIZE];
uint8_t rxBuffer[RTX_BUFFER_SIZE];
/* 日期/时间显示缓冲区:date 形如 "YY-MM-DD",time 形如 "HH:MM" */
char date[9];
char time[6];
/* 数字转字符串的临时缓冲区(itoa 使用) */
char temp_itoa[12];
/* 语音模块消息标志(旧版遗留) */
volatile int vc02_msg;
/* 临时时间结构(旧版遗留) */
volatile TIMEData temp_time;
/* 纪念日(关系开始)时间,默认 2022-04-13 12:00:00 周三 */
TIMEData Time_start = {2022, 4, 13, 12, 0, 0, 3};
/* 上次吃海底捞的时间 */
TIMEData Time_haidilao;
/* 四个"打卡事件"(日记/读书/浇水/换水)最近发生时间 */
TIMEData event_power[4];

/**
 * @brief  将旧版 TIMEData 结构转换为新架构的 RtcTime 结构
 * @param  value: 旧版时间结构
 * @return 转换后的 RtcTime
 */
static RtcTime to_rtc(TIMEData value)
{
    return (RtcTime){value.year, value.month, value.day, value.hour,
                     value.minute, value.second, value.week};
}

/**
 * @brief  计算两个日期相差的天数(兼容旧接口)
 * @param  older: 较早日期
 * @param  newer: 较晚日期
 * @return 相差天数(非负)
 */
int date_diff(TIMEData older, TIMEData newer)
{
    const RtcTime start = to_rtc(older);
    const RtcTime end = to_rtc(newer);
    return (int)app_time_date_diff_days(&start, &end);
}

/**
 * @brief  将全局时间 Time_now 格式化为显示缓冲区
 * @note   date  -> "YY-MM-DD"  (8 字符 + '\0')
 *         time  -> "HH:MM"     (5 字符 + '\0')
 *         由显示任务在每次刷新前调用
 */
void update_time(void)
{
    date[0] = (char)(((Time_now.year % 100u) / 10u) + '0');
    date[1] = (char)((Time_now.year % 10u) + '0');
    date[2] = '-';
    date[3] = (char)((Time_now.month / 10u) + '0');
    date[4] = (char)((Time_now.month % 10u) + '0');
    date[5] = '-';
    date[6] = (char)((Time_now.day / 10u) + '0');
    date[7] = (char)((Time_now.day % 10u) + '0');
    date[8] = '\0';
    time[0] = (char)((Time_now.hour / 10u) + '0');
    time[1] = (char)((Time_now.hour % 10u) + '0');
    time[2] = ':';
    time[3] = (char)((Time_now.minute / 10u) + '0');
    time[4] = (char)((Time_now.minute % 10u) + '0');
    time[5] = '\0';
}

/**
 * @brief  将年月日时分转换为自 2000 年起的分钟数
 * @param  year/month/day/hour/minute: 时间分量
 * @return 总分钟数;时间非法时返回 -1
 */
int64_t time_to_minutes(int year, int month, int day, int hour, int minute)
{
    const RtcTime value = {(uint16_t)year, (uint8_t)month, (uint8_t)day,
                           (uint8_t)hour, (uint8_t)minute, 0u, 0u};
    return app_time_is_valid(&value) ? (int64_t)app_time_epoch_minutes(&value) : -1;
}

/**
 * @brief  计算两个时刻相差的分钟数(第一个减第二个)
 * @param  year1..minute1: 第一个时刻
 * @param  year2..minute2: 第二个时刻
 * @return 相差分钟数;任一时刻非法时返回 0
 */
int64_t time_diff_minutes(int year1, int month1, int day1, int hour1, int minute1,
                          int year2, int month2, int day2, int hour2, int minute2)
{
    const int64_t first = time_to_minutes(year1, month1, day1, hour1, minute1);
    const int64_t second = time_to_minutes(year2, month2, day2, hour2, minute2);
    return first >= 0 && second >= 0 ? first - second : 0;
}
