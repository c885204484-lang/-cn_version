/**
 * @file    freertos.c
 * @brief   FreeRTOS 应用入口与异常钩子:
 *          MX_FREERTOS_Init 在调度器启动前创建全部系统任务;
 *          栈溢出/堆分配失败钩子点亮 LED 并停机,便于排查。
 */
#include "FreeRTOS.h"
#include "task.h"
#include "rtos_app.h"
#include "main.h"

/**
 * @brief  FreeRTOS 初始化入口(由 main 在调度器启动前调用)
 * @note   实际工作委托给应用层的 rtos_app_init()
 */
void MX_FREERTOS_Init(void)
{
    rtos_app_init();
}

/**
 * @brief  任务栈溢出钩子:点亮 LED 并停在此处
 * @param  task:      溢出的任务句柄
 * @param  task_name: 溢出的任务名
 * @note   由 configCHECK_FOR_STACK_OVERFLOW=2 启用
 */
void vApplicationStackOverflowHook(TaskHandle_t task, char *task_name)
{
    (void)task;
    (void)task_name;
    taskDISABLE_INTERRUPTS();
    HAL_GPIO_WritePin(IO_LED_GPIO_Port, IO_LED_Pin, GPIO_PIN_SET);
    for (;;) { }
}

/**
 * @brief  堆分配失败钩子(仅动态分配路径;本项目任务/队列均为静态分配)
 * @note   点亮 LED 并停在此处
 */
void vApplicationMallocFailedHook(void)
{
    taskDISABLE_INTERRUPTS();
    HAL_GPIO_WritePin(IO_LED_GPIO_Port, IO_LED_Pin, GPIO_PIN_SET);
    for (;;) { }
}
