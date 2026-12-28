// DuskDial updater: check GitHub Releases, download + verify + stage + swap, rollback. Own thread, never touches the game thread.
// UI integration (executor): init() once, tick() every frame, status() to draw, the verbs below on button presses.
#pragma once
#include <string>
#include <vector>
#include <array>
#include <cstdint>
#include <functional>
#include "dd_net.h"

namespace dd {
enum class UState {
    Idle,          // nothing known yet (no check run)
    Disabled,      // [Update] check=0, or repo constants are placeholders
    Checking,
    UpToDate,
    Available,     // newer release found (latest + notes filled)
    Downloading,   // progress 0..100
    Verifying,     // signature, SHA-256, zip, staging, swap
    ReadyRestart,  // new .asi is in place; takes effect at next start or after reloadPlugins()
    Failed,        // error filled; installed version untouched
    RolledBack     // previous .asi restored; takes effect at next start or after reloadPlugins()
};
struct UStatus {
    UState state = UState::Idle;
    std::string current, latest, notes, error;
    int progress = 0;
    bool toast = false;          // show the one-time "DuskDial vX available" toast
    bool badge = false;          // Available or ReadyRestart: badge in the settings panel
    bool canInstall = false;     // Available and the build has a signing key
    bool canRollback = false;
    bool canCheckNow = false;
    bool checkEnabled = true;
    bool beta = false;
    bool errorWasCheck = false;  // Failed during a check (offline etc): UI may stay silent for automatic checks
    bool auto_ = false;          // the failed/last check was automatic
    int64_t lastCheck = 0;       // unix time of last successful check, 0 never
};
struct UConfig {
    std::string owner, repo, version, installDir;      // installDir: folder of DuskDial.asi (UTF-8)
    std::string apiBase = "https://api.github.com";
    std::string downloadBase = "https://github.com";
    NetPolicy net;
    std::vector<std::array<uint8_t, 32>> pubkeys;      // non-zero keys only
    void* hmodule = nullptr;                           // the plugin's HMODULE: worker threads pin it; null in tests
    unsigned startDelayMs = 15000;
    int64_t autoIntervalSec = 6 * 3600, manualMinSec = 60, backoffSec = 24 * 3600, failRetrySec = 1800;
    std::function<int64_t()> now;                      // unix seconds; default time()
    std::string pluginFile = "DuskDial.asi";
};
UConfig defaultConfig(void* hmodule, const std::string& installDir);   // from dd_update_config.h
void init(const UConfig& cfg);
void shutdown();          // from the ViceHook unload handler: cancels transfers, workers end on their own (DLL stays pinned till then)
void tick();              // every frame, cheap
UStatus status();
bool checkNow();          // false if disabled, busy, or < manualMinSec since last
bool installNow();        // only from Available
bool rollback();          // only with a backup, not while busy
void dismissToast();
void setCheckEnabled(bool on);   // writes DuskDial.ini [Update] check
void setBeta(bool on);           // writes [Update] channel=beta|stable
bool reloadPlugins();            // ViceHook pluginsReload(): reloads every plugin from disk (the verified, swapped file). false if unavailable.
bool waitIdle(unsigned ms);      // tests
void resetForTests();
}
