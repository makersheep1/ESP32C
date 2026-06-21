#include "esp_log.h"
#include "esp_littlefs.h"
#include "storage.hpp"

#define MOUNT_POINT "/littlefs"

esp_err_t littlefs_init(void)
{

    esp_vfs_littlefs_conf_t conf = {
        .base_path = MOUNT_POINT,
        .partition_label = "storage",
        .format_if_mount_failed = true,
        .dont_mount = false,
    };

    esp_err_t err = esp_vfs_littlefs_register(&conf);

    return err;

}
