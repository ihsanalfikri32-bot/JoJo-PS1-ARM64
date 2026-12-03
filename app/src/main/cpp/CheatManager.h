#pragma once

#include <mutex>
#include <string>
#include <vector>

enum class GameRegion {
    USA_SLUS_01060 = 0,
    JPN_SLPS_02236 = 1
};

struct JoJoCheatItem {
    int id = 0;
    std::string name;
    std::string category;
    std::string code;
    bool enabled = false;
};

class CheatManager {
public:
    using RetroCheatResetFn = void (*)(void);
    using RetroCheatSetFn = void (*)(unsigned index, bool enabled, const char* code);

    CheatManager();

    // Pasang function pointer dari libretro core
    void bindLibretroCallbacks(RetroCheatResetFn resetFn, RetroCheatSetFn setFn);

    // Panggil setelah retro_load_game() sukses agar tidak crash saat RAM PS1 belum dialokasikan
    void onGameLoaded(GameRegion region = GameRegion::USA_SLUS_01060);
    void onGameUnloaded();

    void loadRegionCheats(GameRegion region);
    void toggleCheat(int index, bool enable);
    void setAllCheats(bool enable);
    void syncToCore();

    // Impor file .cht eksternal
    bool importExternalCHT(const std::string& filePath);

    std::vector<JoJoCheatItem> getCheatsSnapshot() const;
    std::string exportCheatsAsJson() const;

private:
    static std::vector<std::string> splitMultiLineCode(const std::string& rawCode);
    static std::string escapeJson(const std::string& input);

    mutable std::mutex cheatMutex_;
    std::vector<JoJoCheatItem> cheats_;
    GameRegion currentRegion_ = GameRegion::USA_SLUS_01060;
    bool isGameLoaded_ = false;

    RetroCheatResetFn retroCheatReset_ = nullptr;
    RetroCheatSetFn retroCheatSet_ = nullptr;
};
