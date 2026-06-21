#pragma once

#include "freertos/FreeRTOS.h"

#include <math.h>

#include "iot_servo.h"


#define STEP_PERIOD_MS 10


void servo_update_task(void *arg);

/* ================================================================
 * 缓动类型枚举
 * ================================================================ */
typedef enum {
    EASE_LINEAR = 0,

    // 慢起 → 中段加速 → 慢停
    EASE_QUADRATIC_IN,
    EASE_QUADRATIC_OUT,
    EASE_QUADRATIC_IN_OUT,

    // 加速/减速感比 Quadratic 更强烈
    EASE_CUBIC_IN,
    EASE_CUBIC_OUT,
    EASE_CUBIC_IN_OUT,

    // 最平滑自然 ，无突兀感
    EASE_SINE_IN,
    EASE_SINE_OUT,
    EASE_SINE_IN_OUT,

    // 有节奏的衰减弹跳
    EASE_BOUNCE_IN,
    EASE_BOUNCE_OUT,
    EASE_BOUNCE_IN_OUT,
} servo_easing_type_t;

/* ================================================================
 * 任务数据结构
 * ================================================================ */
struct ServoStep {
    bool active;
    float step_angle;
    float current_angle;
    uint16_t start_angle;
    uint16_t target_angle;
    uint16_t current_step;
    uint16_t target_step;
    servo_easing_type_t easing_type;
};

/* ================================================================
 * 核心 IN 函数 (输入/输出皆为 0.0 ~ 1.0)
 * ================================================================ */

static inline float ease_quadratic_in(float t) {
    return t * t;
}

static inline float ease_cubic_in(float t) {
    return t * t * t;
}

static inline float ease_sine_in(float t) {
    return sinf((t - 1.0f) * M_PI_2) + 1.0f;
}

static inline float ease_bounce_out(float t) {
    if (t < 4.0f / 11.0f) {
        return (121.0f * t * t) / 16.0f;
    } else if (t < 8.0f / 11.0f) {
        return (363.0f / 40.0f * t * t) - (99.0f / 10.0f * t) + 17.0f / 5.0f;
    } else if (t < 9.0f / 10.0f) {
        return (4356.0f / 361.0f * t * t) - (35442.0f / 1805.0f * t) + 16061.0f / 1805.0f;
    } else {
        return (54.0f / 5.0f * t * t) - (513.0f / 25.0f * t) + 268.0f / 25.0f;
    }
}

/* ================================================================
 * 调用风格封装: 用 IN 函数生成 OUT / IN_OUT
 * ================================================================ */

static inline float ease_out(float (*ease_in)(float), float t) {
    return 1.0f - ease_in(1.0f - t);
}

static inline float ease_in_out(float (*ease_in)(float), float t) {
    if (t <= 0.5f) {
        return 0.5f * ease_in(2.0f * t);
    } else {
        return 1.0f - 0.5f * ease_in(2.0f - 2.0f * t);
    }
}

/*
 * BOUNCE 类型特殊处理: BOUNCE_IN = 1 - bounce_out(1-t), BOUNCE_IN_OUT 同理
 */
static inline float ease_bounce_in(float t) {
    return 1.0f - ease_bounce_out(1.0f - t);
}

static inline float ease_bounce_in_out(float t) {
    if (t <= 0.5f) {
        return 0.5f * ease_bounce_in(2.0f * t);
    } else {
        return 0.5f + 0.5f * ease_bounce_out(2.0f * t - 1.0f);
    }
}

/* ================================================================
 * 核心函数: 每 10ms 调用一次, 计算当前目标角度
 *
 * 参数:  step - 任务数据指针 (current_step 由外部递增)
 * 返回:  当前应输出的目标角度 (uint16_t)
 *
 * 用法:
 *   // 外部每 10ms 执行:
 *   step->current_step++;
 *   uint16_t angle = servo_easing_update(step);
 *   servo_write(angle);
 *   if (step->current_step >= step->target_step) {
 *       step->active = false;
 *   }
 * ================================================================ */
static inline float servo_easing_update(const ServoStep *step)
{

    /* 1. 计算时间进度 0.0 ~ 1.0 */
    float t = (float)step->current_step / (float)step->target_step;
    if (t > 1.0f) t = 1.0f;

    /* 2. 根据缓动类型计算运动完成比例 */
    float eased;

    switch (step->easing_type)
    {

        case EASE_QUADRATIC_IN:         eased = ease_quadratic_in(t);               break;
        case EASE_QUADRATIC_OUT:        eased = ease_out(ease_quadratic_in, t);     break;
        case EASE_QUADRATIC_IN_OUT:     eased = ease_in_out(ease_quadratic_in, t);  break;

        case EASE_CUBIC_IN:             eased = ease_cubic_in(t);                   break;
        case EASE_CUBIC_OUT:            eased = ease_out(ease_cubic_in, t);         break;
        case EASE_CUBIC_IN_OUT:         eased = ease_in_out(ease_cubic_in, t);      break;

        case EASE_SINE_IN:              eased = ease_sine_in(t);                    break;
        case EASE_SINE_OUT:             eased = ease_out(ease_sine_in, t);          break;
        case EASE_SINE_IN_OUT:          eased = ease_in_out(ease_sine_in, t);       break;

        case EASE_BOUNCE_IN:            eased = ease_bounce_in(t);                  break;
        case EASE_BOUNCE_OUT:           eased = ease_bounce_out(t);                 break;
        case EASE_BOUNCE_IN_OUT:        eased = ease_bounce_in_out(t);              break;

        default:                        return step->current_angle + step->step_angle;

    }

    /* 3. 映射到角度空间 */
    float delta = (float)step->target_angle - (float)step->start_angle;
    float angle = (float)step->start_angle + delta * eased;

    return angle;

}


/* ================================================================
 * 舵机控制类
 * ================================================================ */

class MultiServo {

public:

    struct ServoData {
        gpio_num_t gpio;
        ledc_channel_t channel;
        uint16_t min_angle;
        uint16_t max_angle;
        uint16_t default_angle;
    };

    MultiServo(
        const ServoData* data,
        size_t count,
        uint16_t max_angle,
        uint16_t min_width_us = 500,
        uint16_t max_width_us = 2500,
        uint32_t freq = 50,
        ledc_timer_t timer_number = LEDC_TIMER_0,
        ledc_mode_t mode = LEDC_LOW_SPEED_MODE
    );

    esp_err_t init();

    esp_err_t setAngle(uint8_t index, uint16_t angle, uint16_t speed, servo_easing_type_t easing_type);
    esp_err_t setAngleByMS(uint8_t index, uint16_t angle, uint16_t millisecond, servo_easing_type_t easing_type);

    bool update();

private:

    const ServoData* data_;
    ServoStep* step_;
    
    size_t count_;
    ledc_mode_t mode_;

    servo_config_t config_{};

};

extern MultiServo * g_servo_controller;
extern SemaphoreHandle_t xServoLocker;
