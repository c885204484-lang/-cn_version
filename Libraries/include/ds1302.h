/**
 * @file    ds1302.h
 * @brief   DS1302 实时时钟驱动接口声明(实现见 ds1302.c)
 */
#ifndef __ds1302_H
#define __ds1302_H

#include "main.h"
#include <stdio.h>
#include <string.h>
#include "app_types.h"

/* 使用编译时的宏 __DATE__ 和 __TIME__ 提取编译时间 */
#define COMPILE_DATE __DATE__
#define COMPILE_TIME __TIME__

/* 三线协议引脚操作宏(低电平有效控制位) */
#define CE_L HAL_GPIO_WritePin(DS1302_CE_GPIO_Port,DS1302_CE_Pin,0)   /* 片选拉低 */
#define CE_H HAL_GPIO_WritePin(DS1302_CE_GPIO_Port,DS1302_CE_Pin,1)   /* 片选拉高 */
#define SCLK_L HAL_GPIO_WritePin(DS1302_SCL_GPIO_Port,DS1302_SCL_Pin,0) /* 时钟拉低 */
#define SCLK_H HAL_GPIO_WritePin(DS1302_SCL_GPIO_Port,DS1302_SCL_Pin,1) /* 时钟拉高 */
#define DATA_L HAL_GPIO_WritePin(DS1302_DATA_GPIO_Port,DS1302_DATA_Pin,0) /* 数据线拉低 */
#define DATA_H HAL_GPIO_WritePin(DS1302_DATA_GPIO_Port,DS1302_DATA_Pin,1) /* 数据线拉高 */

/**
 * @brief 旧版时间结构(与 RtcTime 等价,week 为星期)
 */
typedef struct
{
	uint16_t year;
	uint8_t  month;
	uint8_t  day;
	uint8_t  hour;
	uint8_t  minute;
	uint8_t  second;
	uint8_t  week;
} TIMEData;//创建TIMEData结构体方便存储时间日期数据

void ds1302_write_onebyte(uint8_t data);        //向ds1302发送一字节数据
void ds1302_wirte_rig(uint8_t address,uint8_t data); //向指定寄存器写一字节数据
uint8_t ds1302_read_rig(uint8_t address);       //从指定寄存器读一字节数据
void ds1032_init();                             //ds1302初始化函数
void ds1032_update(TIMEData time);              //将时间整体写入 ds1302
void ds1032_DATAOUT_init();                     //IO端口配置为输出
void ds1032_DATAINPUT_init();                   //IO端口配置为输入
void ds1032_read_time();                        //从ds1302读取实时时间（BCD码）
void ds1032_read_realTime();                    //将BCD码转化为十进制数据
uint8_t int_to_bcd(int num);                    //十进制转 BCD 码
uint8_t month_str_to_num(const char* month);    //月份缩写转数字
void parse_date(const char* date_str, int* day, int* month, int* year);  //解析日期字符串
void parse_time(const char* time_str, int* hour, int* min, int* sec);    //解析时间字符串
DriverStatus ds1302_read_checked(RtcTime *time);    //读取时间(带校验)
DriverStatus ds1302_write_checked(const RtcTime *time); //写入时间(带校验)
DriverStatus ds1302_ram_read(uint8_t offset, uint8_t *data, uint8_t length);  //读内置 RAM
DriverStatus ds1302_ram_write(uint8_t offset, const uint8_t *data, uint8_t length); //写内置 RAM
int64_t time_to_minutes(int year, int month, int day, int hour, int minute);
int64_t time_diff_minutes(
    int year1, int month1, int day1, int hour1, int minute1,
    int year2, int month2, int day2, int hour2, int minute2
);

extern volatile TIMEData Time_now;//全局变量

#endif
