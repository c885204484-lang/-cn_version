/**
 * @file    test_app_logic.c
 * @brief   应用逻辑单元测试(在主机上编译运行,不依赖硬件):
 *          覆盖时间工具(闰年/月天数/编译时间解析/BCD 解析/日期调整)、
 *          命令解析与刷新策略的核心行为。
 *          构建方式见 Tests/CMakeLists.txt(需 -Wall -Wextra -Werror)。
 */
#include "app_time.h"
#include "command_parser.h"
#include "refresh_policy.h"

#include <assert.h>
#include <stdio.h>

/**
 * @brief  测试日历时间工具
 * @note   覆盖:闰年判断、2 月天数、编译时间字符串解析(含个位日/非法日期)、
 *         DS1302 BCD 解析(合法/非法半字节/时钟停止位)、日期进位与闰年调整
 */
static void test_calendar(void)
{
    assert(app_time_is_leap_year(2024));
    assert(!app_time_is_leap_year(2100));
    assert(app_time_days_in_month(2024, 2) == 29);
    RtcTime compiled;
    /* 个位数的日(8 月 9 日)与两位数 BCD 解析 */
    assert(app_time_from_compile_strings("Aug  9 2026", "07:05:03", &compiled));
    assert(compiled.year == 2026 && compiled.month == 8 && compiled.day == 9);
    /* 2025 年非闰年,2 月 29 日应解析失败 */
    assert(!app_time_from_compile_strings("Feb 29 2025", "07:05:03", &compiled));
    RtcTime end = {2024, 2, 28, 0, 0, 0, 0};
    /* 闰年 2 月 28 日 +1 天 → 2 月 29 日 */
    assert(app_time_adjust(APP_CMD_TIME_DAY_INC, &end) && end.day == 29);
    /* 再 +1 天 → 3 月 1 日(跨月进位) */
    assert(app_time_adjust(APP_CMD_TIME_DAY_INC, &end) && end.month == 3 && end.day == 1);
    RtcTime month_end = {2025, 1, 31, 23, 59, 59, 5};
    /* 1 月 31 日 +1 月 → 2 月 28 日(平年,日被钳制到月末) */
    assert(app_time_adjust(APP_CMD_TIME_MONTH_INC, &month_end));
    assert(month_end.month == 2 && month_end.day == 28);
    assert(!app_time_is_valid(&(RtcTime){2025, 2, 29, 0, 0, 0, 1}));

    /* BCD 寄存器组:秒 03 分 05 时 07 日 09 月 08 星期 07 年 26 → 2026-08-09 */
    const uint8_t valid_bcd[7] = {0x03, 0x05, 0x07, 0x09, 0x08, 0x07, 0x26};
    assert(app_time_from_ds1302_bcd(valid_bcd, &compiled));
    assert(compiled.year == 2026 && compiled.second == 3);
    /* 分寄存器含非法半字节 0x6a → 应失败 */
    const uint8_t invalid_nibble[7] = {0x03, 0x6a, 0x07, 0x09, 0x08, 0x07, 0x26};
    assert(!app_time_from_ds1302_bcd(invalid_nibble, &compiled));
    /* 秒寄存器 CH 停止位置位 → 应失败 */
    const uint8_t halted_clock[7] = {0x83, 0x05, 0x07, 0x09, 0x08, 0x07, 0x26};
    assert(!app_time_from_ds1302_bcd(halted_clock, &compiled));
}

/**
 * @brief  测试命令解析(语音指令码与文本命令)
 */
static void test_commands(void)
{
    assert(command_from_voice_code(2) == APP_CMD_RECORD_DIARY);
    assert(command_from_voice_code(18) == APP_CMD_SCENE_NEXT);
    assert(command_from_voice_code(99) == APP_CMD_NONE);
    /* 文本命令忽略空白与大小写 */
    assert(command_from_text("  STATS\r\n") == APP_CMD_STATS);
    assert(command_from_text("time") == APP_CMD_TIME);
    assert(command_from_text("refresh") == APP_CMD_REFRESH);
}

/**
 * @brief  测试刷新策略调度
 * @note   覆盖:首次未初始化强制全屏、同分钟去重、安静时段跳过、
 *         交互模式豁免、降级模式(90 万次)5 分钟节奏、局部满 30 次强制全屏
 */
static void test_refresh_schedule(void)
{
    RefreshPolicy policy;
    refresh_policy_init(&policy, 0, 0);
    RtcTime now = {2026, 8, 9, 7, 59, 0, 0};
    /* 未初始化 → 强制全屏 */
    assert(refresh_policy_decide(&policy, &now, false, false) == REFRESH_FULL);
    refresh_policy_record(&policy, REFRESH_FULL, &now);
    /* 同分钟不再刷新 */
    now.minute = 0; now.hour = 8;
    assert(refresh_policy_decide(&policy, &now, false, false) == REFRESH_PARTIAL);
    refresh_policy_record(&policy, REFRESH_PARTIAL, &now);
    /* 安静时段(8 点前)非交互不刷新,交互可刷新 */
    now.hour = 1;
    assert(refresh_policy_decide(&policy, &now, false, false) == REFRESH_NONE);
    assert(refresh_policy_decide(&policy, &now, true, false) == REFRESH_PARTIAL);

    /* 降级模式:非交互且分钟不是 5 的倍数 → 不刷新;整 5 分钟 → 局部刷新 */
    refresh_policy_init(&policy, 900000, 0);
    policy.initialized = true;
    policy.last_refresh_minute = app_time_epoch_minutes(&now) - 1u;
    now.hour = 12; now.minute = 3;
    assert(refresh_policy_decide(&policy, &now, false, false) == REFRESH_NONE);
    now.minute = 5;
    assert(refresh_policy_decide(&policy, &now, false, false) == REFRESH_PARTIAL);

    /* 局部刷新累计满 30 次 → 强制全屏 */
    refresh_policy_init(&policy, 10, 2);
    policy.initialized = true;
    policy.partial_since_full = 30;
    policy.last_refresh_minute = app_time_epoch_minutes(&now) - 1u;
    assert(refresh_policy_decide(&policy, &now, false, false) == REFRESH_FULL);
}

/**
 * @brief  测试入口:依次运行各测试组
 */
int main(void)
{
    test_calendar();
    test_commands();
    test_refresh_schedule();
    puts("app_logic_tests: PASS");
    return 0;
}
