/**
 * @file    refresh_policy.c
 * @brief   墨水屏刷新策略:决定何时执行局部刷新/全屏刷新/不刷新,
 *          并统计刷新次数。目的是减少全屏刷新频率、延长电子纸寿命,
 *          同时兼顾显示内容的及时性。
 */
#include "refresh_policy.h"
#include "app_time.h"

/* 每累计 FULL_REFRESH_INTERVAL 次局部刷新,强制做一次全屏刷新(防止残影累积) */
#define FULL_REFRESH_INTERVAL 30u
/* 刷新总次数达到该值后打印告警日志 */
#define REFRESH_WARNING_COUNT 800000u
/* 刷新总次数达到该值后进入"降级"模式:非交互时每 5 分钟才刷新一次 */
#define REFRESH_DEGRADE_COUNT 900000u

/**
 * @brief  初始化刷新策略
 * @param  policy:       策略结构体指针
 * @param  partial_count: 历史局部刷新次数(从掉电保存区恢复)
 * @param  full_count:    历史全屏刷新次数(从掉电保存区恢复)
 * @note   首次初始化时 initialized=false,下一次 decide 会强制全屏刷新
 */
void refresh_policy_init(RefreshPolicy *policy, uint32_t partial_count, uint32_t full_count)
{
    if (policy == NULL) return;
    *policy = (RefreshPolicy){
        .partial_count = partial_count,
        .full_count = full_count,
        .last_refresh_minute = 0u,
        .partial_since_full = 0u,
        .initialized = false
    };
}

/**
 * @brief  判断当前是否为"安静时段"
 * @param  now: 当前时间
 * @return 早上 8 点前返回 true(此时不主动刷新,省电且避免打扰)
 */
bool refresh_policy_is_quiet_time(const RtcTime *now)
{
    return app_time_is_valid(now) && now->hour < 8u;
}

/**
 * @brief  返回历史刷新总次数(局部 + 全屏)
 * @param  policy: 策略结构体指针
 * @return 总刷新次数;policy 为 NULL 时返回 0
 */
uint32_t refresh_policy_total(const RefreshPolicy *policy)
{
    return policy == NULL ? 0u : policy->partial_count + policy->full_count;
}

/**
 * @brief  判断刷新次数是否达到告警阈值
 * @param  policy: 策略结构体指针
 * @return 达到 80 万次返回 true
 */
bool refresh_policy_warning(const RefreshPolicy *policy)
{
    return refresh_policy_total(policy) >= REFRESH_WARNING_COUNT;
}

/**
 * @brief  判断刷新次数是否达到降级阈值
 * @param  policy: 策略结构体指针
 * @return 达到 90 万次返回 true
 */
bool refresh_policy_degraded(const RefreshPolicy *policy)
{
    return refresh_policy_total(policy) >= REFRESH_DEGRADE_COUNT;
}

/**
 * @brief  根据当前时间与交互状态决定本次刷新方式
 * @param  policy:      策略结构体指针(会读取内部计数)
 * @param  now:         当前时间
 * @param  interactive: true 表示用户主动操作(按键/语音),不受安静时段限制
 * @param  force_full:  true 表示强制全屏刷新(切场景、手动刷新)
 * @return REFRESH_FULL(全屏)、REFRESH_PARTIAL(局部)或 REFRESH_NONE(不刷新)
 * @note   判定顺序:未初始化→全屏;同一分钟内不重复刷新;强制全屏优先;
 *         安静时段/降级模式下非交互请求直接跳过;局部刷新满 30 次强制全屏
 */
RefreshDecision refresh_policy_decide(RefreshPolicy *policy, const RtcTime *now,
                                      bool interactive, bool force_full)
{
    if (policy == NULL || !app_time_is_valid(now)) return REFRESH_NONE;
    const uint32_t minute = app_time_epoch_minutes(now);
    /* 首次上电:直接全屏刷新一次,建立基准画面 */
    if (!policy->initialized) return REFRESH_FULL;
    /* 同一分钟内已刷新过,不再刷新 */
    if (minute == policy->last_refresh_minute) return REFRESH_NONE;
    if (force_full) return REFRESH_FULL;
    /* 非交互时,安静时段(8 点前)不刷新 */
    if (!interactive && refresh_policy_is_quiet_time(now)) return REFRESH_NONE;
    /* 非交互时,刷新次数已达降级阈值则每 5 分钟才刷新一次 */
    if (!interactive && refresh_policy_degraded(policy) && (now->minute % 5u) != 0u) return REFRESH_NONE;
    /* 局部刷新累积过多,强制全屏一次以清除残影 */
    if (policy->partial_since_full >= FULL_REFRESH_INTERVAL) return REFRESH_FULL;
    return REFRESH_PARTIAL;
}

/**
 * @brief  记录一次已执行的刷新
 * @param  policy:   策略结构体指针(原地更新计数)
 * @param  decision: 本次实际执行的刷新类型(REFRESH_FULL / REFRESH_PARTIAL)
 * @param  now:      刷新发生的时间
 * @note   全屏刷新会清零 partial_since_full;调用方保证 decision 非 NONE
 */
void refresh_policy_record(RefreshPolicy *policy, RefreshDecision decision, const RtcTime *now)
{
    if (policy == NULL || !app_time_is_valid(now) || decision == REFRESH_NONE) return;
    policy->initialized = true;
    policy->last_refresh_minute = app_time_epoch_minutes(now);
    if (decision == REFRESH_FULL) {
        ++policy->full_count;
        policy->partial_since_full = 0u;
    } else {
        ++policy->partial_count;
        if (policy->partial_since_full < UINT8_MAX) ++policy->partial_since_full;
    }
}
