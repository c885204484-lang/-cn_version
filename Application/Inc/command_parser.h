/**
 * @file    command_parser.h
 * @brief   命令解析接口声明(实现见 command_parser.c)
 */
#ifndef COMMAND_PARSER_H
#define COMMAND_PARSER_H

#include "app_types.h"

AppCommand command_from_voice_code(uint8_t code);  /* 语音指令码 → 内部命令 */
AppCommand command_from_text(const char *text);    /* 串口文本行 → 内部命令 */

#endif
