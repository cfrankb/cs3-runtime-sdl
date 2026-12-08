#ifndef STEAM_SHIM_H
#define STEAM_SHIM_H

#include <stdint.h>
#include <stdbool.h>

#ifdef _WIN32
  #ifdef STEAM_SHIM_EXPORTS
    #define SHIM_API __declspec(dllexport)
  #else
    #define SHIM_API __declspec(dllimport)
  #endif
#else
  #define SHIM_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Lifecycle & Ownership */
SHIM_API bool        steam_shim_restart_if_necessary(uint32_t app_id);
SHIM_API bool        steam_shim_init(void);
SHIM_API const char* steam_shim_get_last_error(void);
SHIM_API void        steam_shim_run_callbacks(void);
SHIM_API void        steam_shim_shutdown(void);

/* User Info */
SHIM_API uint64_t    steam_shim_get_steam_id(void);
SHIM_API const char* steam_shim_get_persona_name(void);

/* Presence (ISteamFriends) */
SHIM_API bool        steam_shim_set_rich_presence(const char* key, const char* value);
SHIM_API void        steam_shim_clear_rich_presence(void);

/* Achievements & Stats (ISteamUserStats) */
SHIM_API bool        steam_shim_unlock_achievement(const char* achievement_id);
SHIM_API bool        steam_shim_clear_achievement(const char* achievement_id);
SHIM_API bool        steam_shim_is_achievement_unlocked(const char* achievement_id);
SHIM_API int32_t     steam_shim_get_number_of_achievements(void);
/* key: "name" | "desc" | "hidden"; pointer valid while Steam is initialized */
SHIM_API const char* steam_shim_achievement_display_attribute(const char* achievement_id, const char* key);
SHIM_API bool        steam_shim_store_stats(void);
SHIM_API bool        steam_shim_set_stat_int(const char* name, int32_t value);
SHIM_API bool        steam_shim_set_stat_float(const char* name, float value);
SHIM_API bool        steam_shim_get_stat_int(const char* name, int32_t* out_value);
SHIM_API bool        steam_shim_get_stat_float(const char* name, float* out_value);

/* Cloud Saves (ISteamRemoteStorage) */
SHIM_API bool        steam_shim_file_write(const char* filename, const void* data, int32_t size);
/* returns bytes read, 0 if missing, -1 on error */
SHIM_API int32_t     steam_shim_file_read(const char* filename, void* buffer, int32_t max_size);
SHIM_API int32_t     steam_shim_file_size(const char* filename);
SHIM_API bool        steam_shim_file_exists(const char* filename);
SHIM_API bool        steam_shim_file_delete(const char* filename);
SHIM_API int32_t     steam_shim_get_file_count(void);
/* returns filename of cloud file i (writes size), NULL if i out of range */
SHIM_API const char* steam_shim_get_file_name_and_size(int32_t index, int32_t* out_size);

#ifdef __cplusplus
}
#endif

#endif /* STEAM_SHIM_H */
