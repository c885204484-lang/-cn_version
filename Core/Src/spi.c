/**
 * @file    spi.c
 * @brief   SPI1 初始化:作为主机驱动墨水屏(单线模式,仅 MOSI 发送),
 *          时钟与相位配置需匹配墨水屏控制器的 SPI 时序要求。
 */
#include "spi.h"

SPI_HandleTypeDef hspi1;

/**
 * @brief  初始化 SPI1(墨水屏数据通道)
 * @note   主模式、单线发送、8 位数据、MSB 先行,
 *         时钟极性低、相位 1 边沿采样,分频 8(约 9MHz @72MHz)
 */
void MX_SPI1_Init(void)
{
    hspi1.Instance = SPI1;
    hspi1.Init.Mode = SPI_MODE_MASTER;
    hspi1.Init.Direction = SPI_DIRECTION_1LINE;
    hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
    hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
    hspi1.Init.NSS = SPI_NSS_SOFT;
    hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_8;
    hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
    hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
    hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    hspi1.Init.CRCPolynomial = 7;
    if (HAL_SPI_Init(&hspi1) != HAL_OK) {
        Error_Handler();
    }
}

/**
 * @brief  SPI1 底层引脚初始化(HAL 自动回调)
 * @param  spi: SPI 句柄
 * @note   SCK=PA5、SDI(MOSI)=PA7 配置为复用推挽输出,高速
 */
void HAL_SPI_MspInit(SPI_HandleTypeDef *spi)
{
    if (spi->Instance != SPI1) return;
    __HAL_RCC_SPI1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = EP_SCK_Pin | EP_SDI_Pin;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);
}
