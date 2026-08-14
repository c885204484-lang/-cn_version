/**
 * @file    myfreertos.h
 * @brief   FreeRTOS/旧版代码的聚合头文件:集中包含 FreeRTOS、
 *          CMSIS-RTOS、墨水屏、串口与 DS1302 等头文件,
 *          并声明旧版全局时间/显示接口,供显示任务与兼容代码使用。
 */
#ifndef __MYFREERTOS_H
#define __MYFREERTOS_H

#include "FreeRTOS.h"
#include "task.h"
#include "cmsis_os.h"
#include "cmsis_os2.h"
#include <stdlib.h>
#include <stdbool.h>
#include "EPAPER.h"
#include "myusart.h"
#include "ds1302.h"

#define RTX_BUFFER_SIZE 1   /* 旧版串口收发缓冲长度(保留兼容) */
/* 显示任务 */
void show();                /* 显示任务入口(旧版遗留) */
void init_show();           /* 全屏初始化并绘制 */
void update_show();         /* 局部刷新绘制 */
void ui_set_active_scene(uint8_t scene);  /* 设置当前场景号 */

/* 时间工具(兼容旧接口) */
int date_diff(TIMEData time1,TIMEData time2);  /* 两日期相差天数 */
void update_time();                             /* 刷新日期/时间显示缓冲 */

extern UART_HandleTypeDef huart2;

extern uint8_t txBuffer[RTX_BUFFER_SIZE];
extern uint8_t rxBuffer[RTX_BUFFER_SIZE];
extern volatile int vc02_msg;
extern char date[9];            /* 日期显示缓冲 "YY-MM-DD" */
extern char time[6];            /* 时间显示缓冲 "HH:MM" */
extern TIMEData Time_start;     /* 纪念日(关系开始)时间 */
extern TIMEData Time_haidilao;  /* 上次吃火锅时间 */
extern char temp_itoa[12];      /* itoa 临时缓冲 */
extern TIMEData event_power[4]; /* 四个打卡事件最近时间 */
extern volatile TIMEData temp_time;

#endif
