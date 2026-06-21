#pragma once

#include "esp_err.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}


esp_err_t lua_init(void);

esp_err_t lua_run_string(const char* lua_code);

int lua_set_angle(lua_State *L);

int lua_set_angle_by_ms(lua_State *L);
