/**
 * @file    app_time.c
 * @brief   时间工具函数库:闰年判断、月份天数、时间合法性校验、
 *          编译时间(__DATE__/__TIME__)解析、DS1302 BCD 码解析、
 *          日期差值计算与时间调整等,供应用层与显示任务复用。
 */
#include "app_time.h"

#include <string.h>

/**
 * @brief  判断某年是否为闰年
 * @param  year: 年份(如 2024)
 * @return true 为闰年,false 为平年
 * @note   规则:能被 4 整除且不能被 100 整除,或能被 400 整除
 */
bool app_time_is_leap_year(uint16_t year)
{
    return ((year % 4u) == 0u && (year % 100u) != 0u) || ((year % 400u) == 0u);
}

/**
 * @brief  获取某年某月的天数
 * @param  year:  年份
 * @param  month: 月份(1~12)
 * @return 该月天数;month 非法时返回 0
 * @note   2 月会根据闰年返回 29 天
 */
uint8_t app_time_days_in_month(uint16_t year, uint8_t month)
{
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1u || month > 12u) {
        return 0u;
    }
    if (month == 2u && app_time_is_leap_year(year)) {
        return 29u;
    }
    return days[month - 1u];
}

/**
 * @brief  校验 RtcTime 时间结构是否合法
 * @param  time: 待校验的时间指针
 * @return true 合法,false 非法(NULL 或字段越界)
 * @note   年份限定 2000~2099,日需与月份/闰年匹配,星期 0~7
 */
bool app_time_is_valid(const RtcTime *time)
{
    if (time == NULL || time->year < 2000u || time->year > 2099u ||
        time->month < 1u || time->month > 12u || time->hour > 23u ||
        time->minute > 59u || time->second > 59u || time->weekday > 7u) {
        return false;
    }
    return time->day >= 1u && time->day <= app_time_days_in_month(time->year, time->month);
}

/**
 * @brief  将三字母英文月份缩写转换为数字月份
 * @param  month: 形如 "Jan"~"Dec" 的字符串(至少 3 字符)
 * @return 1~12 表示对应月份;无法识别时返回 0
 */
static uint8_t month_number(const char *month)
{
    static const char *const names[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    for (uint8_t i = 0u; i < 12u; ++i) {
        if (strncmp(month, names[i], 3u) == 0) {
            return (uint8_t)(i + 1u);
        }
    }
    return 0u;
}

/**
 * @brief  从文本解析两位十进制数字(如 "07")
 * @param  text:  指向两个数字字符的指针
 * @param  value: 输出解析结果(0~99)
 * @return true 解析成功;两个字符不是数字时返回 false
 */
static bool two_digits(const char *text, uint8_t *value)
{
    if (text[0] < '0' || text[0] > '9' || text[1] < '0' || text[1] > '9') {
        return false;
    }
    *value = (uint8_t)((text[0] - '0') * 10 + (text[1] - '0'));
    return true;
}

/**
 * @brief  解析编译器宏 __DATE__/__TIME__ 得到时间
 * @param  date: __DATE__ 字符串,形如 "Aug  9 2026" 或 "Aug 19 2026"
 * @param  time: __TIME__ 字符串,形如 "07:05:03"
 * @param  out:  输出解析后的时间
 * @return true 解析成功且时间合法
 * @note   用于 RTC 失效时,以编译时刻作为初始时间写入 DS1302
 */
bool app_time_from_compile_strings(const char *date, const char *time, RtcTime *out)
{
    if (date == NULL || time == NULL || out == NULL || strlen(date) < 11u || strlen(time) < 8u) {
        return false;
    }

    RtcTime parsed = {0};
    parsed.month = month_number(date);
    if (date[4] == ' ') {
        /* 个位数日期,如 "Aug  9 2026",第 5 位为数字 */
        if (date[5] < '0' || date[5] > '9') {
            return false;
        }
        parsed.day = (uint8_t)(date[5] - '0');
    } else if (!two_digits(&date[4], &parsed.day)) {
        /* 两位数日期,如 "Aug 19 2026" */
        return false;
    }

    /* 解析 4 位年份(date[7..10]) */
    for (size_t i = 7u; i <= 10u; ++i) {
        if (date[i] < '0' || date[i] > '9') {
            return false;
        }
    }
    parsed.year = (uint16_t)((date[7] - '0') * 1000 + (date[8] - '0') * 100 +
                             (date[9] - '0') * 10 + (date[10] - '0'));
    /* 解析时分秒("HH:MM:SS") */
    if (!two_digits(&time[0], &parsed.hour) || !two_digits(&time[3], &parsed.minute) ||
        !two_digits(&time[6], &parsed.second)) {
        return false;
    }
    parsed.weekday = 0u;
    if (!app_time_is_valid(&parsed)) {
        return false;
    }
    *out = parsed;
    return true;
}

/**
 * @brief  按掩码将 BCD 码解码为十进制数
 * @param  bcd:   BCD 原始字节
 * @param  mask:  参与解码的位掩码(用于去掉 CH/bit 标志位)
 * @param  value: 输出十进制结果(0~99)
 * @return true 解码成功(高低半字节均 ≤9)
 */
static bool bcd_decode(uint8_t bcd, uint8_t mask, uint8_t *value)
{
    bcd &= mask;
    const uint8_t high = (uint8_t)(bcd >> 4u);
    const uint8_t low = (uint8_t)(bcd & 0x0fu);
    if (high > 9u || low > 9u) return false;
    *value = (uint8_t)(high * 10u + low);
    return true;
}

/**
 * @brief  将 DS1302 读出的 7 个寄存器(BCD 码)转换为 RtcTime
 * @param  registers: 长度为 7 的寄存器数组
 *                    [0]秒 [1]分 [2]时 [3]日 [4]月 [5]星期 [6]年(两位)
 * @param  out:       输出转换后的时间
 * @return true 转换成功;寄存器存在 CH 停止位或 BCD 非法时返回 false
 */
bool app_time_from_ds1302_bcd(const uint8_t registers[7], RtcTime *out)
{
    if (registers == NULL || out == NULL || (registers[0] & 0x80u) != 0u ||
        (registers[2] & 0x80u) != 0u) {
        return false;
    }

    RtcTime parsed = {.year = 2000u};
    uint8_t year = 0u;
    if (!bcd_decode(registers[0], 0x7fu, &parsed.second) ||
        !bcd_decode(registers[1], 0x7fu, &parsed.minute) ||
        !bcd_decode(registers[2], 0x3fu, &parsed.hour) ||
        !bcd_decode(registers[3], 0x3fu, &parsed.day) ||
        !bcd_decode(registers[4], 0x1fu, &parsed.month) ||
        !bcd_decode(registers[6], 0xffu, &year)) {
        return false;
    }
    /* DS1302 只存两位年份,基年取 2000 */
    parsed.year = (uint16_t)(2000u + year);
    parsed.weekday = (uint8_t)(registers[5] & 0x07u);
    if (!app_time_is_valid(&parsed)) return false;
    *out = parsed;
    return true;
}

/**
 * @brief  计算某日期自 2000-01-01 起经过的天数
 * @param  time: 合法的时间指针
 * @return 累计天数(2000-01-01 为 0);时间非法时返回 0
 */
uint32_t app_time_days_since_2000(const RtcTime *time)
{
    if (!app_time_is_valid(time)) {
        return 0u;
    }
    uint32_t days = 0u;
    /* 整年累计 */
    for (uint16_t year = 2000u; year < time->year; ++year) {
        days += app_time_is_leap_year(year) ? 366u : 365u;
    }
    /* 年内整月累计 */
    for (uint8_t month = 1u; month < time->month; ++month) {
        days += app_time_days_in_month(time->year, month);
    }
    return days + (uint32_t)time->day - 1u;
}

/**
 * @brief  计算两个日期相差的天数
 * @param  older: 较早日期
 * @param  newer: 较晚日期
 * @return newer - older 的天数;任一非法或 newer 不晚于 older 时返回 0
 */
uint32_t app_time_date_diff_days(const RtcTime *older, const RtcTime *newer)
{
    if (!app_time_is_valid(older) || !app_time_is_valid(newer)) {
        return 0u;
    }
    const uint32_t start = app_time_days_since_2000(older);
    const uint32_t end = app_time_days_since_2000(newer);
    return end > start ? end - start : 0u;
}

/**
 * @brief  将"日"限制在该月最大天数内
 * @param  time: 待修正的时间指针
 * @note   月份减少或跨年时,原日期可能超出新月份天数,需回退到月末
 */
static void clamp_day(RtcTime *time)
{
    const uint8_t maximum = app_time_days_in_month(time->year, time->month);
    if (time->day > maximum) {
        time->day = maximum;
    }
}

/**
 * @brief  根据命令对时间做增减调整(年/月/日/时/分)
 * @param  command: 调整命令(APP_CMD_TIME_*_INC / *_DEC)
 * @param  time:    待调整的时间指针,成功时原地更新
 * @return true 调整成功;命令不支持或越界(2000~2099)时返回 false
 * @note   日/月增减会正确处理跨月、跨年与闰年情况
 */
bool app_time_adjust(AppCommand command, RtcTime *time)
{
    if (!app_time_is_valid(time)) {
        return false;
    }
    switch (command) {
    case APP_CMD_TIME_YEAR_INC:
        if (time->year >= 2099u) return false;
        ++time->year; clamp_day(time); break;
    case APP_CMD_TIME_YEAR_DEC:
        if (time->year <= 2000u) return false;
        --time->year; clamp_day(time); break;
    case APP_CMD_TIME_MONTH_INC:
        /* 12 月加一月则跨年 */
        if (time->month == 12u) { if (time->year >= 2099u) return false; time->month = 1u; ++time->year; }
        else ++time->month;
        clamp_day(time); break;
    case APP_CMD_TIME_MONTH_DEC:
        /* 1 月减一月则跨年 */
        if (time->month == 1u) { if (time->year <= 2000u) return false; time->month = 12u; --time->year; }
        else --time->month;
        clamp_day(time); break;
    case APP_CMD_TIME_DAY_INC:
        /* 到月末则进位到次月 1 日 */
        if (time->day < app_time_days_in_month(time->year, time->month)) ++time->day;
        else { time->day = 1u; return app_time_adjust(APP_CMD_TIME_MONTH_INC, time); }
        break;
    case APP_CMD_TIME_DAY_DEC:
        /* 到月初则借位到上月末 */
        if (time->day > 1u) --time->day;
        else { if (!app_time_adjust(APP_CMD_TIME_MONTH_DEC, time)) return false; time->day = app_time_days_in_month(time->year, time->month); }
        break;
    case APP_CMD_TIME_HOUR_INC: time->hour = (uint8_t)((time->hour + 1u) % 24u); break;
    case APP_CMD_TIME_HOUR_DEC: time->hour = time->hour == 0u ? 23u : (uint8_t)(time->hour - 1u); break;
    case APP_CMD_TIME_MINUTE_INC: time->minute = (uint8_t)((time->minute + 1u) % 60u); break;
    case APP_CMD_TIME_MINUTE_DEC: time->minute = time->minute == 0u ? 59u : (uint8_t)(time->minute - 1u); break;
    default: return false;
    }
    return app_time_is_valid(time);
}

/**
 * @brief  计算某时间自 2000-01-01 00:00 起的总分钟数
 * @param  time: 合法的时间指针
 * @return 总分钟数;时间非法时返回 0
 * @note   用于刷新策略中比较"上次刷新时刻"是否已变化
 */
uint32_t app_time_epoch_minutes(const RtcTime *time)
{
    if (!app_time_is_valid(time)) {
        return 0u;
    }
    return app_time_days_since_2000(time) * 1440u + (uint32_t)time->hour * 60u + time->minute;
}
