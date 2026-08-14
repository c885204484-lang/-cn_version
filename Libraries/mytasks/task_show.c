/**
 * @file    task_show.c
 * @brief   显示任务:根据当前场景号,调用墨水屏驱动把时间、日期、
 *          纪念日倒数、打卡事件与图片等元素绘制到屏幕。
 *          场景 1~4 对应四种不同布局。
 */
#include "myfreertos.h"

/* 当前活动场景号(1~4),由应用任务通过 ui_set_active_scene 设置 */
static volatile uint8_t active_scene = 1u;

/**
 * @brief  设置当前活动场景号
 * @param  scene: 场景号(1~4);越界时回退为 1
 */
void ui_set_active_scene(uint8_t scene)
{
    active_scene = (scene >= 1u && scene <= 4u) ? scene : 1u;
}

/**
 * @brief  显示任务入口(旧版遗留,当前未使用)
 */
void show(void)
{
    osDelay(1000u);
}

/**
 * @brief  渲染场景 1:主界面
 * @note   布局:左侧打卡图标列(日记/读书/换水/浇花)与"续航"指示,
 *         中部照片,右侧时间/日期、纪念日与海底捞倒数天数
 */
static void render_scene_1(void)
{
    EPD_Dis_Part(0, 0, gImage1_white, 296, 128, NEG);
    EPD_Dis_string(186, 0, time, 32, NEG);
    EPD_Dis_string(200, 32, date, 16, NEG);
    EPD_Dis_Part(210, 48, gImage_love, 32, 32, POS);
    EPD_Dis_string(242, 56, itoa(date_diff(Time_start, Time_now), temp_itoa, 10), 16, NEG);
    EPD_Dis_Part(210, 80, gImage_haidi, 32, 32, NEG);
    EPD_Dis_string(242, 88, itoa(date_diff(Time_haidilao, Time_now), temp_itoa, 10), 16, NEG);
    EPD_Dis_Part(85, 0, photo1, 110, 128, POS);
    for (uint8_t i = 0u; i < 4u; ++i) {
        const int days = date_diff(event_power[i], Time_now);
        EPD_Dis_power(0, (int)i * 32, days > 4 ? 0 : 4 - days);
    }
    EPD_Dis_Part(60, 0, gImage_riji, 32, 32, NEG);
    EPD_Dis_Part(60, 32, gImage_dushu, 32, 32, POS);
    EPD_Dis_Part(60, 64, gImage_tanzi, 32, 32, POS);
    EPD_Dis_Part(60, 96, gImage_jiaoshui, 32, 32, POS);
}

/**
 * @brief  渲染场景 2:便签/学习场景
 */
static void render_scene_2(void)
{
    EPD_Dis_Part(0, 0, gImage1_white, 296, 128, NEG);
    EPD_Dis_Part(0, 0, gImage1_zfs, 296, 128, POS);
    EPD_Dis_string(166, 0, time, 32, NEG);
    EPD_Dis_string(180, 32, date, 16, NEG);
    EPD_Dis_Part(190, 48, gImage_love, 32, 32, POS);
    EPD_Dis_string(222, 56, itoa(date_diff(Time_start, Time_now), temp_itoa, 10), 16, NEG);
    EPD_Dis_Part(190, 80, gImage_huoguo, 32, 32, POS);
    EPD_Dis_string(222, 88, itoa(date_diff(Time_haidilao, Time_now), temp_itoa, 10), 16, NEG);
}

/**
 * @brief  渲染场景 3:整幅图片场景
 * @note   按屏幕类型选择双色(黑白红)或单色(黑白)整屏绘制
 */
static void render_scene_3(void)
{
#ifdef black_white_red
    EPD_ALL_image(gImage1_white, gImage1_xiaowu);
#else
    EPD_WhiteScreen_ALL(gImage1_xiaowu);
#endif
}

/**
 * @brief  渲染场景 4:另一整幅图片场景(带时间/倒数信息)
 */
static void render_scene_4(void)
{
    EPD_Dis_Part(0, 0, gImage1_white, 296, 128, NEG);
    EPD_Dis_Part(0, 0, qiegewala, 296, 128, POS);
    EPD_Dis_string(166, 0, time, 32, NEG);
    EPD_Dis_string(180, 32, date, 16, NEG);
    EPD_Dis_Part(190, 48, gImage_feizhou, 32, 32, POS);
    EPD_Dis_string(222, 56, itoa(date_diff(Time_start, Time_now), temp_itoa, 10), 16, NEG);
    EPD_Dis_Part(190, 80, gImage_sport, 32, 32, POS);
    EPD_Dis_string(222, 88, itoa(date_diff(Time_haidilao, Time_now), temp_itoa, 10), 16, NEG);
}

/**
 * @brief  按当前场景号分发到对应渲染函数
 */
static void render_active_scene(void)
{
    switch (active_scene) {
    case 1u: render_scene_1(); break;
    case 2u: render_scene_2(); break;
    case 3u: render_scene_3(); break;
    case 4u: render_scene_4(); break;
    default: render_scene_1(); break;
    }
}

/**
 * @brief  全屏初始化并绘制当前场景(上电/强制刷新用)
 * @note   流程:硬件初始化 → 清屏(按屏幕类型)→ 软复位 → 渲染场景
 */
void init_show(void)
{
    EPD_HW_Init();
#ifdef black_white_red
    EPD_WhiteScreen_Black();
#else
    EPD_WhiteScreen_White();
#endif
    EPD_W21_Init();
    render_active_scene();
    if (active_scene != 3u) EPD_Part_Update_and_DeepSleep();
}

/**
 * @brief  局部刷新当前场景(分钟变化/命令触发时用)
 * @note   仅重新渲染可变元素并做局部更新,速度更快、更省电
 */
void update_show(void)
{
    EPD_W21_Init();
    render_active_scene();
    if (active_scene != 3u) EPD_Part_Update_and_DeepSleep();
}
