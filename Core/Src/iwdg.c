/**
 * @file    iwdg.c
 * @brief   独立看门狗(IWDG)初始化:由监控任务周期喂狗,
 *          任一任务卡死导致心跳缺失时,看门狗超时复位系统。
 */
#include "iwdg.h"

IWDG_HandleTypeDef hiwdg;

/**
 * @brief  初始化独立看门狗
 * @return HAL_OK 成功;失败返回其他 HAL 状态
 * @note   预分频 256,重装载 2500,约 20 秒超时(基于标称 32kHz LSI);
 *         喂狗周期(2.5 秒)远小于超时时间,留足余量
 */
HAL_StatusTypeDef MX_IWDG_Init(void)
{
    hiwdg.Instance = IWDG;
    hiwdg.Init.Prescaler = IWDG_PRESCALER_256;
    hiwdg.Init.Reload = 2500u; /* About 20 s at the nominal 32 kHz LSI. */
    return HAL_IWDG_Init(&hiwdg);
}
