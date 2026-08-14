/**
 * @file    myusart.c
 * @brief   串口接收应用层封装:USART1 用于控制台文本命令,
 *          USART2 用于语音模块(VC02)指令码,均以中断方式逐字节接收,
 *          解析后投递到命令队列。
 */
#include "myusart.h"

#include "command_parser.h"
#include "rtos_app.h"
#include "usart.h"

#include <stddef.h>

/* 语音模块最近一字节指令码 */
static uint8_t voice_byte;
/* 控制台最近一字节 */
static uint8_t console_byte;
/* 控制台行缓冲(累积到换行才解析) */
static char console_line[24];
static size_t console_length;

/**
 * @brief  启动串口接收:为 USART1/USART2 各注册一个字节的中断接收
 * @note   在 bootstrap_task 中调用;HAL_UART_RxCpltCallback 中会续订接收
 */
void myusart_start(void)
{
    console_length = 0u;
    (void)HAL_UART_Receive_IT(&huart1, &console_byte, 1u);
    (void)HAL_UART_Receive_IT(&huart2, &voice_byte, 1u);
}

/**
 * @brief  HAL 串口接收完成回调(中断上下文)
 * @param  huart: 触发回调的串口句柄
 * @note   USART2(语音):每收到一字节即按语音指令码映射为命令投递;
 *         USART1(控制台):按行累积,收到 '\r' 或 '\n' 时整行解析投递
 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        /* 语音模块:单字节即一条指令 */
        (void)rtos_app_post_command_isr(command_from_voice_code(voice_byte));
        (void)HAL_UART_Receive_IT(&huart2, &voice_byte, 1u);
        return;
    }
    if (huart->Instance == USART1) {
        /* 控制台:按行处理 */
        if (console_byte == '\r' || console_byte == '\n') {
            if (console_length != 0u) {
                console_line[console_length] = '\0';
                (void)rtos_app_post_command_isr(command_from_text(console_line));
                console_length = 0u;
            }
        } else if (console_length + 1u < sizeof console_line) {
            /* 行缓冲未满则累积字符 */
            console_line[console_length++] = (char)console_byte;
        } else {
            /* 行超长:丢弃该行,从头累积 */
            console_length = 0u;
        }
        (void)HAL_UART_Receive_IT(&huart1, &console_byte, 1u);
    }
}
