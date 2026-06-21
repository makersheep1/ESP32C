#include <string.h>

#include "esp_timer.h"
#include "esp_console.h"

#include "cJSON.h"

#include "protocol.hpp"
#include "multi_servo.hpp"
#include "display.hpp"


static QueueHandle_t s_board_uart_queue;
static QueueHandle_t s_wakeup_uart_queue;

uint16_t g_message_id = 0;
uint8_t g_wakeup_response[11] = {0};


/* ================= BOARD UART 初始化 ================= */

esp_err_t board_uart_init(void)
{

    uart_config_t cfg = {
        .baud_rate  = BOARD_UART_BAUD_RATE,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_APB,
        .flags = 0,
    };

    uart_param_config(BOARD_UART_PORT, &cfg);

    uart_set_pin(
        BOARD_UART_PORT,
        BOARD_UART_TX_PIN,
        BOARD_UART_RX_PIN,
        UART_PIN_NO_CHANGE,
        UART_PIN_NO_CHANGE
    );

    uart_driver_install(
        BOARD_UART_PORT,
        BOARD_RX_BUF_SIZE,
        BOARD_TX_BUF_SIZE,
        10,
        &s_board_uart_queue,
        0
    );

#ifdef ENABLE_REPL_CONSOLE
    
    esp_console_config_t console_config = {
        .max_cmdline_length = MAX_CMDLINE_SIZE,
        .max_cmdline_args = MAX_CMDLINE_ARGS,
        .heap_alloc_caps = MALLOC_CAP_DEFAULT,
        .hint_color = 0,
        .hint_bold = 0
    };

    ESP_ERROR_CHECK(register_set_angle());
    ESP_ERROR_CHECK(register_set_angle_by_ms());
    ESP_ERROR_CHECK(register_switch_face());
    
    ESP_ERROR_CHECK(esp_console_init(&console_config));

#endif

    return ESP_OK;

}

#ifdef ENABLE_REPL_CONSOLE

void board_uart_task(void *arg)
{

    uart_event_t event;

    char cmd_buffer[MAX_CMDLINE_SIZE + 1];
    char data_buffer[BOARD_RX_BUF_SIZE];
    char resp_buffer[BOARD_TX_BUF_SIZE];

    for (;;)
    {

        if (xQueueReceive(s_board_uart_queue, &event, portMAX_DELAY) == pdFAIL || event.type != UART_DATA) continue;

        size_t length = uart_read_bytes(BOARD_UART_PORT, data_buffer, event.size, 0);

        if (length == 0) continue;

        size_t cmd_idx = 0;

        for (size_t idx = 0; idx < length; ++idx)
        {

            if (cmd_idx >= MAX_CMDLINE_SIZE)
            {
                cmd_idx = 0;
                continue;
            }
            else if (data_buffer[idx] == '\r')
            {
                continue;
            }
            else if (data_buffer[idx] == '\n')
            {

                if (cmd_idx == 0) continue;

                cmd_buffer[cmd_idx] = '\0';

                board_uart_cmd_run(cmd_buffer, resp_buffer);
                board_uart_write(resp_buffer);

                cmd_idx = 0;

            }
            else
            {
                cmd_buffer[cmd_idx++] = data_buffer[idx];
                //board_uart_write(cmd_buffer);
            }

        }

    }

}

void board_uart_write(const char *data)
{
    size_t size = strlen(data);
    uart_write_bytes(BOARD_UART_PORT, data, size);
}

void board_uart_cmd_run(const char *cmd, char *resp)
{
            
    esp_err_t ret = 0;
    esp_err_t err = esp_console_run(cmd, &ret);

    if (err != ESP_OK)
    {
        snprintf(resp, BOARD_TX_BUF_SIZE, "ERROR: %s\n", esp_err_to_name(err));
    }
    else if (ret != ESP_OK)
    {
        snprintf(resp, BOARD_TX_BUF_SIZE, "ERROR: %s\n", esp_err_to_name(ret));
    }
    else
    {
        snprintf(resp, BOARD_TX_BUF_SIZE, "OK: %s\n", cmd);// 直接回显命令，用户可以自行添加逻辑
    }

}

#else

void board_uart_task(void *arg)
{

    uart_event_t event;
    size_t buffered_len;

    uint8_t data_header[8];
    uint8_t data_verify[2];
    uint8_t data_buffer[BOARD_RX_BUF_SIZE];

    uint16_t servo_speed;
    uint16_t servo_angle;

    for (;;) {

        if (xQueueReceive(s_board_uart_queue, &event, portMAX_DELAY) == pdFAIL || event.type != UART_DATA) continue;

        for (;;) {

            if (uart_get_buffered_data_len(BOARD_UART_PORT, &buffered_len) != ESP_OK || buffered_len == 0) break;

            // 魔术字符
            if (board_uart_read(&data_header[0], 1) != 1 || data_header[0] != 0x05) continue;
            if (board_uart_read(&data_header[1], 1) != 1 || data_header[1] != 0xC8) continue;

            // 类型，消息ID，数据体长度
            if (board_uart_read(&data_header[2], 6) != 6) continue;

            uint16_t size = 0;
            memcpy(&size, &data_header[6], 2);

            if (size > BOARD_RX_BUF_SIZE) continue;

            // 数据体
            if (board_uart_read(data_buffer, size) != size) continue;

            // 结束符
            if (board_uart_read(data_verify, 2) != 2 || data_verify[0] != 0x04) continue;

            // ACK暂不处理
            if((data_header[2] & 0x80) != 0) continue;

            // 发送ACK
            uint8_t ackData[10];
            memcpy(ackData, data_header, 8);
            ackData[2] |= 0x80;
            ackData[6] = 0x00;
            ackData[7] = 0x00;
            ackData[8] = 0x04;
            ackData[9] = 0x00;

            // 处理舵机消息
            if(data_header[2] == 2 && data_header[3] == 2 && size == 5)
            {

                memcpy(&servo_speed, &data_buffer[1], 2);
                memcpy(&servo_angle, &data_buffer[3], 2);

                if (data_buffer[0] == 1)
                {
                    g_servo_controller->setAngle(0, servo_angle, servo_speed);
                    uart_write_bytes(BOARD_UART_PORT, ackData, 10);
                }
                else if (data_buffer[0] == 2)
                {
                    g_servo_controller->setAngle(1, servo_angle, servo_speed);
                    uart_write_bytes(BOARD_UART_PORT, ackData, 10);
                }

            }
        }

    }

}

int board_uart_read(void *data, uint32_t length)
{
    return uart_read_bytes(
        BOARD_UART_PORT,
        data,
        length,
        pdMS_TO_TICKS(50)
    );
}

void board_uart_write(uint8_t type, uint8_t sub_type, const uint8_t *data, const size_t size)
{

    if (size > BOARD_RX_BUF_SIZE) return;

    uint8_t data_buffer[BOARD_RX_BUF_SIZE] = {0};

    uint16_t data_length = 10 + size;

    // 魔术字符
    data_buffer[0] = 0x05;
    data_buffer[1] = 0xC8;

    // 消息类型
    data_buffer[2] = type;
    data_buffer[3] = sub_type;

    // 消息ID
    ++g_message_id;
    memcpy(&data_buffer[4], &g_message_id, 2);

    // 消息体
    memcpy(&data_buffer[6], &size, 2);
    memcpy(&data_buffer[8], data, size);

    // 结束符
    data_buffer[data_length - 2] = 0x04;
    data_buffer[data_length - 1] = 0x00;

    uart_write_bytes(BOARD_UART_PORT, data_buffer, data_length);

}

#endif

/* ================= WAKEUP UART 初始化 ================= */

esp_err_t wakeup_uart_init(void)
{

    uart_config_t cfg = {
        .baud_rate  = WAKEUP_UART_BAUD_RATE,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_APB,
        .flags = 0,
    };

    uart_param_config(WAKEUP_UART_PORT, &cfg);

    uart_set_pin(
        WAKEUP_UART_PORT,
        WAKEUP_UART_TX_PIN,
        WAKEUP_UART_RX_PIN,
        UART_PIN_NO_CHANGE,
        UART_PIN_NO_CHANGE
    );

    return uart_driver_install(
        WAKEUP_UART_PORT,
        WAKEUP_RX_BUF_SIZE,
        WAKEUP_TX_BUF_SIZE,
        10,
        &s_wakeup_uart_queue,
        0
    );

}

void wakeup_uart_task(void *arg)
{

    uart_event_t event;
    size_t buffered_len;

    uint8_t data_buffer[WAKEUP_RX_BUF_SIZE];
    char json_buffer[WAKEUP_RX_BUF_SIZE];

    for (;;) {

        if (xQueueReceive(s_wakeup_uart_queue, &event, portMAX_DELAY) == pdFAIL || event.type != UART_DATA) continue;

        while (uart_get_buffered_data_len(WAKEUP_UART_PORT, &buffered_len) == ESP_OK || buffered_len > 0)
        {

            if (wakeup_uart_read(&data_buffer[0], 1) == 0 || data_buffer[0] != 0xA5) continue;
            if (wakeup_uart_read(&data_buffer[1], 1) == 0 || data_buffer[1] != 0x01) continue;
            if (wakeup_uart_read(&data_buffer[2], 5) < 5) continue;

            uint16_t msg_length = data_buffer[3] | data_buffer[4] << 8;

            if (msg_length == 0) continue;

            if (data_buffer[2] == 0x01)
            {

                if (wakeup_uart_read(&data_buffer[7], msg_length + 1) < 5) continue;
                if (g_wakeup_response[0] > 0) continue;

                if (data_buffer[7] == 0xA5 && data_buffer[8] == 0x00 && data_buffer[9] == 0x00 && data_buffer[10] == 0x00)
                {

                    memcpy(g_wakeup_response, data_buffer, 11);
                    g_wakeup_response[2] = 0xFF;

                    wakeup_uart_write("{\"type\":\"switch_mic\", \"content\":{\"mic\": \"mic6_circle\"}}");

                }
                
                continue;

            }
            else if (data_buffer[2] == 0x04)
            {

                if (msg_length > WAKEUP_RX_BUF_SIZE) continue;

                if (wakeup_uart_read(json_buffer, msg_length) < msg_length) continue;
                if (wakeup_uart_read(&data_buffer[10], 1) == 0) continue;

                cJSON *_jsonData = cJSON_ParseWithLength(json_buffer, msg_length);

                if (_jsonData == nullptr) continue;

                cJSON *_type_item = cJSON_GetObjectItem(_jsonData, "type");

                if (_type_item == nullptr || !cJSON_IsString(_type_item) || strcmp(_type_item->valuestring, "aiui_event") != 0)
                {
                    cJSON_Delete(_jsonData);
                    continue;
                }

                cJSON *_content_item = cJSON_GetObjectItem(_jsonData, "content");

                if (!_content_item) {
                    cJSON_Delete(_jsonData);
                    continue;
                }

                cJSON *arg1_item = cJSON_GetObjectItem(_content_item, "arg1");
                if (!arg1_item || !cJSON_IsNumber(arg1_item)) {
                    cJSON_Delete(_jsonData);
                    continue;
                }

                uint8_t weakup_data[2] = {0};
                weakup_data[1] = 0b01 << (uint8_t)arg1_item->valueint;

                char resp[32];
                snprintf(resp, sizeof(resp), "NOTIFY: weakup %d %d", weakup_data[0], weakup_data[1]);

                board_uart_write(resp);

                cJSON_Delete(_jsonData);

            }
            else
            {

                char _data[msg_length] = {0};
                if (wakeup_uart_read(_data, msg_length) < msg_length) continue;
                if (wakeup_uart_read(&data_buffer[10], 1) == 0) continue;
            
            }
        }

    }

}

int wakeup_uart_read(void *data, uint32_t length)
{
    return uart_read_bytes(
        WAKEUP_UART_PORT,
        data,
        length,
        pdMS_TO_TICKS(50)
    );
}

void wakeup_uart_write(const char *data)
{

    size_t size = strlen(data);

    uint16_t data_length = size + 8;

    uint16_t message_id = esp_timer_get_time();
    uint8_t check_idx = data_length - 1;

    uint8_t data_buffer[data_length] = {0};

    data_buffer[0] = 0xA5;
    data_buffer[1] = 0x01;
    data_buffer[2] = 0x05;
    data_buffer[3] = size & 0xFF;
    data_buffer[4] = size >> 8;
    data_buffer[5] = message_id & 0xFF;
    data_buffer[6] = message_id >> 8;

    memcpy(&data_buffer[7], data, size);

    for (uint8_t i = 0; i < check_idx; i++) data_buffer[check_idx] += data_buffer[i];
    data_buffer[check_idx] = ~data_buffer[check_idx] + 1;

    uart_write_bytes(WAKEUP_UART_PORT, data_buffer, data_length);

}

#ifdef ENABLE_REPL_CONSOLE

static esp_err_t cmd_set_angle(int argc, char **argv)
{

    if (argc != 5) return ESP_ERR_INVALID_ARG;

    void *argtable[] = {
        set_angle_args.index,
        set_angle_args.angle,
        set_angle_args.speed,
        set_angle_args.easing,
        set_angle_args.end
    };

    if (arg_parse(argc, argv, argtable) != 0) return ESP_ERR_INVALID_ARG;
    
    return g_servo_controller->setAngle(
        (uint8_t)set_angle_args.index->ival[0],
        (uint16_t)set_angle_args.angle->ival[0],
        (uint16_t)set_angle_args.speed->ival[0],
        (servo_easing_type_t)set_angle_args.easing->ival[0]
    );
    
}

esp_err_t register_set_angle(void)
{

    esp_console_cmd_t cmd = {
        .command = "setAngle",
        .help = nullptr,
        .hint = nullptr,
        .func = cmd_set_angle,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr
    };
    
    return esp_console_cmd_register(&cmd);
}

static esp_err_t cmd_set_angle_by_ms(int argc, char **argv)
{

    if (argc != 5) return ESP_ERR_INVALID_ARG;

    void *argtable[] = {
        set_angle_args.index,
        set_angle_args.angle,
        set_angle_args.speed,
        set_angle_args.easing,
        set_angle_args.end
    };

    if (arg_parse(argc, argv, argtable) != 0) return ESP_ERR_INVALID_ARG;
    
    return g_servo_controller->setAngleByMS(
        (uint8_t)set_angle_args.index->ival[0],
        (uint16_t)set_angle_args.angle->ival[0],
        (uint16_t)set_angle_args.speed->ival[0],
        (servo_easing_type_t)set_angle_args.easing->ival[0]
    );
    
}

esp_err_t register_set_angle_by_ms(void)
{

    esp_console_cmd_t cmd = {
        .command = "setAngleByMS",
        .help = nullptr,
        .hint = nullptr,
        .func = cmd_set_angle_by_ms,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr
    };
    
    return esp_console_cmd_register(&cmd);
}

static esp_err_t cmd_switch_face(int argc, char **argv)
{

    if (argc != 2) return ESP_ERR_INVALID_ARG;

    void *argtable[] = {
        switch_face_args.state,
        switch_face_args.end
    };

    if (arg_parse(argc, argv, argtable) != 0) return ESP_ERR_INVALID_ARG;
    
    return g_face_controller->switch_face(
        (face_type_t)switch_face_args.state->ival[0]
    );
    
}

esp_err_t register_switch_face(void)
{

    esp_console_cmd_t cmd = {
        .command = "switchFace",
        .help = nullptr,
        .hint = nullptr,
        .func = cmd_switch_face,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr
    };
    
    return esp_console_cmd_register(&cmd);
}

#endif
