#pragma once

#include "freertos/FreeRTOS.h"

#include "u8g2.h"
#include "esp32_hw_i2c.h"

#include "esp_err.h"

#include "common.hpp"


#define DISPLAY_FRAME_MS 30

#define CLOSING_FRAMES 1
#define CLOSED_FRAMES  1
#define OPENING_FRAMES 2

#define BLINK_MIN_FRAMES  50
#define BLINK_RAND_FRAMES 100
#define LOOK_MIN_FRAMES   50
#define LOOK_RAND_FRAMES  100
#define LOOK_STEP_FRAMES  1

#define BREATH_CYCLE_FRAMES 120


typedef enum {
    IDLE = 0,
    SCAN,
    SLEEP,
    ANGRY,
    HAPPY,
    FACE_TYPE_COUNT
} face_type_t;


esp_err_t display_init(void);

void display_update_task(void *arg);


class Eye {

public:

    enum State { NORMAL, CLOSED };

    struct Config {
        uint8_t width;
        uint8_t height;
        uint8_t radius;
        int16_t x;
        int16_t y;
    };

    Eye(const Config& config, uint8_t screen_w, uint8_t screen_h);

    bool blink();
    bool is_idle() const;

    void set_state(State state);

    void set_offset_x(int8_t offset);
    int8_t offset_x() const;

    void set_offset_y(int8_t offset);
    int8_t offset_y() const;

    void set_width_scale(uint8_t scale);
    uint8_t width_scale() const;

    void set_height_scale(uint8_t scale);
    uint8_t height_scale() const;

    void set_blink_enabled(bool enabled);

    void reset();

    bool update();
    void draw(u8g2_t* u8g2) const;

    const Config& config() const { return this->config_; }

private:

    Config config_;
    State state_;
    bool dirty_;
    bool blink_enabled_;
    bool animating_;
    uint8_t frame_;
    uint8_t close_percent_;
    int8_t offset_x_;
    int8_t offset_y_;
    uint8_t width_scale_;
    uint8_t height_scale_;
    uint8_t screen_w_;
    uint8_t screen_h_;

};


class BaseFace {

public:

    BaseFace(Eye* left_eye, Eye* right_eye, uint8_t screen_w, uint8_t screen_h);
    virtual ~BaseFace() = default;

    virtual bool update() = 0;
    virtual void reset();
    virtual void draw(u8g2_t* u8g2) = 0;

protected:

    Eye* left_eye_;
    Eye* right_eye_;

    uint8_t screen_w_;
    uint8_t screen_h_;

    uint16_t blink_timer_;
    uint16_t blink_interval_;

    void blink_();

};


class IdleFace : public BaseFace {

public:

    IdleFace(Eye* left_eye, Eye* right_eye, uint8_t screen_w, uint8_t screen_h);

    bool update() override;
    void reset() override;
    void draw(u8g2_t* u8g2) override;

};


class ScanFace : public BaseFace {

public:

    ScanFace(Eye* left_eye, Eye* right_eye, uint8_t screen_w, uint8_t screen_h);

    bool update() override;
    void reset() override;
    void draw(u8g2_t* u8g2) override;

private:

    uint8_t max_look_x_;
    uint8_t max_look_y_;

    uint16_t look_timer_x_;
    uint16_t look_interval_x_;
    int8_t look_offset_x_;
    int8_t target_offset_x_;

    uint16_t look_timer_y_;
    uint16_t look_interval_y_;
    int8_t look_offset_y_;
    int8_t target_offset_y_;

};


class SleepFace : public BaseFace {

public:

    SleepFace(Eye* left_eye, Eye* right_eye, uint8_t screen_w, uint8_t screen_h);

    bool update() override;
    void reset() override;
    void draw(u8g2_t* u8g2) override;

private:

    uint16_t breath_frame_;
    uint8_t breath_scale_;
    uint8_t droplet_len_;

};


class AngryFace : public BaseFace {

public:

    AngryFace(Eye* left_eye, Eye* right_eye, uint8_t screen_w, uint8_t screen_h);

    bool update() override;
    void reset() override;
    void draw(u8g2_t* u8g2) override;

private:

    uint16_t frame_;

};


class HappyFace : public BaseFace {

public:

    HappyFace(Eye* left_eye, Eye* right_eye, uint8_t screen_w, uint8_t screen_h);

    bool update() override;
    void reset() override;
    void draw(u8g2_t* u8g2) override;

private:

    uint16_t frame_;

    // 笑眼缩放动画 (模拟Lottie的22%→29%→22%缩放)
    uint8_t eye_scale_;         // 当前眼睛宽度缩放 (80~100)

    // 开心装饰粒子 (模拟Lottie中3个星光装饰弹出效果)
    struct Sparkle {
        uint8_t x;              // 粒子X位置
        uint8_t y;              // 粒子Y位置
        uint8_t size;           // 当前大小 (0=隐藏, 1~4)
        uint8_t phase;          // 动画阶段
        uint8_t delay;          // 出现延迟帧数
        bool active;            // 是否激活
    };

    static const uint8_t SPARKLE_COUNT = 4;
    Sparkle sparkles_[SPARKLE_COUNT];

    void update_sparkles_();
    void draw_sparkle_(u8g2_t* u8g2, const Sparkle& sp) const;

};


class FaceController {

public:

    FaceController(u8g2_t* u8g2, const Eye::Config &eye_left_conf, const Eye::Config &eye_right_conf, uint8_t screen_w, uint8_t screen_h);

    void update();

    esp_err_t switch_face(face_type_t type);

private:

    u8g2_t* u8g2_;

    Eye* eye_left_;
    Eye* eye_right_;

    BaseFace* face_map_[FACE_TYPE_COUNT];
    BaseFace* current_face_;

};

extern u8g2_t g_display_u8g2;
extern FaceController * g_face_controller;
