/**
 * @file    command_parser.c
 * @brief   命令解析:将语音模块的指令码或串口控制台的文本行,
 *          统一转换为内部命令枚举(AppCommand),供应用任务处理。
 */
#include "command_parser.h"

#include <ctype.h>
#include <string.h>

/**
 * @brief  将语音模块(VC02)下发的指令码映射为内部命令
 * @param  code: 语音模块的指令码(0~18)
 * @return 对应的 AppCommand;未知码返回 APP_CMD_NONE
 * @note   码值与语音模块的"唤醒词/命令词"配置一一对应,
 *         APP_CMD_NONE 位置表示该码未绑定任何功能
 */
AppCommand command_from_voice_code(uint8_t code)
{
    static const AppCommand commands[] = {
        APP_CMD_NONE, APP_CMD_NONE, APP_CMD_RECORD_DIARY, APP_CMD_RECORD_READING,
        APP_CMD_RECORD_WATER_FLOWER, APP_CMD_RECORD_WATER_JAR, APP_CMD_RECORD_HOTPOT,
        APP_CMD_NONE, APP_CMD_TIME_YEAR_INC, APP_CMD_TIME_YEAR_DEC,
        APP_CMD_TIME_MONTH_INC, APP_CMD_TIME_MONTH_DEC, APP_CMD_TIME_DAY_INC,
        APP_CMD_TIME_DAY_DEC, APP_CMD_TIME_HOUR_INC, APP_CMD_TIME_HOUR_DEC,
        APP_CMD_TIME_MINUTE_INC, APP_CMD_TIME_MINUTE_DEC, APP_CMD_SCENE_NEXT
    };
    return code < (sizeof commands / sizeof commands[0]) ? commands[code] : APP_CMD_NONE;
}

/**
 * @brief  将串口控制台输入的文本行解析为内部命令
 * @param  text: 以 '\0' 结尾的文本行(可含首尾空白、大小写任意)
 * @return 匹配的 AppCommand;无匹配时返回 APP_CMD_NONE
 * @note   匹配前会去掉所有空白字符并转为小写,因此
 *         "  STATS\r\n "、"stats" 等写法均可识别
 */
AppCommand command_from_text(const char *text)
{
    if (text == NULL) return APP_CMD_NONE;
    /* 归一化:去掉空白并转小写,长度上限 23 */
    char normalized[24] = {0};
    size_t length = 0u;
    while (*text != '\0' && length + 1u < sizeof normalized) {
        if (!isspace((unsigned char)*text)) normalized[length++] = (char)tolower((unsigned char)*text);
        ++text;
    }
    /* 文本命令 → 内部命令 映射表 */
    struct Mapping { const char *name; AppCommand command; };
    static const struct Mapping mappings[] = {
        {"stats", APP_CMD_STATS}, {"time", APP_CMD_TIME},
        {"refresh", APP_CMD_REFRESH},
        {"scene", APP_CMD_SCENE_NEXT}, {"fault", APP_CMD_FAULT},
        {"reboot", APP_CMD_REBOOT}, {"diary", APP_CMD_RECORD_DIARY},
        {"read", APP_CMD_RECORD_READING}, {"water", APP_CMD_RECORD_WATER_FLOWER}
    };
    for (size_t i = 0u; i < sizeof mappings / sizeof mappings[0]; ++i) {
        if (strcmp(normalized, mappings[i].name) == 0) return mappings[i].command;
    }
    return APP_CMD_NONE;
}
