#pragma once

#include <atomic>
#include <functional>
#include <mutex>

enum class OverlayMenu {
    NONE = 0,
    SETTINGS = 1,
    EXIT_CONFIRMATION = 2
};

class EngineState {
public:
    EngineState() = default;

    // Hubungkan callback audio pause/resume (AAudio / OpenSL ES) & save memory card (.srm)
    void setAudioPauseCallback(std::function<void(bool)> callback);
    void setSaveMemoryCardCallback(std::function<void()> callback);
    void setQuitAppCallback(std::function<void()> callback);

    // Membuka Settings -> otomatis pause game & audio
    void openSettings();

    // Menutup Settings -> melanjutkan game & audio
    void closeSettings();

    // Menekan tombol Keluar / Back -> pause game & tampilkan dialog "Apakah Anda yakin ingin keluar?"
    void requestExitGame();

    // Klik "Batal" pada dialog konfirmasi keluar
    void cancelExit();

    // Klik "Ya, Keluar" pada dialog konfirmasi keluar -> simpan Memory Card lalu tutup game
    void confirmExit();

    bool isPaused() const;
    bool isRunning() const;
    OverlayMenu getActiveOverlay() const;

    // Dipanggil setiap frame oleh loop render utama
    void onFrameTick(const std::function<void()>& retroRunStep,
                     const std::function<void()>& renderLastFrameWithCurrentSettings);

#ifdef USE_IMGUI
    // Opsional jika memakai Dear ImGui untuk HUD/Popup
    void renderExitConfirmationModalImGui();
#endif

private:
    void notifyAudioPause(bool pause);

    std::atomic<bool> isPaused_{false};
    std::atomic<bool> isRunning_{true};
    std::atomic<bool> memoryCardFlushed_{false};
    std::atomic<OverlayMenu> activeOverlay_{OverlayMenu::NONE};

    mutable std::mutex callbackMutex_;
    std::function<void(bool)> audioPauseCallback_;
    std::function<void()> saveMemoryCardCallback_;
    std::function<void()> quitAppCallback_;
};
