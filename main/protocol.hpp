#pragma once

#include "driver/gpio.h"
#include "driver/uart.h"
#include "argtable3/argtable3.h"

#include "common.hpp"


/* ================= 对外接口 ================= */

esp_err_t board_uart_init(void);
void board_uart_task(void *arg);

#ifdef ENABLE_REPL_CONSOLE
void board_uart_write(const char *data);
void board_uart_cmd_run(const char *cmd, char *resp);
#else
int board_uart_read(void *data, uint32_t length);
void board_uart_write(uint8_t type, uint8_t sub_type, const uint8_t *data, const size_t size);
#endif

esp_err_t wakeup_uart_init(void);
void wakeup_uart_task(void *arg);
int wakeup_uart_read(void *data, uint32_t length);
void wakeup_uart_write(const char *data);


/* ================= 交互命令 ================= */

#ifdef ENABLE_REPL_CONSOLE

static struct {
    struct arg_int *index;
    struct arg_int *angle;
    struct arg_int *speed;
    struct arg_int *easing;
    struct arg_end *end;
} set_angle_args = {
    .index = arg_int1(NULL, NULL, NULL, NULL),
    .angle = arg_int1(NULL, NULL, NULL, NULL),
    .speed = arg_int1(NULL, NULL, NULL, NULL),
    .easing = arg_int1(NULL, NULL, NULL, NULL),
    .end = arg_end(5)
};

static esp_err_t cmd_set_angle(int argc, char **argv);
esp_err_t register_set_angle(void);

static esp_err_t cmd_set_angle_by_ms(int argc, char **argv);
esp_err_t register_set_angle_by_ms(void);

static struct {
    struct arg_int *state;
    struct arg_end *end;
} switch_face_args = {
    .state = arg_int1(NULL, NULL, NULL, NULL),
    .end = arg_end(2)
};

static esp_err_t cmd_switch_face(int argc, char **argv);
esp_err_t register_switch_face(void);

#endif
