#ifdef USE_STEAM_SHIM
// C-ABI shim route: talks to steam_shim.dll / libsteam_shim.so so no Valve
// header or the steam_api import is ever linked into the engine. See
// external/steam_shim/ and docs/plans/steam_steam.md.
#include "steam_helper.h"
#include "steam_shim.h"
#include "logger.h"

#ifndef STEAM_APP_ID
#define STEAM_APP_ID 480
#endif

bool InitSteam()
{
    // 1. Check if the user is running the game through Steam
    if (steam_shim_restart_if_necessary(STEAM_APP_ID))
    {
        LOGE("game already running");
        return false; // Exit app and let Steam restart it
    }

    // 2. Initialize the API (handshake with steamclient)
    if (!steam_shim_init())
    {
        LOGE("steam_shim_init() failed! %s", steam_shim_get_last_error());
        return false;
    }

    // 3. Simple Test: Get current user's name
    LOGI("Connected to Steam as: %s", steam_shim_get_persona_name());

    return true;
}

void ShutdownSteam()
{
    steam_shim_shutdown();
}

#else /* legacy direct route: steam_msvc / steam_linux targets */

#include "steam/steam_api.h"
#include <iostream>
#include "steam_helper.h"
#include "logger.h"

constexpr int AppID = 1172620; // test ID

// steam_appid.txt

bool InitSteam()
{
    // 1. Check if the user is running the game through Steam
    if (SteamAPI_RestartAppIfNecessary(AppID))
    {
        LOGE("game already running");
        return false; // Exit app and let Steam restart it
    }

    // 2. Initialize the API
    if (!SteamAPI_Init())
    {
        LOGE("SteamAPI_Init() failed! Is Steam running?");
        return false;
    }

    // 3. Simple Test: Get current user's name
    const char *name = SteamFriends()->GetPersonaName();
    LOGI("Connected to Steam as: %s", name);

    // Verify ownership
    if (!SteamApps()->BIsSubscribed())
    {
        LOGE("User does not own this game.");
        SteamAPI_Shutdown();
        return false;
    }

    return true;
}

// Don't forget to call this when the game closes
void ShutdownSteam()
{
    SteamAPI_Shutdown();
}

#endif /* USE_STEAM_SHIM */
