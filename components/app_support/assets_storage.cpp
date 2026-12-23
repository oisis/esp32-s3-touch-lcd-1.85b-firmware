#include "assets_storage.hpp"
#include "esp_spiffs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

namespace assets_storage {
namespace {
void storage_error(const char *operation,const char *path)
{
    const int code=errno;
    ESP_LOGE("assets","Storage %s failed for %s: errno=%d (%s)",operation,path,code,strerror(code));
}
}

esp_err_t mount()
{
    static StaticSemaphore_t memory;
    static SemaphoreHandle_t mutex=xSemaphoreCreateMutexStatic(&memory);
    static bool mounted;
    xSemaphoreTake(mutex,portMAX_DELAY);
    esp_err_t result=ESP_OK;
    if (!mounted) {
        esp_vfs_spiffs_conf_t cfg={.base_path="/assets",.partition_label="assets",.max_files=4,.format_if_mount_failed=true};
        result=esp_vfs_spiffs_register(&cfg);
        mounted=result==ESP_OK;
    }
    xSemaphoreGive(mutex);
    return result;
}
bool exists(const char *path)
{
    // SPIFFS implements stat(), but its ESP-IDF VFS has no access() callback.
    struct stat info={};
    return stat(path,&info)==0 && S_ISREG(info.st_mode);
}
bool replace_file(const char *path, const void *bytes, size_t size)
{
    char temp[80], backup[80];
    snprintf(temp,sizeof(temp),"%s.tmp",path);
    snprintf(backup,sizeof(backup),"%s.bak",path);
    FILE *f=fopen(temp,"wb");
    if (!f) { storage_error("open temporary file",temp); return false; }
    bool ok=fwrite(bytes,1,size,f)==size;
    if (!ok) storage_error("write temporary file",temp);
    if (fclose(f)!=0) { storage_error("close temporary file",temp); ok=false; }
    if (!ok) { unlink(temp); return false; }
    unlink(backup);
    bool previous=exists(path);
    if (previous && rename(path,backup)!=0) { storage_error("back up file",path); unlink(temp); return false; }
    if (rename(temp,path)!=0) {
        storage_error("commit temporary file",path);
        if (previous && rename(backup,path)!=0) storage_error("restore backup",backup);
        unlink(temp);
        return false;
    }
    unlink(backup);
    return true;
}
void recover(const char *path)
{
    char backup[80], temp[80];
    snprintf(backup,sizeof(backup),"%s.bak",path);
    snprintf(temp,sizeof(temp),"%s.tmp",path);
    if (!exists(path) && exists(backup)) rename(backup,path);
    unlink(temp);
    if (exists(path)) unlink(backup);
}
}
