#include <math.h>

#include "esp_random.h"

#include "common.hpp"
#include "display.hpp"


u8g2_t g_display_u8g2;

FaceController* g_face_controller = nullptr;


/**
 * @brief 显示初始化函数
 * 配置I2C接口、初始化OLED显示、创建面部控制器
 * @return ESP_OK 成功, 其他 失败
 */
esp_err_t display_init(void)
{
    // 配置I2C接口参数
    u8g2_esp32_i2c_config_t i2c_cfg = U8G2_ESP32_I2C_CONFIG_DEFAULT();
    i2c_cfg.i2c_port       = I2C_PORT;
    i2c_cfg.sda_pin        = I2C_SDA_PIN;
    i2c_cfg.scl_pin        = I2C_SCL_PIN;
    i2c_cfg.clk_hz         = I2C_FREQ;
    i2c_cfg.dev_addr_7bit  = LCD_I2C_ADDR;
    i2c_cfg.reset_pin      = U8G2_ESP32_PIN_UNUSED;

    // 创建I2C上下文
    static u8g2_esp32_i2c_ctx_t i2c_ctx = {
        .cfg         = i2c_cfg,
        .initialized = 0
    };

    ESP_ERROR_CHECK(u8g2_esp32_i2c_set_default_context(&i2c_ctx));

    // 初始化SSD1306 128x64 OLED显示
    u8g2_Setup_ssd1306_i2c_128x64_noname_f(
        &g_display_u8g2,
        U8G2_R0,
        u8x8_byte_esp32_hw_i2c,
        u8x8_gpio_and_delay_esp32_i2c
    );

    // 初始化显示并关闭省电模式
    u8g2_InitDisplay(&g_display_u8g2);
    u8g2_SetPowerSave(&g_display_u8g2, 0);
    u8g2_ClearBuffer(&g_display_u8g2);
    u8g2_SendBuffer(&g_display_u8g2);

    // 创建面部控制器，配置双眼参数
    // 左眼: 宽32, 高36, 圆角8, 位置(40,32)
    // 右眼: 宽32, 高36, 圆角8, 位置(88,32)
    g_face_controller = new FaceController(
        &g_display_u8g2,
        Eye::Config{32, 36, 8, 40, 32},
        Eye::Config{32, 36, 8, 88, 32},
        LCD_WIDTH, LCD_HEIGHT
    );

    return ESP_OK;
}


/**
 * @brief 显示更新任务
 * 周期性更新面部显示，帧率由DISPLAY_FRAME_MS控制
 * @param arg 任务参数（未使用）
 */
void display_update_task(void *arg)
{
    for (;;)
    {
        g_face_controller->update();
        vTaskDelay(pdMS_TO_TICKS(DISPLAY_FRAME_MS));
    }
}


/**
 * @brief Eye类构造函数
 * @param config 眼睛配置（宽、高、圆角、位置）
 * @param screen_w 屏幕宽度
 * @param screen_h 屏幕高度
 */
Eye::Eye(const Config& config, uint8_t screen_w, uint8_t screen_h)
    : config_(config)
    , state_(NORMAL)
    , dirty_(false)
    , blink_enabled_(false)
    , animating_(false)
    , frame_(0)
    , close_percent_(0)
    , offset_x_(0)
    , offset_y_(0)
    , width_scale_(100)
    , height_scale_(100)
    , screen_w_(screen_w)
    , screen_h_(screen_h)
{}

/**
 * @brief 设置眨眼使能
 * @param enabled true启用眨眼, false禁用
 */
void Eye::set_blink_enabled(bool enabled)
{
    this->blink_enabled_ = enabled;
}

/**
 * @brief 触发眨眼动画
 * @return true成功触发, false当前无法眨眼（非NORMAL状态或正在动画）
 */
bool Eye::blink()
{
    if (this->state_ != NORMAL || this->animating_)
    {
        return false;
    }

    this->animating_ = true;
    this->frame_ = 0;
    this->dirty_ = true;
    return true;
}

/**
 * @brief 检查眼睛是否处于空闲状态
 * @return true空闲, false正在执行动画
 */
bool Eye::is_idle() const
{
    return !this->animating_;
}

/**
 * @brief 设置X方向偏移量（带边界限制）
 * @param offset X偏移值
 */
void Eye::set_offset_x(int8_t offset)
{
    int16_t max_offset = this->config_.x - this->config_.width / 2 - 4;
    int16_t min_offset = -(this->screen_w_ - this->config_.x - this->config_.width / 2 - 4);

    if (offset > max_offset) offset = (int8_t)max_offset;
    if (offset < min_offset) offset = (int8_t)min_offset;

    if (offset != this->offset_x_)
    {
        this->dirty_ = true;
        this->offset_x_ = offset;
    }
}

int8_t Eye::offset_x() const
{
    return this->offset_x_;
}

/**
 * @brief 设置Y方向偏移量（带边界限制）
 * @param offset Y偏移值
 */
void Eye::set_offset_y(int8_t offset)
{
    int16_t max_offset = this->config_.y - this->config_.height / 2 - 4;
    int16_t min_offset = -(this->screen_h_ - this->config_.y - this->config_.height / 2 - 4);

    if (offset > max_offset) offset = (int8_t)max_offset;
    if (offset < min_offset) offset = (int8_t)min_offset;

    if (offset != this->offset_y_)
    {
        this->dirty_ = true;
        this->offset_y_ = offset;
    }
}

int8_t Eye::offset_y() const
{
    return this->offset_y_;
}

void Eye::set_width_scale(uint8_t scale)
{
    if (scale != this->width_scale_)
    {
        this->dirty_ = true;
        this->width_scale_ = scale;
    }
}

uint8_t Eye::width_scale() const
{
    return this->width_scale_;
}

void Eye::set_height_scale(uint8_t scale)
{
    if (scale != this->height_scale_)
    {
        this->dirty_ = true;
        this->height_scale_ = scale;
    }
}

uint8_t Eye::height_scale() const
{
    return this->height_scale_;
}

/**
 * @brief 重置眼睛状态到默认值
 */
void Eye::reset()
{
    this->set_state(NORMAL);
    this->set_offset_x(0);
    this->set_offset_y(0);
    this->set_width_scale(100);
    this->set_height_scale(100);
}

/**
 * @brief 设置眼睛状态
 * @param state NORMAL(睁开) 或 CLOSED(闭合)
 */
void Eye::set_state(State state)
{
    this->state_ = state;
    this->animating_ = false;
    this->dirty_ = true;
    this->frame_ = 0;

    this->close_percent_ = (state == NORMAL) ? 0 : 100;
}

/**
 * @brief 更新眼睛状态（眨眼动画）
 * 使用三次方缓动曲线实现平滑的眨眼效果
 * @return true需要重绘, false无需重绘
 */
bool Eye::update()
{
    bool need_draw = this->dirty_;

    if (this->animating_)
    {
        if (this->state_ == NORMAL)
        {
            // 闭眼动画：使用三次方缓动（快速闭合）
            uint8_t f = this->frame_;
            uint16_t f3 = f * f * f;
            uint16_t denom = CLOSING_FRAMES * CLOSING_FRAMES * CLOSING_FRAMES;
            this->close_percent_ = (uint8_t)((f3 * 100 + denom / 2) / denom);
            this->frame_++;
            if (this->frame_ > CLOSING_FRAMES)
            {
                this->close_percent_ = 100;
                this->state_ = CLOSED;
                this->animating_ = false;
            }
        }
        else
        {
            // 睁眼动画：使用三次方缓动（缓慢打开）
            uint8_t f = OPENING_FRAMES - this->frame_;
            uint16_t f3 = f * f * f;
            uint16_t denom = OPENING_FRAMES * OPENING_FRAMES * OPENING_FRAMES;
            this->close_percent_ = (uint8_t)((f3 * 100 + denom / 2) / denom);
            this->frame_++;
            if (this->frame_ > OPENING_FRAMES)
            {
                this->close_percent_ = 0;
                this->state_ = NORMAL;
                this->animating_ = false;
            }
        }
        need_draw = true;
    }
    else if (this->state_ == CLOSED && this->blink_enabled_)
    {
        // 控制闭眼时长
        this->frame_++;
        if (this->frame_ >= CLOSED_FRAMES)
        {
            this->animating_ = true;
            this->frame_ = 0;
            this->dirty_ = true;
        }
        need_draw = true;
    }

    this->dirty_ = false;
    return need_draw;
}

/**
 * @brief 绘制眼睛
 * @param u8g2 u8g2显示驱动上下文
 */
void Eye::draw(u8g2_t* u8g2) const
{
    int16_t offset_w_pct = 100;
    int16_t offset_h_pct = 100;

    // 根据水平偏移调整宽度缩放（产生立体效果）
    if (this->offset_x_ != 0)
    {
        int8_t side = this->config_.x < this->screen_w_ / 2 ? 1 : -1;
        offset_w_pct = 100 + this->offset_x_ * 7 * side / 6;
    }

    // 根据垂直偏移调整高度缩放
    if (this->offset_y_ != 0)
    {
        offset_h_pct = 100 + this->offset_y_;
    }

    // 计算实际尺寸和位置
    int16_t cx = this->config_.x + this->offset_x_;
    int16_t cy = this->config_.y + this->offset_y_;
    uint8_t w = (uint8_t)((this->config_.width * this->width_scale_ * offset_w_pct + 5000) / 10000);
    uint8_t h = (uint8_t)((this->config_.height * this->height_scale_ * offset_h_pct + 5000) / 10000);
    int16_t x = cx - w / 2;
    int16_t y = cy - h / 2;

    // 屏幕边界裁剪
    int16_t clip_w = w;
    int16_t clip_h = h;
    if (x < 0) { clip_w += x; x = 0; }
    if (x + clip_w > this->screen_w_) clip_w = this->screen_w_ - x;
    if (y < 0) { clip_h += y; y = 0; }
    if (y + clip_h > this->screen_h_) clip_h = this->screen_h_ - y;

    if (clip_w <= 0 || clip_h <= 0) return;
    w = (uint8_t)clip_w;
    h = (uint8_t)clip_h;

    u8g2_SetDrawColor(u8g2, 1);

    if (this->animating_)
    {
        // 眨眼动画：眼睛逐渐闭合/睁开
        int16_t cy_offset = (int16_t)((h * this->close_percent_ + 300) / 600);
        int16_t cy_trans = cy + cy_offset;
        uint8_t visible_h = (uint8_t)((h * (100 - this->close_percent_) + 50) / 100);
        uint8_t radius = (uint8_t)((this->config_.radius * (100 - this->close_percent_) + this->close_percent_ + 50) / 100);
        if (radius < 1) radius = 1;

        if (visible_h < 3)
        {
            // 接近完全闭合，绘制横线
            uint8_t line_h = 3;
            int16_t line_y = cy_trans - line_h / 2;
            if (line_y < 0) line_y = 0;
            if (line_y + line_h > this->screen_h_) line_y = this->screen_h_ - line_h;
            u8g2_DrawRBox(u8g2, x, line_y, w, line_h, 1);
        }
        else
        {
            // 绘制可见部分，保持中心对齐
            int16_t visible_y = cy_trans - visible_h / 2;
            if (visible_y < 0) { visible_h += visible_y; visible_y = 0; }
            if (visible_y + visible_h > this->screen_h_) visible_h = this->screen_h_ - (uint8_t)visible_y;
            if (radius > visible_h / 2) radius = visible_h / 2;
            if (visible_h > 0) u8g2_DrawRBox(u8g2, x, visible_y, w, visible_h, radius);
        }
    }
    else if (this->state_ == CLOSED)
    {
        // 完全闭合状态，绘制横线
        int16_t cy_closed = cy + h / 6;
        uint8_t line_h = 3;
        int16_t line_y = cy_closed - line_h / 2;
        if (line_y < 0) line_y = 0;
        if (line_y + line_h > this->screen_h_) line_y = this->screen_h_ - line_h;
        u8g2_DrawRBox(u8g2, x, line_y, w, line_h, 1);
    }
    else if (this->state_ == NORMAL)
    {
        // 正常睁开状态，绘制圆角矩形
        u8g2_DrawRBox(u8g2, x, y, w, h, this->config_.radius);
    }
}


/**
 * @brief BaseFace构造函数
 * @param left_eye 左眼指针
 * @param right_eye 右眼指针
 * @param screen_w 屏幕宽度
 * @param screen_h 屏幕高度
 */
BaseFace::BaseFace(Eye* left_eye, Eye* right_eye, uint8_t screen_w, uint8_t screen_h)
    : left_eye_(left_eye)
    , right_eye_(right_eye)
    , screen_w_(screen_w)
    , screen_h_(screen_h)
    , blink_timer_(0)
    , blink_interval_(150)
{}

/**
 * @brief 眨眼控制函数
 * 在随机间隔后触发双眼同步眨眼
 */
void BaseFace::blink_()
{
    this->blink_timer_++;
    if (this->blink_timer_ >= this->blink_interval_ && this->left_eye_->is_idle() && this->right_eye_->is_idle())
    {
        this->left_eye_->blink();
        this->right_eye_->blink();
        this->blink_timer_ = 0;
        this->blink_interval_ = (uint16_t)(BLINK_MIN_FRAMES + (esp_random() % BLINK_RAND_FRAMES));
    }
}

/**
 * @brief 重置面部状态
 */
void BaseFace::reset()
{
    this->blink_timer_ = 0;
    this->blink_interval_ = 150;
    this->left_eye_->reset();
    this->right_eye_->reset();
}


/**
 * @brief IdleFace构造函数 - 空闲表情
 * 
 * 设计意图：
 * 最基础的表情状态，代表设备处于空闲等待状态。
 * 仅包含双眼和自动眨眼功能，无其他动画效果。
 */
IdleFace::IdleFace(Eye* left_eye, Eye* right_eye, uint8_t screen_w, uint8_t screen_h)
    : BaseFace(left_eye, right_eye, screen_w, screen_h)
{}

/**
 * @brief 更新空闲状态
 * 
 * 计算过程：
 * 1. 调用基类blink_()方法，控制眨眼时机（随机间隔50~150帧）
 * 2. 更新左右眼状态，获取是否需要重绘
 * 
 * @return true需要重绘, false无需重绘
 */
bool IdleFace::update()
{
    // 触发眨眼逻辑：每隔随机时间（50~150帧）同步眨眼
    this->blink_();
    
    // 更新双眼状态，检查是否需要重绘
    bool left_need = this->left_eye_->update();
    bool right_need = this->right_eye_->update();
    
    return left_need || right_need;
}

/**
 * @brief 重置空闲表情状态
 * 
 * 状态初始化：
 * - 双眼设为NORMAL（睁开）状态
 * - 启用眨眼功能
 */
void IdleFace::reset()
{
    // 调用基类重置计时器和双眼基础状态
    BaseFace::reset();
    
    // 设置眼睛为正常睁开状态
    this->left_eye_->set_state(Eye::NORMAL);
    this->right_eye_->set_state(Eye::NORMAL);
    
    // 启用眨眼功能（空闲状态需要眨眼）
    this->left_eye_->set_blink_enabled(true);
    this->right_eye_->set_blink_enabled(true);
}

/**
 * @brief 绘制空闲表情
 * 
 * 绘制内容：仅绘制双眼，无其他装饰元素
 * @param u8g2 u8g2显示驱动上下文
 */
void IdleFace::draw(u8g2_t* u8g2)
{
    this->left_eye_->draw(u8g2);
    this->right_eye_->draw(u8g2);
}


/**
 * @brief ScanFace构造函数 - 扫描表情
 * 
 * 设计意图：
 * 模拟设备"观察"周围环境的状态（如扫描网络、检测物体等）。
 * 眼睛会随机移动，产生好奇、探索的视觉效果。
 * 
 * 成员变量说明：
 * - max_look_x_/max_look_y_: X/Y方向最大移动范围（步长单位）
 * - look_timer_x_/look_timer_y_: 当前移动计时器
 * - look_interval_x_/look_interval_y_: 下次改变方向前的等待帧数
 * - look_offset_x_/look_offset_y_: 当前偏移量（步长单位）
 * - target_offset_x_/target_offset_y_: 目标偏移量（步长单位）
 */
ScanFace::ScanFace(Eye* left_eye, Eye* right_eye, uint8_t screen_w, uint8_t screen_h)
    : BaseFace(left_eye, right_eye, screen_w, screen_h)
    , max_look_x_(0)
    , max_look_y_(0)
    , look_timer_x_(0)
    , look_interval_x_(0)
    , look_offset_x_(0)
    , target_offset_x_(0)
    , look_timer_y_(0)
    , look_interval_y_(0)
    , look_offset_y_(0)
    , target_offset_y_(0)
{
    const Eye::Config& left_eye_conf = left_eye->config();
    const Eye::Config& right_eye_conf = right_eye->config();

    // ========== X方向最大移动范围计算 ==========
    // left_max_x: 左眼左边界到屏幕左边缘的距离（预留4像素安全边距）
    int16_t left_max_x = left_eye_conf.x - left_eye_conf.width / 2 - 4;
    // right_max_x: 右眼右边界到屏幕右边缘的距离（预留4像素安全边距）
    int16_t right_max_x = screen_w - right_eye_conf.x - right_eye_conf.width / 2 - 4;
    // 取两者最小值，除以6得到步长单位的最大范围（步长放大系数为6）
    this->max_look_x_ = (uint8_t)(std::min(left_max_x, right_max_x) / 6);
    if (this->max_look_x_ < 1) this->max_look_x_ = 1;  // 至少允许1步移动

    // ========== Y方向最大移动范围计算 ==========
    // top_max_y: 眼睛上边界到屏幕顶部的距离（预留4像素安全边距）
    int16_t top_max_y = left_eye_conf.y - left_eye_conf.height / 2 - 4;
    // bot_max_y: 眼睛下边界到屏幕底部的距离（预留4像素安全边距）
    int16_t bot_max_y = screen_h - left_eye_conf.y - left_eye_conf.height / 2 - 4;
    // 取两者最小值，除以4得到步长单位的最大范围（步长放大系数为4）
    this->max_look_y_ = (uint8_t)(std::min(top_max_y, bot_max_y) / 4);
    if (this->max_look_y_ < 1) this->max_look_y_ = 1;  // 至少允许1步移动
}

/**
 * @brief 更新扫描状态
 * 
 * 设计意图：
 * 通过独立控制X/Y方向的随机移动，模拟自然的眼球运动。
 * X/Y方向使用独立计时器，产生非同步的移动效果，更具真实感。
 * 
 * 计算过程：
 * 1. 调用blink_()维持眨眼功能
 * 2. X方向：每隔随机间隔(50~150帧)生成新目标位置，逐帧平滑移动
 * 3. Y方向：同理
 * 4. 步长放大：X方向×6，Y方向×4，转换为实际像素偏移
 * 
 * @return true需要重绘, false无需重绘
 */
bool ScanFace::update()
{
    // 保持眨眼功能
    this->blink_();

    // ========== X方向随机移动逻辑 ==========
    this->look_timer_x_++;
    if (this->look_timer_x_ >= this->look_interval_x_)
    {
        // 生成随机目标位置：范围 [-max_look_x_, max_look_x_]
        uint8_t range = this->max_look_x_ * 2 + 1;
        this->target_offset_x_ = (int8_t)(esp_random() % range) - (int8_t)this->max_look_x_;
        this->look_timer_x_ = 0;
        // 设置下次改变方向的等待时间（50~150帧）
        this->look_interval_x_ = (uint16_t)(LOOK_MIN_FRAMES + (esp_random() % LOOK_RAND_FRAMES));
    }

    // 平滑移动到目标位置（每帧移动1步长单位）
    int8_t prev_look_x = this->look_offset_x_;
    if (this->look_offset_x_ < this->target_offset_x_) this->look_offset_x_++;
    else if (this->look_offset_x_ > this->target_offset_x_) this->look_offset_x_--;

    // 仅在偏移量变化时更新眼睛（避免冗余操作）
    if (this->look_offset_x_ != prev_look_x)
    {
        // 步长放大×6，转换为实际像素偏移
        this->left_eye_->set_offset_x(this->look_offset_x_ * 6);
        this->right_eye_->set_offset_x(this->look_offset_x_ * 6);
    }

    // ========== Y方向随机移动逻辑（与X方向独立）==========
    this->look_timer_y_++;
    if (this->look_timer_y_ >= this->look_interval_y_)
    {
        // 生成随机目标位置：范围 [-max_look_y_, max_look_y_]
        uint8_t range = this->max_look_y_ * 2 + 1;
        this->target_offset_y_ = (int8_t)(esp_random() % range) - (int8_t)this->max_look_y_;
        this->look_timer_y_ = 0;
        // 设置下次改变方向的等待时间（50~150帧）
        this->look_interval_y_ = (uint16_t)(LOOK_MIN_FRAMES + (esp_random() % LOOK_RAND_FRAMES));
    }

    // 平滑移动到目标位置（每帧移动1步长单位）
    int8_t prev_look_y = this->look_offset_y_;
    if (this->look_offset_y_ < this->target_offset_y_) this->look_offset_y_++;
    else if (this->look_offset_y_ > this->target_offset_y_) this->look_offset_y_--;

    // 仅在偏移量变化时更新眼睛
    if (this->look_offset_y_ != prev_look_y)
    {
        // 步长放大×4，转换为实际像素偏移
        this->left_eye_->set_offset_y(this->look_offset_y_ * 4);
        this->right_eye_->set_offset_y(this->look_offset_y_ * 4);
    }

    // 更新双眼状态
    bool left_need = this->left_eye_->update();
    bool right_need = this->right_eye_->update();
    return left_need || right_need;
}

/**
 * @brief 重置扫描表情状态
 * 
 * 状态初始化：
 * - 双眼设为NORMAL状态
 * - 启用眨眼
 * - 重置X/Y方向计时器和偏移量为初始值
 * - X方向初始间隔50帧，Y方向初始间隔80帧（不同步）
 */
void ScanFace::reset()
{
    BaseFace::reset();
    this->left_eye_->set_state(Eye::NORMAL);
    this->right_eye_->set_state(Eye::NORMAL);
    this->left_eye_->set_blink_enabled(true);
    this->right_eye_->set_blink_enabled(true);

    // X方向状态重置
    this->look_timer_x_ = 0;
    this->look_interval_x_ = 50;  // 初始等待50帧
    this->look_offset_x_ = 0;
    this->target_offset_x_ = 0;
    
    // Y方向状态重置（初始间隔与X不同，产生异步效果）
    this->look_timer_y_ = 0;
    this->look_interval_y_ = 80;  // 初始等待80帧
    this->look_offset_y_ = 0;
    this->target_offset_y_ = 0;
}

/**
 * @brief 绘制扫描表情
 * @param u8g2 u8g2显示驱动上下文
 */
void ScanFace::draw(u8g2_t* u8g2)
{
    this->left_eye_->draw(u8g2);
    this->right_eye_->draw(u8g2);
}


/**
 * @brief SleepFace构造函数 - 睡眠表情
 * 
 * 设计意图：
 * 模拟设备"休眠"状态，包含多种同步动画效果：
 * 1. 呼吸动画：眼睛宽度随呼吸节奏变化
 * 2. 口水效果：从嘴巴滴落的口水
 * 3. Z字母动画：表示打鼾/睡眠的视觉符号
 * 
 * 成员变量说明：
 * - breath_frame_: 当前呼吸帧计数器（0~119）
 * - breath_scale_: 眼睛宽度缩放比例（90~110%）
 * - droplet_len_: 口水长度（1~6像素）
 */
SleepFace::SleepFace(Eye* left_eye, Eye* right_eye, uint8_t screen_w, uint8_t screen_h)
    : BaseFace(left_eye, right_eye, screen_w, screen_h)
    , breath_frame_(0)
    , breath_scale_(100)
    , droplet_len_(1)
{
}

/**
 * @brief 更新睡眠状态
 * 
 * 设计意图：
 * 实现循环的呼吸动画，所有效果（呼吸、口水、Z字母）都基于同一周期同步变化。
 * 
 * 计算过程详解：
 * 1. 呼吸帧循环：breath_frame_从0递增到BREATH_CYCLE_FRAMES-1(119)后重置
 * 2. 三角波生成：将线性帧转换为0→half→0的对称波形
 * 3. 口水长度计算：基于三角波位置，范围1~6
 * 4. 呼吸缩放计算：基于口水长度，范围90~110%
 * 
 * 动画同步关系：
 * - breath_frame_=0~59: 吸气阶段（口水增长，眼睛变宽）
 * - breath_frame_=60~119: 呼气阶段（口水缩短，眼睛变窄）
 * 
 * @return true需要重绘, false无需重绘
 */
bool SleepFace::update()
{
    // 1. 呼吸帧计数器递增（0~119循环）
    this->breath_frame_++;
    if (this->breath_frame_ >= BREATH_CYCLE_FRAMES) {
        this->breath_frame_ = 0;
    }

    // 2. 生成三角波位置（0→half→0）
    // half = 60，pos范围：0~59~0
    const uint8_t half = BREATH_CYCLE_FRAMES / 2;
    uint8_t pos = this->breath_frame_;
    if (pos >= half) {
        pos = BREATH_CYCLE_FRAMES - 1 - pos;  // 后半周期反转
    }

    // 3. 计算口水长度
    // 公式：droplet_len_ = 1 + pos * 5 / (half - 1)
    // pos=0 → 1, pos=59 → 6（范围1~6）
    this->droplet_len_ = 1 + (uint8_t)(pos * 5 / (half - 1));

    // 4. 计算呼吸缩放
    // 公式：breath_scale_ = 86 + droplet_len_ * 4
    // droplet_len_=1 → 90%, droplet_len_=6 → 110%（范围90~110%）
    this->breath_scale_ = 86 + this->droplet_len_ * 4;
    this->left_eye_->set_width_scale(this->breath_scale_);
    this->right_eye_->set_width_scale(this->breath_scale_);

    // 更新双眼状态
    bool left_need = this->left_eye_->update();
    bool right_need = this->right_eye_->update();
    return left_need || right_need;
}

/**
 * @brief 重置睡眠表情状态
 * 
 * 状态初始化：
 * - 双眼设为CLOSED状态（闭眼睡觉）
 * - 禁用眨眼（睡眠时不眨眼）
 * - 重置呼吸帧、缩放和口水长度到初始值
 */
void SleepFace::reset()
{
    BaseFace::reset();
    
    // 睡眠状态眼睛是闭合的
    this->left_eye_->set_state(Eye::CLOSED);
    this->right_eye_->set_state(Eye::CLOSED);
    
    // 睡眠时不需要眨眼
    this->left_eye_->set_blink_enabled(false);
    this->right_eye_->set_blink_enabled(false);
    
    // 重置动画状态
    this->breath_frame_ = 0;
    this->breath_scale_ = 100;
    this->droplet_len_ = 1;
}

/**
 * @brief 绘制睡眠表情
 * 
 * 绘制内容详解：
 * 1. 双眼（闭合状态）
 * 2. 嘴巴（横线）
 * 3. 口水（两列垂直像素，长度随呼吸变化）
 * 4. Z字母（根据口水长度显示1~3个不同大小的Z）
 * 
 * Z字母显示规则：
 * - 小Z(4x6): 始终显示
 * - 中Z(5x7): 口水长度>=3时显示
 * - 大Z(6x10): 口水长度>=5时显示
 * 
 * Z字母偏移逻辑：
 * shift = droplet_len_ - 1，使Z字母随口水伸长向左下方移动
 * 大Z位置固定在屏幕右上边缘
 * 
 * @param u8g2 u8g2显示驱动上下文
 */
void SleepFace::draw(u8g2_t* u8g2)
{
    this->left_eye_->draw(u8g2);
    this->right_eye_->draw(u8g2);

    // 绘制嘴巴（位于屏幕底部中央，长16像素）
    int16_t mouth_y = this->screen_h_ - 6;
    u8g2_DrawHLine(u8g2, this->screen_w_ / 2 - 8, mouth_y, 16);

    // 绘制口水（两列垂直像素，从嘴巴右侧滴落）
    u8g2_DrawVLine(u8g2, this->screen_w_ / 2 + 3, mouth_y + 1, this->droplet_len_);
    u8g2_DrawVLine(u8g2, this->screen_w_ / 2 + 4, mouth_y + 1, this->droplet_len_);

    // Z字母偏移量：随口水长度增加向左下方移动
    // shift=0(短口水)~5(长口水)
    int8_t shift = (int8_t)(this->droplet_len_ - 1);

    // 绘制Z字母：口水越长显示越多Z
    // 小Z（4x6）：始终显示
    u8g2_SetFont(u8g2, u8g2_font_4x6_tr);
    u8g2_DrawStr(u8g2, 107 - shift, 22 + shift, "Z");

    // 中Z（5x7）：口水长度>=3时显示
    if (this->droplet_len_ >= 3) {
        u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
        u8g2_DrawStr(u8g2, 117 - shift, 12 + shift, "Z");
    }

    // 大Z（6x10）：口水长度>=5时显示，位于屏幕右上边缘
    if (this->droplet_len_ >= 5) {
        u8g2_SetFont(u8g2, u8g2_font_6x10_tr);
        u8g2_DrawStr(u8g2, this->screen_w_ - 1 - shift, 3 + shift, "Z");
    }
}


/**
 * @brief AngryFace构造函数
 * 初始化愤怒表情，继承基类行为
 */
AngryFace::AngryFace(Eye* left_eye, Eye* right_eye, uint8_t screen_w, uint8_t screen_h)
    : BaseFace(left_eye, right_eye, screen_w, screen_h)
    , frame_(0)
{}

/**
 * @brief 逐帧更新双眼状态
 * 通过随机眼位偏移模拟愤怒时的眼部抽搐，
 * 右上角#号交替使用大小两种字体模拟缩放
 * @return true 任意眼睛发生改变需要重绘, false 无需重绘
 */
bool AngryFace::update()
{
    this->frame_++;

    this->left_eye_->update();
    this->right_eye_->update();
    
    return true;
}

/**
 * @brief 重置到初始状态
 * 双眼睁开，关闭眨眼，保持全圆显示以形成愤怒感
 */
void AngryFace::reset()
{
    BaseFace::reset();
    this->left_eye_->set_state(Eye::NORMAL);
    this->right_eye_->set_state(Eye::NORMAL);
    this->left_eye_->set_blink_enabled(false);
    this->right_eye_->set_blink_enabled(false);
    this->frame_ = 0;
}

/**
 * @brief 绘制愤怒表情
 * 先渲染双眼，再在两眼正中绘制顶点朝下的等腰三角形（背景色），
 * 擦除眼睛内侧区域，形成倒八字愤怒眉效果，
 * 最后在右上角绘制#号（大/小字体交替，模拟缩放）
 */
void AngryFace::draw(u8g2_t* u8g2)
{
    this->left_eye_->draw(u8g2);
    this->right_eye_->draw(u8g2);

    // 三角形参数
    uint8_t tri_base_length = 120;  // 底边长度(像素)
    uint8_t tri_top_margin = 10;    // 底边距屏幕顶部距离(像素)
    uint8_t tri_height = 30;        // 三角形高度(像素)

    int16_t tri_center_x = this->screen_w_ / 2;  // 居中
    int16_t tri_base_y = tri_top_margin + (this->frame_ % 15 < 7 ? 0 : -1);  // 与#号同频微抖
    int16_t tri_tip_y = tri_base_y + tri_height;

    u8g2_SetDrawColor(u8g2, 0);

    // 逐行绘制水平线段填充三角形
    for (int16_t y = tri_base_y; y <= tri_tip_y; y++) {
        int16_t row_width = (int16_t)((tri_tip_y - y) * tri_base_length) / tri_height;
        int16_t x_start = tri_center_x - row_width / 2;
        int16_t x_end = tri_center_x + row_width / 2;
        u8g2_DrawHLine(u8g2, x_start, y, x_end - x_start + 1);
    }

    u8g2_SetDrawColor(u8g2, 1);

    // 右上角#号：每15帧在大/小字体间切换，同一中心点对齐，模拟缩放
    // 大字体6x10 中心x=124 y≈5，小字体4x6 中心x=124 y≈5
    if (this->frame_ % 15 < 7) {
        u8g2_SetFont(u8g2, u8g2_font_6x10_tr);
        u8g2_DrawStr(u8g2, this->screen_w_ - 7, 10, "#");
    } else {
        u8g2_SetFont(u8g2, u8g2_font_4x6_tr);
        u8g2_DrawStr(u8g2, this->screen_w_ - 6, 8, "#");
    }
}


/**
 * @brief HappyFace构造函数 - 开心表情
 *
 * 设计意图（参考Lottie动画"开心-笑眼"）：
 * 模拟设备"开心/高兴"状态，包含以下动画效果：
 * 1. 弯月笑眼：用弧线代替普通矩形眼睛，形成弯弯的笑眼
 * 2. 眼睛呼吸缩放：笑眼宽度缓慢变化，模拟开心时的"眯眼"效果
 * 3. 星光粒子：四周弹出闪烁的小星星装饰，循环出现
 * 4. 轻微摇摆：整体画面有微小的左右晃动感
 *
 * Lottie原始动画特征：
 * - 眼睛缩放: 22% → 29% → 22% (约5帧内完成缩放)
 * - 眼睛旋转: ±8° 来回摇摆
 * - 3组装饰粒子: 分别在不同时间点弹出、放大、消失
 * - 每组粒子持续约12~15帧，粒子间有6帧间隔
 */
HappyFace::HappyFace(Eye* left_eye, Eye* right_eye, uint8_t screen_w, uint8_t screen_h)
    : BaseFace(left_eye, right_eye, screen_w, screen_h)
    , frame_(0)
    , eye_scale_(80)
{
    // 初始化4个星光装饰粒子
    // 布局：左右两侧对称分布，模拟Lottie中左右两组装饰
    sparkles_[0] = { 10, 12, 0, 0, 0, false };   // 左上
    sparkles_[1] = { 20, 48, 0, 0, 6, false };    // 左下
    sparkles_[2] = { 108, 10, 0, 0, 12, false };  // 右上
    sparkles_[3] = { 118, 44, 0, 0, 18, false };  // 右下
}

/**
 * @brief 更新开心表情状态
 *
 * 动画周期: 100帧 (对应Lottie的100帧@25fps = 4秒)
 *
 * 计算过程：
 * 1. 帧计数器递增，到100帧后重置（循环播放）
 * 2. 笑眼缩放：使用三角波生成 80→100→80 的平滑变化
 *    - 对应Lottie中22%→29%→22%的缩放比例
 *    - 每20帧完成一次缩放周期，共做5次
 * 3. 星光粒子：update_sparkles_()管理粒子的生命周期
 *
 * @return true需要重绘, false无需重绘
 */
bool HappyFace::update()
{
    this->frame_++;
    if (this->frame_ >= 100) {
        this->frame_ = 0;
    }

    // === 笑眼缩放动画 ===
    // 将100帧分为5个周期，每周期20帧
    // 周期内用三角波: 0→10→0 对应 scale 80→100→80
    uint8_t cycle_pos = this->frame_ % 20;
    uint8_t tri;
    if (cycle_pos <= 10) {
        tri = cycle_pos;        // 上升: 0→10
    } else {
        tri = 20 - cycle_pos;   // 下降: 10→0
    }
    // 映射: tri(0~10) → eye_scale_(80~100), 步长=2
    this->eye_scale_ = 80 + tri * 2;

    // 设置双眼缩放（宽度和高度同步变化）
    this->left_eye_->set_width_scale(this->eye_scale_);
    this->right_eye_->set_width_scale(this->eye_scale_);
    this->left_eye_->set_height_scale(this->eye_scale_);
    this->right_eye_->set_height_scale(this->eye_scale_);

    // === 更新星光装饰粒子 ===
    this->update_sparkles_();

    // 更新双眼状态
    bool left_need = this->left_eye_->update();
    bool right_need = this->right_eye_->update();
    return left_need || right_need || true;  // 粒子动画始终需要重绘
}

/**
 * @brief 更新星光粒子生命周期
 *
 * 粒子动画参考Lottie中3个装饰元素的行为：
 * - 从0放大到27%→缩小到10%→消失 (约12~15帧)
 * - 3个粒子之间有6帧的错开延迟
 * - 粒子同时向上方飘动
 *
 * 本实现将每个粒子简化为4个阶段:
 * Phase 0: 等待 (delay帧后才开始)
 * Phase 1: 从小到大 (4帧, size 0→4)
 * Phase 2: 保持显示 (4帧, size=4)
 * Phase 3: 从大到小 (4帧, size 4→0)
 * 总计12帧后重置，等待下一波
 */
void HappyFace::update_sparkles_()
{
    // 每25帧重置一波粒子 (模拟Lottie中约每25帧弹出一波)
    uint16_t wave = this->frame_ % 25;

    for (uint8_t i = 0; i < SPARKLE_COUNT; i++)
    {
        Sparkle& sp = this->sparkles_[i];

        // 检查是否到了这一波的出场时间
        if (wave == 0) {
            sp.active = false;
            sp.phase = 0;
        }

        // 延迟后激活
        if (wave == sp.delay % 25 && wave < 6) {
            sp.active = true;
            sp.phase = 0;
        }

        if (!sp.active) continue;

        sp.phase++;

        if (sp.phase <= 4) {
            // Phase 1: 从小到大
            sp.size = sp.phase;  // 1,2,3,4
        }
        else if (sp.phase <= 8) {
            // Phase 2: 保持
            sp.size = 4;
        }
        else if (sp.phase <= 12) {
            // Phase 3: 缩小消失
            sp.size = 12 - sp.phase;  // 3,2,1,0
        }
        else {
            // 结束
            sp.active = false;
            sp.size = 0;
        }
    }
}

/**
 * @brief 绘制单个星光粒子
 *
 * 用4条对角线交叉形成星形:
 *      *
 *    * + *
 *      *
 * 根据size控制线段长度(1~4像素)
 */
void HappyFace::draw_sparkle_(u8g2_t* u8g2, const Sparkle& sp) const
{
    if (!sp.active || sp.size == 0) return;

    uint8_t s = sp.size;
    // 十字 + 对角线 = 星形
    u8g2_DrawPixel(u8g2, sp.x, sp.y);
    if (s >= 2) {
        // 十字短线
        u8g2_DrawHLine(u8g2, sp.x - 1, sp.y, 3);
        u8g2_DrawVLine(u8g2, sp.x, sp.y - 1, 3);
    }
    if (s >= 3) {
        // 对角线
        u8g2_DrawPixel(u8g2, sp.x - 1, sp.y - 1);
        u8g2_DrawPixel(u8g2, sp.x + 1, sp.y - 1);
        u8g2_DrawPixel(u8g2, sp.x - 1, sp.y + 1);
        u8g2_DrawPixel(u8g2, sp.x + 1, sp.y + 1);
    }
    if (s >= 4) {
        // 外圈扩展
        u8g2_DrawHLine(u8g2, sp.x - 2, sp.y, 5);
        u8g2_DrawVLine(u8g2, sp.x, sp.y - 2, 5);
        u8g2_DrawPixel(u8g2, sp.x - 2, sp.y - 2);
        u8g2_DrawPixel(u8g2, sp.x + 2, sp.y - 2);
        u8g2_DrawPixel(u8g2, sp.x - 2, sp.y + 2);
        u8g2_DrawPixel(u8g2, sp.x + 2, sp.y + 2);
    }
}

/**
 * @brief 重置开心表情状态
 *
 * 状态初始化：
 * - 双眼设为NORMAL状态（睁开）
 * - 启用眨眼（开心时也眨眼）
 * - 重置动画帧和缩放
 */
void HappyFace::reset()
{
    BaseFace::reset();
    this->left_eye_->set_state(Eye::NORMAL);
    this->right_eye_->set_state(Eye::NORMAL);
    this->left_eye_->set_blink_enabled(true);
    this->right_eye_->set_blink_enabled(true);

    this->frame_ = 0;
    this->eye_scale_ = 80;

    // 重置所有粒子
    for (uint8_t i = 0; i < SPARKLE_COUNT; i++) {
        sparkles_[i].active = false;
        sparkles_[i].phase = 0;
        sparkles_[i].size = 0;
    }
}

/**
 * @brief 绘制开心表情
 *
 * 绘制内容（参考Lottie"开心-笑眼"动画）：
 * 1. 双眼：使用Eye类绘制，已通过缩放模拟笑眼的眯眯效果
 * 2. 笑脸嘴巴：绘制一个上弯的弧线，形成微笑嘴型
 * 3. 腮红：两颊处的小圆点，增加可爱感
 * 4. 星光装饰：4个闪烁的星形粒子分布在四角
 * 5. 微小摇摆：通过frame_驱动的像素级偏移模拟轻微晃动
 *
 * @param u8g2 u8g2显示驱动上下文
 */
void HappyFace::draw(u8g2_t* u8g2)
{
    // 轻微左右摇摆偏移 (模拟Lottie中±8°的旋转，OLED上简化为1~2像素)
    int8_t sway = 0;
    uint8_t sway_pos = this->frame_ % 26;
    if (sway_pos < 13) {
        sway = (sway_pos < 7) ? 1 : 0;
    } else {
        sway = (sway_pos < 20) ? -1 : 0;
    }

    // 绘制双眼 (带缩放和微摇摆)
    this->left_eye_->set_offset_x(sway);
    this->right_eye_->set_offset_x(sway);
    this->left_eye_->draw(u8g2);
    this->right_eye_->draw(u8g2);

    // === 绘制微笑嘴巴 ===
    // 微笑弧线：中间短（最高位置），向两侧延伸并逐渐下降，嘴角上扬
    // 视觉效果:   --     ← 中心短线（最上方）
    //            -   -   ← 两侧下降
    //           .     .  ← 嘴角两端点（最低位置）
    u8g2_SetDrawColor(u8g2, 1);

    int16_t mouth_cx = this->screen_w_ / 2;
    int16_t mouth_y = this->screen_h_ - 10;

    // 第1行(顶部): 中心短线（最窄处）
    u8g2_DrawHLine(u8g2, mouth_cx - 6 + sway, mouth_y +2, 12);
    // 第2行(中部): 向两侧展开
    u8g2_DrawHLine(u8g2, mouth_cx - 9 + sway, mouth_y + 1, 18);
    // 第3行(底部): 最宽，两端上扬的嘴角
    u8g2_DrawHLine(u8g2, mouth_cx - 11 + sway, mouth_y , 22);

    // === 绘制腮红 ===
    // 左腮红 (3x2像素小椭圆)
    u8g2_DrawPixel(u8g2, 14 + sway, 40);
    u8g2_DrawPixel(u8g2, 15 + sway, 41);
    u8g2_DrawPixel(u8g2, 16 + sway, 40);

    // 右腮红
    u8g2_DrawPixel(u8g2, 111 + sway, 40);
    u8g2_DrawPixel(u8g2, 112 + sway, 41);
    u8g2_DrawPixel(u8g2, 113 + sway, 40);

    // === 绘制星光装饰粒子 ===
    for (uint8_t i = 0; i < SPARKLE_COUNT; i++) {
        this->draw_sparkle_(u8g2, this->sparkles_[i]);
    }
}


/**
 * @brief FaceController构造函数 - 面部控制器
 * 管理多个表情状态的切换和显示
 * @param u8g2 u8g2显示驱动上下文
 * @param eye_left_conf 左眼配置
 * @param eye_right_conf 右眼配置
 * @param screen_w 屏幕宽度
 * @param screen_h 屏幕高度
 */
FaceController::FaceController(u8g2_t* u8g2, const Eye::Config &eye_left_conf, const Eye::Config &eye_right_conf, uint8_t screen_w, uint8_t screen_h)
    : u8g2_(u8g2)
    , eye_left_(new Eye(eye_left_conf, screen_w, screen_h))
    , eye_right_(new Eye(eye_right_conf, screen_w, screen_h))
    , current_face_(nullptr)
{
    // 创建所有表情实例
    this->face_map_[IDLE] = new IdleFace(this->eye_left_, this->eye_right_, screen_w, screen_h);
    this->face_map_[SCAN] = new ScanFace(this->eye_left_, this->eye_right_, screen_w, screen_h);
    this->face_map_[SLEEP] = new SleepFace(this->eye_left_, this->eye_right_, screen_w, screen_h);
    this->face_map_[ANGRY] = new AngryFace(this->eye_left_, this->eye_right_, screen_w, screen_h);
    this->face_map_[HAPPY] = new HappyFace(this->eye_left_, this->eye_right_, screen_w, screen_h);

    // 默认使用空闲表情
    this->current_face_ = this->face_map_[IDLE];
    this->current_face_->reset();

    // 初始化显示
    u8g2_ClearBuffer(this->u8g2_);
    this->current_face_->draw(this->u8g2_);
    u8g2_SendBuffer(this->u8g2_);
}

/**
 * @brief 更新面部显示
 * 如果需要重绘，则刷新显示缓冲区
 */
void FaceController::update()
{
    if (this->current_face_->update())
    {
        u8g2_ClearBuffer(this->u8g2_);
        this->current_face_->draw(this->u8g2_);
        u8g2_SendBuffer(this->u8g2_);
    }
}

/**
 * @brief 切换表情
 * @param type 目标表情类型
 * @return ESP_OK成功, ESP_ERR_INVALID_ARG无效参数
 */
esp_err_t FaceController::switch_face(face_type_t type)
{
    if (type >= FACE_TYPE_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }

    BaseFace* target = this->face_map_[type];
    if (this->current_face_ != target) {
        this->current_face_ = target;
        this->current_face_->reset();
    }

    return ESP_OK;
}