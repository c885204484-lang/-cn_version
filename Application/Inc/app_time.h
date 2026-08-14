/**
 * @file    app_time.h
 * @brief   时间工具函数库接口声明(实现见 app_time.c)
 */
#ifndef APP_TIME_H
#define APP_TIME_H

#include "app_types.h"

bool app_time_is_leap_year(uint16_t year);                                    /* 判断闰年 */
uint8_t app_time_days_in_month(uint16_t year, uint8_t month);                 /* 某月天数 */
bool app_time_is_valid(const RtcTime *time);                                  /* 时间合法性校验 */
bool app_time_from_compile_strings(const char *date, const char *time, RtcTime *out); /* 解析编译时间宏 */
bool app_time_from_ds1302_bcd(const uint8_t registers[7], RtcTime *out);      /* DS1302 BCD 转 RtcTime */
uint32_t app_time_days_since_2000(const RtcTime *time);                       /* 自 2000 年起的天数 */
uint32_t app_time_date_diff_days(const RtcTime *older, const RtcTime *newer); /* 两日期相差天数 */
bool app_time_adjust(AppCommand command, RtcTime *time);                      /* 按命令增减时间 */
uint32_t app_time_epoch_minutes(const RtcTime *time);                         /* 自 2000 年起的分钟数 */

#endif
