#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "soc/gpio_num.h"
#include "hal/i2c_types.h"


#define ENABLE_WATCHDOG
#define ENABLE_DISPLAY
#define ENABLE_REPL_CONSOLE

#define LED_GPIO GPIO_NUM_8


/* ================= 显示相关 ================= */

#define I2C_SDA_PIN GPIO_NUM_5
#define I2C_SCL_PIN GPIO_NUM_10
#define I2C_FREQ 400000
#define I2C_PORT I2C_NUM_0

#define LCD_I2C_ADDR 0x3C
#define LCD_WIDTH  128
#define LCD_HEIGHT 64


/* ================= 板间通讯协议 ================= */

#define MAX_CMDLINE_SIZE 64
#define MAX_CMDLINE_ARGS 8

#define BOARD_MAGIC_0       0x05
#define BOARD_MAGIC_1       0xC8
#define BOARD_END_0         0x04
#define BOARD_END_1         0x00

#define BOARD_UART_PORT     UART_NUM_0

#define BOARD_UART_RX_PIN GPIO_NUM_20
#define BOARD_UART_TX_PIN GPIO_NUM_21
#define BOARD_UART_BAUD_RATE 115200

#define BOARD_RX_BUF_SIZE   256
#define BOARD_TX_BUF_SIZE   256

/* ================= 唤醒协议 ================= */
#define WAKEUP_MAGIC        0xA5
#define WAKEUP_TYPE_CMD     0x01
#define WAKEUP_TYPE_EVENT   0x04

#define WAKEUP_UART_PORT    UART_NUM_1

#define WAKEUP_UART_RX_PIN GPIO_NUM_6
#define WAKEUP_UART_TX_PIN GPIO_NUM_7
#define WAKEUP_UART_BAUD_RATE 115200

#define WAKEUP_RX_BUF_SIZE  512
#define WAKEUP_TX_BUF_SIZE  256

/* ================= 舵机参数 ================= */
#define SERVO_MIN_US        500
#define SERVO_MAX_US        2500
#define SERVO_FREQ_HZ       50
