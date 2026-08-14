/**
 * @file    iwdg.h
 * @brief   独立看门狗接口声明(实现见 iwdg.c)
 */
#ifndef __IWDG_H__
#define __IWDG_H__

#include "main.h"

extern IWDG_HandleTypeDef hiwdg;
HAL_StatusTypeDef MX_IWDG_Init(void);

#endif
