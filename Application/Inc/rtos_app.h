/**
 * @file    rtos_app.h
 * @brief   RTOS 应用层接口声明(实现见 rtos_app.c)
 */
#ifndef RTOS_APP_H
#define RTOS_APP_H

#include "app_types.h"
#include "cmsis_os2.h"

void rtos_app_init(void);                          /* 初始化队列/事件/任务(调度器启动前调用) */
bool rtos_app_post_command(AppCommand command);    /* 投递命令(任务上下文) */
bool rtos_app_post_command_isr(AppCommand command);/* 投递命令(中断上下文) */
void rtos_app_button_isr(uint16_t gpio_pin);       /* 按键外部中断处理 */
void app_log(const char *format, ...);             /* 格式化日志并投递到日志队列 */

#endif
