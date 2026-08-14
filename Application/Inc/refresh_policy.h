/**
 * @file    refresh_policy.h
 * @brief   墨水屏刷新策略接口声明(实现见 refresh_policy.c)
 */
#ifndef REFRESH_POLICY_H
#define REFRESH_POLICY_H

#include "app_types.h"

/**
 * @brief 刷新决策结果
 */
typedef enum {
    REFRESH_NONE = 0,   /* 本次不刷新 */
    REFRESH_PARTIAL,    /* 局部刷新(更新可变区域) */
    REFRESH_FULL        /* 全屏刷新 */
} RefreshDecision;

/**
 * @brief 刷新策略状态
 */
typedef struct {
    uint32_t partial_count;      /* 累计局部刷新次数(含历史,用于寿命统计) */
    uint32_t full_count;         /* 累计全屏刷新次数 */
    uint32_t last_refresh_minute;/* 上次刷新时刻(自 2000 年起的分钟数) */
    uint8_t partial_since_full;  /* 距上次全屏刷新以来已局部刷新次数 */
    bool initialized;            /* 是否已初始化(首次需全屏刷新) */
} RefreshPolicy;

void refresh_policy_init(RefreshPolicy *policy, uint32_t partial_count, uint32_t full_count);
bool refresh_policy_is_quiet_time(const RtcTime *now);
RefreshDecision refresh_policy_decide(RefreshPolicy *policy, const RtcTime *now,
                                      bool interactive, bool force_full);
void refresh_policy_record(RefreshPolicy *policy, RefreshDecision decision,
                           const RtcTime *now);
uint32_t refresh_policy_total(const RefreshPolicy *policy);
bool refresh_policy_warning(const RefreshPolicy *policy);
bool refresh_policy_degraded(const RefreshPolicy *policy);

#endif
