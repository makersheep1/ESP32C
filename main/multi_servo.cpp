#include <cmath>
#include <algorithm>

#include "common.hpp"
#include "multi_servo.hpp"


SemaphoreHandle_t xServoLocker = xSemaphoreCreateMutex();
SemaphoreHandle_t xServoUpdate = xSemaphoreCreateBinary();


MultiServo::MultiServo(
    const ServoData* data,
    size_t count,
    uint16_t max_angle,
    uint16_t min_width_us,
    uint16_t max_width_us,
    uint32_t freq,
    ledc_timer_t timer_number,
    ledc_mode_t mode
): data_(data), count_(count), mode_(mode)
{

    this->step_ = new ServoStep[count_];

    this->config_.max_angle      = max_angle;
    this->config_.min_width_us   = min_width_us;
    this->config_.max_width_us   = max_width_us;
    this->config_.freq           = freq;
    this->config_.timer_number   = timer_number;
    this->config_.channel_number = count;

}

esp_err_t MultiServo::init()
{

    for (size_t idx = 0; idx < count_; ++idx) {

        const auto& data = this->data_[idx];

        this->config_.channels.servo_pin[idx] = data.gpio;
        this->config_.channels.ch[idx] = data.channel;

        auto& step = this->step_[idx];

        step.active = false;
        step.step_angle = 0;
        step.current_angle = data.default_angle;
        step.start_angle = data.default_angle;
        step.target_angle = data.default_angle;
        step.current_step = 0;
        step.target_step = 0;

    }

    esp_err_t err = iot_servo_init(mode_, &this->config_);

    if (err == ESP_OK)
    {
        for (size_t idx = 0; idx < count_; ++idx) {
            iot_servo_write_angle(
                this->mode_,
                this->data_[idx].channel,
                this->data_[idx].default_angle
            );
        }
    }

    return err;

}

esp_err_t MultiServo::setAngle(uint8_t index, uint16_t angle, uint16_t speed, servo_easing_type_t easing_type)
{

    if (index >= this->count_) return ESP_ERR_INVALID_ARG;

    auto& step = this->step_[index];
    const auto& data = this->data_[index];

    uint16_t target_angle = std::clamp(angle, data.min_angle, data.max_angle);

    if (xSemaphoreTake(xServoLocker, portMAX_DELAY) == pdTRUE)
    {

        if (step.current_angle == target_angle)
        {

            xSemaphoreGive(xServoLocker);
            
            return ESP_OK;

        }
        else if (speed == 0)
        {

            step.active = false;
            step.step_angle = 0;
            step.current_angle = target_angle;
            step.start_angle = target_angle;
            step.target_angle = target_angle;
            step.current_step = 0;
            step.target_step = 0;
            step.easing_type = EASE_LINEAR;

            iot_servo_write_angle(this->mode_, data.channel, target_angle);

            xSemaphoreGive(xServoLocker);

        }
        else
        {

            float delta = (float)target_angle - (float)step.current_angle;
            float step_angle = (float)speed * (float)STEP_PERIOD_MS / 1000.0f;
            uint16_t target_step = (uint16_t)(std::fabs(delta) / std::fabs(step_angle));

            if (delta < 0) step_angle *= -1;

            if (target_step <= 1)
            {
                step_angle = delta;
                target_step = 1;
            }

            step.active = true;
            step.step_angle = step_angle;
            step.start_angle = step.current_angle;
            step.target_angle = target_angle;
            step.current_step = 0;
            step.target_step = target_step;
            step.easing_type = easing_type;

            xSemaphoreGive(xServoLocker);
            xSemaphoreGive(xServoUpdate);

        }

    }

    return ESP_OK;

}

esp_err_t MultiServo::setAngleByMS(uint8_t index, uint16_t angle, uint16_t millisecond, servo_easing_type_t easing_type)
{

    if (index >= this->count_) return ESP_ERR_INVALID_ARG;

    auto& step = this->step_[index];
    const auto& data = this->data_[index];

    uint16_t target_angle = std::clamp(angle, data.min_angle, data.max_angle);

    if (xSemaphoreTake(xServoLocker, portMAX_DELAY) == pdTRUE)
    {

        if (step.current_angle == target_angle)
        {

            xSemaphoreGive(xServoLocker);
            
            return ESP_OK;

        }
        else if (millisecond == 0)
        {

            step.active = false;
            step.step_angle = 0;
            step.current_angle = target_angle;
            step.start_angle = target_angle;
            step.target_angle = target_angle;
            step.current_step = 0;
            step.target_step = 0;
            step.easing_type = EASE_LINEAR;

            iot_servo_write_angle(this->mode_, data.channel, target_angle);

            xSemaphoreGive(xServoLocker);

        }
        else
        {

            float delta = (float)target_angle - (float)step.current_angle;
            uint16_t target_step = millisecond / STEP_PERIOD_MS;
            float step_angle = delta / (float)target_step;

            if (target_step <= 1)
            {
                step_angle = delta;
                target_step = 1;
            }

            step.active = true;
            step.step_angle = step_angle;
            step.start_angle = step.current_angle;
            step.target_angle = target_angle;
            step.current_step = 0;
            step.target_step = target_step;
            step.easing_type = easing_type;

            xSemaphoreGive(xServoLocker);
            xSemaphoreGive(xServoUpdate);

        }

    }

    return ESP_OK;

}

bool MultiServo::update()
{

    bool any_active = false;

    if (xSemaphoreTake(xServoLocker, portMAX_DELAY) == pdTRUE)
    {
    
        for (size_t idx = 0; idx < this->count_; ++idx) {

            auto& step = this->step_[idx];
            
            if (!step.active) continue;

            const auto& data = this->data_[idx];
            
            ++step.current_step;
            
            if (step.current_step < step.target_step)
            {
                any_active = true;
                step.current_angle = servo_easing_update(&step);
            }
            else
            {
                step.active = false;
                step.step_angle = 0;
                step.current_angle = step.target_angle;
                step.start_angle = step.target_angle;
                step.current_step = 0;
                step.target_step = 0;
                step.easing_type = EASE_LINEAR;
            }
            
            iot_servo_write_angle(this->mode_, data.channel, step.current_angle);
            
        }

        xSemaphoreGive(xServoLocker);

    }
    
    return any_active;

}

void servo_update_task(void *arg)
{

    for (;;)
    {

        if (xSemaphoreTake(xServoUpdate, portMAX_DELAY) != pdTRUE)
            continue;

        while (g_servo_controller->update())
            vTaskDelay(pdMS_TO_TICKS(STEP_PERIOD_MS));

    }

}
