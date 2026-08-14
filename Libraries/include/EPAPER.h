/**
 * @file    EPAPER.h
 * @brief   墨水屏(电子纸)驱动接口与显示资源声明(实现见 EPAPER.c)。
 *          包含 GPIO 控制宏、屏幕尺寸定义、显示模式、绘图函数
 *          以及字模/图片数组的外部声明。
 */
#ifndef __EPAPER_H
#define __EPAPER_H
#include "main.h"
#include <stdio.h>
//296*128///////////////////////////////////////

/* 局部绘制模式:POS 正显 / NEG 反显 / OFF 关闭(擦除) */
#define POS 1
#define NEG 2 
#define OFF 3 


/* 屏幕分辨率:宽 296 像素,高 128 像素 */
#define EPD_WIDTH  296
#define EPD_HEIGHT 128

/* 整屏图像数据字节数 = 宽*高/8 */
#define ALLSCREEN_GRAGHBYTES	EPD_WIDTH*EPD_HEIGHT/8

/* 屏幕类型选择:通过编译宏 EPAPER_MONO 切换。
 * 定义 EPAPER_MONO → 黑白单色屏(black_white);
 * 未定义         → 黑白红三色屏(black_white_red)。 */
#if defined(EPAPER_MONO)
#define black_white
#else
#define black_white_red
#endif

///////////////////////////GPIO Settings//////////////////////////////////////////////////////
/* 墨水屏 SPI 控制引脚宏(软件控制 CS/DC/RST,数据经硬件 SPI1 发送) */
#define EPD_W21_MOSI_0	HAL_GPIO_WritePin(EP_SDI_GPIO_Port, EP_SDI_Pin, 0)
#define EPD_W21_MOSI_1	HAL_GPIO_WritePin(EP_SDI_GPIO_Port, EP_SDI_Pin, 1)

#define EPD_W21_CLK_0	HAL_GPIO_WritePin(EP_SCK_GPIO_Port, EP_SCK_Pin, 0)
#define EPD_W21_CLK_1	HAL_GPIO_WritePin(EP_SCK_GPIO_Port, EP_SCK_Pin, 1)

#define EPD_W21_CS_0	HAL_GPIO_WritePin(EP_CS_GPIO_Port, EP_CS_Pin, 0)
#define EPD_W21_CS_1	HAL_GPIO_WritePin(EP_CS_GPIO_Port, EP_CS_Pin, 1)

#define EPD_W21_DC_0	HAL_GPIO_WritePin(EP_DC_GPIO_Port, EP_DC_Pin, 0)
#define EPD_W21_DC_1	HAL_GPIO_WritePin(EP_DC_GPIO_Port, EP_DC_Pin, 1)

#define EPD_W21_RST_0	HAL_GPIO_WritePin(EP_RST_GPIO_Port, EP_RST_Pin, 0)
#define EPD_W21_RST_1	HAL_GPIO_WritePin(EP_RST_GPIO_Port, EP_RST_Pin, 1)

#define EPD_W21_BUSY_LEVEL 0			//BUSY引脚初始下拉
#define isEPD_W21_BUSY HAL_GPIO_ReadPin(EP_BUSY_GPIO_Port, EP_BUSY_Pin)


/* 底层读写接口 */
void Epaper_READBUSY(void);              /* 等待 BUSY 释放(带超时) */
int Epaper_LastOperationOk(void);        /* 查询最近一次操作是否成功 */
void Epaper_Spi_WriteByte(unsigned char TxData);  /* SPI 发送一字节 */
void Epaper_Write_Command(unsigned char cmd);     /* 发送命令 */
void Epaper_Write_Data(unsigned char data);       /* 发送数据 */

void EPD_HW_Init_4GRAY(void);			//Electronic paper initialization 4灰阶模式
void EPD_HW_Init(void);                 //Electronic paper initialization 硬件初始化
void EPD_W21_Init(void);                //Electronic paper hard reset 硬件复位
void EPD_Update_and_DeepSleep(void);    /* 全屏刷新并进入睡眠 */
void EPD_Update_4GRAY_and_DeepSleep(void);  /* 4 灰阶刷新并睡眠 */


#ifdef black_white_red
//可变显示元素显示区域
#define W_digit 24		//数字的宽*高=24*40
#define H_digit 40
#define W_dot 12			//小数点的宽度=12
//可变显示元素坐标
#define x_digit_1		  35										//第一位数字的x坐标
#define y_digit 			56										//数字的y坐标
//整屏显示区域
#define EPD_HEIGHT 128
#define EPD_WIDTH  296

/* 三色屏功能接口 */
void EPD_WhiteScreen_Red(void);          /* 整屏刷红 */
void EPD_WhiteScreen_Black(void);        /* 整屏刷黑 */
void EPD_WhiteScreen_White(void);        /* 整屏刷白 */
void EPD_Update_and_DeepSleep(void);     /* 全屏刷新并睡眠 */
void EPD_Part_Update_and_DeepSleep(void);/* 局部刷新并睡眠 */
void EPD_Update_BaseMap(void);           /* 刷新基准画面(不睡眠) */

void EPD_ALL_image(const unsigned char *datas_BW,const unsigned char *datas_RW); /* 整屏显示双图层 */
void EPD_SetRAMValue_BaseMap(const unsigned char *datas_BW,const unsigned char *datas_RED); /* 写入基准画面 */
void EPD_multiple_Part(int h_start,int v_start,const unsigned char * digit_1,const unsigned char * digit_2,const unsigned char * digit_3,const unsigned char * digit_4); /* 多位数显示 */

#endif

#ifdef black_white

/* 单色屏功能接口 */
void EPD_SetRAMValue_BaseMap(const unsigned char * datas);  /* 写入基准画面 */
void EPD_WhiteScreen_White(void);         /* 整屏刷白 */
void EPD_Part_Update_and_DeepSleep(void); /* 局部刷新并睡眠 */
#endif

//Display 显示接口
void EPD_WhiteScreen_ALL_4GRAY(const unsigned char *datas);  /* 4 灰阶整屏显示 */
void EPD_WhiteScreen_ALL(const unsigned char *datas);        /* 单色整屏显示 */

void EPD_Dis_Part(int h_start,int v_start,const unsigned char * datas,int PART_WIDTH,int PART_HEIGHT,unsigned char mode); /* 局部区域绘制 */

//Display easy 简易显示接口
void EPD_Dis_ascii(int h_start,int v_start,char ascii,int size,unsigned char mode);   /* 显示单字符(调试输出版) */
void EPD_Dis_ascii_short(int h_start,int v_start,char ascii,int size,unsigned char mode); /* 显示单字符 */
void EPD_Dis_string(int h_start,int v_start,const char *str,int size,unsigned char mode); /* 显示字符串 */
void EPD_run_length_decode(const unsigned char *ascii,unsigned char *font_out,char charr,int size); /* 行程长度字模解码 */
void EPD_Dis_power(int h_start, int v_start, int power);   /* 显示电量条(0~4) */

//array extern 数组外部声明
//font 字模
extern const unsigned char ascii_16_short[1933];
extern const unsigned char ascii_32_short[6227];
//pic 图片
extern const unsigned char gImage_haidi[128];
extern const unsigned char gImage_love[128];
extern const unsigned char gImage_square[885];
extern const unsigned char gImage_tanzi[128];
extern const unsigned char gImage_jiaoshui[128];
extern const unsigned char gImage_dushu[128];
extern const unsigned char gImage_riji[128];
extern const unsigned char gImage_huoguo[128];
extern const unsigned char gImage_feizhou[128];
extern const unsigned char gImage_sport[128];
extern const unsigned char gImage_robot[128];
extern const unsigned char photo1[1760];
extern const unsigned char photo2[1760];
extern const unsigned char qiegewala[4736];
extern const unsigned char photo3[2400];
extern const unsigned char gImage1_zfs[4736];
extern const unsigned char gImage1_leju[4736];
extern const unsigned char gImage1_xiaowu[4736];
extern const unsigned char gImage1_white[4736];

#endif
