// C-ABI bridge isolating all Valve Steamworks C++ headers from the engine.
// Built as a standalone shared library (steam_shim.dll / libsteam_shim.so).
// This file is the ONLY place allowed to include steam/steam_api.h.
//
// ponytail: rich presence / stats / achievements / cloud covers current game
// needs; leaderboards, UGC, networking, voice not wrapped until a caller exists.
#define STEAM_SHIM_EXPORTS
#include "steam_shim.h"
#include <cstdio>
#include "steam/steam_api.h"

static bool g_steam_initialized = false;
static char g_last_error[1024] = "";

extern "C" {

SHIM_API bool steam_shim_restart_if_necessary(uint32_t app_id)
{
    return SteamAPI_RestartAppIfNecessary(app_id);
}

SHIM_API bool steam_shim_init(void)
{
    if (g_steam_initialized)
        return true;
    // SteamAPI_InitEx() is header-inline: it performs the steamclient
    // handshake plus interface version verification, and gives us the
    // handshake error text (SteamAPI_Init alone discards it).
    SteamErrMsg errMsg = "";
    const ESteamAPIInitResult result = SteamAPI_InitEx(&errMsg);
    g_steam_initialized = (result == k_ESteamAPIInitResult_OK);
    if (!g_steam_initialized)
    {
        snprintf(g_last_error, sizeof(g_last_error), "result=%d: %s", (int)result, errMsg);
    }
    // SDK v013: own-user stats/achievements are loaded automatically by init.
    return g_steam_initialized;
}

SHIM_API const char* steam_shim_get_last_error(void)
{
    return g_last_error;
}

SHIM_API void steam_shim_run_callbacks(void)
{
    if (g_steam_initialized)
        SteamAPI_RunCallbacks();
}

SHIM_API void steam_shim_shutdown(void)
{
    if (g_steam_initialized)
    {
        SteamAPI_Shutdown();
        g_steam_initialized = false;
    }
}

SHIM_API uint64_t steam_shim_get_steam_id(void)
{
    if (!g_steam_initialized || !SteamUser())
        return 0;
    return SteamUser()->GetSteamID().ConvertToUint64();
}

SHIM_API const char* steam_shim_get_persona_name(void)
{
    // Pointer is owned by Steam; copy it before shutdown if kept long-term.
    if (!g_steam_initialized || !SteamFriends())
        return "";
    return SteamFriends()->GetPersonaName();
}

/* Presence (ISteamFriends) */

SHIM_API bool steam_shim_set_rich_presence(const char* key, const char* value)
{
    if (!g_steam_initialized || !SteamFriends() || !key)
        return false;
    return SteamFriends()->SetRichPresence(key, value);
}

SHIM_API void steam_shim_clear_rich_presence(void)
{
    if (g_steam_initialized && SteamFriends())
        SteamFriends()->ClearRichPresence();
}

/* Achievements & Stats (ISteamUserStats) */

SHIM_API bool steam_shim_unlock_achievement(const char* achievement_id)
{
    if (!g_steam_initialized || !SteamUserStats() || !achievement_id)
        return false;
    if (!SteamUserStats()->SetAchievement(achievement_id))
        return false;
    return SteamUserStats()->StoreStats();
}

SHIM_API bool steam_shim_clear_achievement(const char* achievement_id)
{
    if (!g_steam_initialized || !SteamUserStats() || !achievement_id)
        return false;
    if (!SteamUserStats()->ClearAchievement(achievement_id))
        return false;
    return SteamUserStats()->StoreStats();
}

SHIM_API bool steam_shim_is_achievement_unlocked(const char* achievement_id)
{
    if (!g_steam_initialized || !SteamUserStats() || !achievement_id)
        return false;
    bool achieved = false;
    if (!SteamUserStats()->GetAchievement(achievement_id, &achieved))
        return false;
    return achieved;
}

SHIM_API int32_t steam_shim_get_number_of_achievements(void)
{
    if (!g_steam_initialized || !SteamUserStats())
        return 0;
    return SteamUserStats()->GetNumAchievements();
}

SHIM_API const char* steam_shim_achievement_display_attribute(const char* achievement_id, const char* key)
{
    if (!g_steam_initialized || !SteamUserStats() || !achievement_id || !key)
        return "";
    return SteamUserStats()->GetAchievementDisplayAttribute(achievement_id, key);
}

SHIM_API bool steam_shim_store_stats(void)
{
    if (!g_steam_initialized || !SteamUserStats())
        return false;
    return SteamUserStats()->StoreStats();
}

SHIM_API bool steam_shim_set_stat_int(const char* name, int32_t value)
{
    if (!g_steam_initialized || !SteamUserStats() || !name)
        return false;
    return SteamUserStats()->SetStat(name, value);
}

SHIM_API bool steam_shim_set_stat_float(const char* name, float value)
{
    if (!g_steam_initialized || !SteamUserStats() || !name)
        return false;
    return SteamUserStats()->SetStat(name, value);
}

SHIM_API bool steam_shim_get_stat_int(const char* name, int32_t* out_value)
{
    if (!g_steam_initialized || !SteamUserStats() || !name || !out_value)
        return false;
    return SteamUserStats()->GetStat(name, out_value);
}

SHIM_API bool steam_shim_get_stat_float(const char* name, float* out_value)
{
    if (!g_steam_initialized || !SteamUserStats() || !name || !out_value)
        return false;
    return SteamUserStats()->GetStat(name, out_value);
}

/* Cloud Saves (ISteamRemoteStorage) */

SHIM_API bool steam_shim_file_write(const char* filename, const void* data, int32_t size)
{
    if (!g_steam_initialized || !SteamRemoteStorage() || !filename || !data || size <= 0)
        return false;
    return SteamRemoteStorage()->FileWrite(filename, data, size);
}

SHIM_API int32_t steam_shim_file_read(const char* filename, void* buffer, int32_t max_size)
{
    if (!g_steam_initialized || !SteamRemoteStorage() || !filename || !buffer || max_size <= 0)
        return -1;
    if (!SteamRemoteStorage()->FileExists(filename))
        return 0;
    return SteamRemoteStorage()->FileRead(filename, buffer, max_size);
}

SHIM_API int32_t steam_shim_file_size(const char* filename)
{
    if (!g_steam_initialized || !SteamRemoteStorage() || !filename)
        return 0;
    return SteamRemoteStorage()->GetFileSize(filename);
}

SHIM_API bool steam_shim_file_exists(const char* filename)
{
    if (!g_steam_initialized || !SteamRemoteStorage() || !filename)
        return false;
    return SteamRemoteStorage()->FileExists(filename);
}

SHIM_API bool steam_shim_file_delete(const char* filename)
{
    if (!g_steam_initialized || !SteamRemoteStorage() || !filename)
        return false;
    return SteamRemoteStorage()->FileDelete(filename);
}

SHIM_API int32_t steam_shim_get_file_count(void)
{
    if (!g_steam_initialized || !SteamRemoteStorage())
        return 0;
    return SteamRemoteStorage()->GetFileCount();
}

SHIM_API const char* steam_shim_get_file_name_and_size(int32_t index, int32_t* out_size)
{
    if (!g_steam_initialized || !SteamRemoteStorage() || !out_size)
        return nullptr;
    return SteamRemoteStorage()->GetFileNameAndSize(index, out_size);
}

} // extern "C"
