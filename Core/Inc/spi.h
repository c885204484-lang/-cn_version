/**
 * @file    spi.h
 * @brief   SPI1(墨水屏数据通道)接口声明(实现见 spi.c)
 */
#ifndef __SPI_H__
#define __SPI_H__

#include "main.h"

extern SPI_HandleTypeDef hspi1;
void MX_SPI1_Init(void);

#endif
