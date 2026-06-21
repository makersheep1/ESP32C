项目概览
这是一个 ESP32-C3 面部表情机器人项目，核心功能是通过 OLED 显示屏 + 双舵机 实现一个可交互的卡通角色。设备能显示 4 种情绪表情，控制 2 个舵机转动（模拟头部/嘴部动作），并通过两条 UART 通道与外部通信。

一、启动执行链路

app_main() [main.cpp:25]
│
├── 1. 看门狗初始化（可选，2秒超时）
├── 2. LED GPIO 初始化（GPIO8，主循环中闪烁心跳）
├── 3. display_init() ──────────────────────────────┐
│     ├── I2C 配置 (SDA=GPIO5, SCL=GPIO10, 400kHz) │
│     ├── u8g2 初始化 SSD1306 128×64 OLED          │
│     └── new FaceController(...)                   │
│           ├── 创建左眼 Eye(32×36, 位置40,32)      │
│           ├── 创建右眼 Eye(32×36, 位置88,32)      │
│           └── 创建4个Face对象存入 face_map_[4]     │ ← Display模块
│
├── 4. g_servo_controller->init() ──────────────────┐
│     └── 初始化2路舵机 (GPIO3, GPIO4)              │ ← Servo模块
│
├── 5. littlefs_init() ── 挂载 LittleFS 文件系统
├── 6. lua_init() ───── 注册 setAngle/setAngleByMS 到 Lua
│
├── 7. board_uart_init() + 创建 board_uart_task ────┐
│     └── 注册REPL命令: setAngle, setAngleByMS,     │
│        switchFace                                 │ ← Protocol模块
├── 8. wakeup_uart_init() + 创建 wakeup_uart_task ──┘
├── 9. 创建 servo_update_task (优先级最高=15)
├── 10. 创建 display_update_task
│
└── 11. 主循环: LED闪烁心跳 (500ms)
二、四大模块详解
模块 1：Display 显示系统 — display.hpp/cpp
这是最复杂的模块，采用多态继承架构：


BaseFace (抽象基类)
├── IdleFace   — 空闲：双眼睁开 + 自动眨眼
├── ScanFace   — 扫描：双眼睁开 + 随机左右/上下看 + 眨眼
├── SleepFace  — 睡眠：闭眼 + 呼吸缩放 + 口水滴落 + Z字母
└── AngryFace  — 愤怒：圆形大眼 + 倒三角愤怒眉 + 闪烁#号

FaceController (控制器)
├── 持有左右两个 Eye 对象
├── face_map_[4] — 4种表情的实例
├── update() — 每帧调用：update → 如果需要重绘 → clear → draw → send
└── switch_face() — 切换表情类型
渲染循环（display.cpp:71 display_update_task）：


每 30ms (≈33FPS):
  current_face_->update()     ← 更新动画状态
  if 需要重绘:
    u8g2_ClearBuffer()        ← 清屏
    current_face_->draw()     ← 重绘所有元素
    u8g2_SendBuffer()         ← 推送到OLED
Eye 眨眼动画（三次方缓动曲线）：


NORMAL → blink()触发 → CLOSING_FRAMES(1帧)快速闭合 → CLOSED_FRAMES(1帧)停留
→ OPENING_FRAMES(2帧)缓慢睁开 → 回到 NORMAL
4种表情的核心差异：

表情	眼睛状态	眨眼	特效
IDLE	睁开	✅ 随机50~150帧	无
SCAN	睁开+随机移动	✅	X方向×6像素步长, Y方向×4像素步长
SLEEP	闭合	❌	呼吸缩放(90%110%), 口水16像素, 1~3个Z
ANGRY	睁开(不眨)	❌	倒三角眉(背景色擦除), 右上角#号大小交替
模块 2：MultiServo 舵机控制 — multi_servo.hpp/cpp

┌─ setAngle(index, angle, speed, easing)  ─── 速度模式(°/s)
│  setAngleByMS(index, angle, ms, easing)  ─── 时间模式(指定毫秒)
│
│  计算 target_step = |角度差| / |每步角度|
│  设置 step.active = true
│  xSemaphoreGive(xServoUpdate) ── 唤醒更新任务
│
└─ servo_update_task (优先级15，最高) ──────────────
     每10ms循环:
       for each servo:
         current_step++
         angle = servo_easing_update(&step) ← 13种缓动函数
         iot_servo_write_angle()            ← 输出PWM
13种缓动曲线：Linear, Quadratic(3), Cubic(3), Sine(3), Bounce(3)

双舵机配置：

舵机0: GPIO3, 60°~210°, 默认135° (可能是头部转动)
舵机1: GPIO4, 0°~50°, 默认0° (可能是嘴部/下巴)
模块 3：Protocol 双通道通信 — protocol.hpp/cpp
通道1：Board UART（UART0, GPIO20/21）

有 两种编译模式（由 ENABLE_REPL_CONSOLE 控制）：


REPL模式 (当前启用):
  接收文本命令行 → esp_console 解析 → 执行:
    • setAngle <index> <angle> <speed> <easing>
    • setAngleByMS <index> <angle> <ms> <easing>
    • switchFace <state>  (0=IDLE, 1=SCAN, 2=SLEEP, 3=ANGRY)
  返回 "OK: cmd" 或 "ERROR: xxx"

二进制协议模式:
  [0x05 0xC8] [type] [sub] [msg_id:2] [len:2] [data...] [0x04 0x00]
  type=2, sub=2: 舵机控制指令 → 解析后调用 setAngle()
  收到后自动回 ACK
通道2：Wake-up UART（UART1, GPIO6/7）


唤醒模块发送 → [0xA5 0x01] [type] [len:2] [id:2] [data...] [checksum]
  type=0x01: 唤醒命令 → 回复 switch_mic 指令
  type=0x04: AIUI事件 → 解析JSON → 提取arg1 → 通知board_uart
模块 4：Lua 脚本引擎 — esp_lua.cpp

-- 运行时可用的 Lua 函数:
setAngle(index, angle, speed, easing_type)    → g_servo_controller->setAngle(...)
setAngleByMS(index, angle, millisecond, type) → g_servo_controller->setAngleByMS(...)
用于通过 Lua 脚本编写自定义的舵机动画序列（存在 LittleFS 文件系统中）。

三、完整数据流 / 执行链路图

外部主控板 ──UART0──→ board_uart_task
                       ├── REPL命令 ──→ setAngle() ──→ 舵机转动
                       │               ──→ switchFace() ──→ 表情切换
                       └── 二进制协议 → 舵机控制 → ACK回复

语音唤醒模块 ──UART1──→ wakeup_uart_task
                         ├── 唤醒命令 → 回复 switch_mic
                         └── AIUI事件 → JSON解析 → board_uart转发

                    ┌── servo_update_task (10ms周期)
                    │   └── 缓动计算 → PWM输出 → 舵机物理转动
                    │
 FreeRTOS 任务 ────├── display_update_task (30ms周期)
                    │   └── Face.update() → draw() → OLED刷新
                    │
                    └── app_main 主循环 (500ms)
                        └── LED心跳闪烁
四、关键设计要点
线程安全：舵机操作通过 xServoLocker 互斥锁保护，xServoUpdate 二进制信号量实现事件驱动（无运动时任务阻塞，不消耗 CPU）
dirty flag 优化：Eye 类用 dirty_ 标记避免每帧重绘，只有状态变化时才刷新 OLED
3D 眼球效果：眼睛偏移时自动调整宽高缩放比例（display.cpp:310），模拟球面透视
三角波合成：SleepFace 的呼吸/口水动画用三角波公式从线性帧号生成对称周期波形（display.cpp:716）
优先级设计：舵机任务优先级=15（最高），确保 PWM 更新实时性；其他任务=10