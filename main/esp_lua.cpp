
#include "esp_lua.hpp"
#include "common.hpp"
#include "multi_servo.hpp"


static lua_State *g_lua_state = nullptr;


esp_err_t lua_init(void)
{

    g_lua_state = luaL_newstate();

    luaL_openlibs(g_lua_state);

    lua_register(g_lua_state, "setAngle", lua_set_angle);
    lua_register(g_lua_state, "setAngleByMS", lua_set_angle_by_ms);
    
    return ESP_OK;

}

esp_err_t lua_run_string(const char* lua_code)
{

    if (luaL_dostring(g_lua_state, lua_code) == LUA_OK)
    {
        return ESP_OK;
    }
    else
    {
        return ESP_FAIL;
    }

}

int lua_set_angle(lua_State *L)
{
    
    int argc = lua_gettop(L);
    if (argc != 4) {
        lua_pushstring(L, "Expected 4 arguments: index, angle, speed, easing_type");
        lua_error(L);
        return 0;
    }
    
    uint8_t index = static_cast<uint8_t>(luaL_checkinteger(L, 1));
    uint16_t angle = static_cast<uint16_t>(luaL_checkinteger(L, 2));
    uint16_t speed = static_cast<uint16_t>(luaL_checkinteger(L, 3));
    uint8_t easing_type = static_cast<uint8_t>(luaL_checkinteger(L, 4));
    
    esp_err_t ret = g_servo_controller->setAngle(index, angle, speed, (servo_easing_type_t)easing_type);
    
    lua_pushboolean(L, ret == ESP_OK);

    return 1;

}

int lua_set_angle_by_ms(lua_State *L)
{

    int argc = lua_gettop(L);
    if (argc != 4) {
        lua_pushstring(L, "Expected 4 arguments: index, angle, millisecond, easing_type");
        lua_error(L);
        return 0;
    }
    
    uint8_t index = static_cast<uint8_t>(luaL_checkinteger(L, 1));
    uint16_t angle = static_cast<uint16_t>(luaL_checkinteger(L, 2));
    uint16_t millisecond = static_cast<uint16_t>(luaL_checkinteger(L, 3));
    uint8_t easing_type = static_cast<uint8_t>(luaL_checkinteger(L, 4));
    
    esp_err_t ret = g_servo_controller->setAngleByMS(index, angle, millisecond, (servo_easing_type_t)easing_type);
    
    lua_pushboolean(L, ret == ESP_OK);

    return 1;

}
