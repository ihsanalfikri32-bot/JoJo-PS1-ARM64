#include "EngineState.h"

#ifdef USE_IMGUI
#include "imgui.h"
#endif

void EngineState::setAudioPauseCallback(std::function<void(bool)> callback) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    audioPauseCallback_ = std::move(callback);
}

void EngineState::setSaveMemoryCardCallback(std::function<void()> callback) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    saveMemoryCardCallback_ = std::move(callback);
}

void EngineState::setQuitAppCallback(std::function<void()> callback) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    quitAppCallback_ = std::move(callback);
}

void EngineState::notifyAudioPause(bool pause) {
    std::function<void(bool)> cb;
    {
        std::lock_guard<std::mutex> lock(callbackMutex_);
        cb = audioPauseCallback_;
    }
    if (cb) {
        cb(pause);
    }
}

void EngineState::openSettings() {
    activeOverlay_.store(OverlayMenu::SETTINGS);
    isPaused_.store(true);
    notifyAudioPause(true);
}

void EngineState::closeSettings() {
    activeOverlay_.store(OverlayMenu::NONE);
    isPaused_.store(false);
    notifyAudioPause(false);
}

void EngineState::requestExitGame() {
    activeOverlay_.store(OverlayMenu::EXIT_CONFIRMATION);
    isPaused_.store(true);
    notifyAudioPause(true);
}

void EngineState::cancelExit() {
    activeOverlay_.store(OverlayMenu::NONE);
    isPaused_.store(false);
    notifyAudioPause(false);
}

void EngineState::confirmExit() {
    // Pastikan save Memory Card (.srm) hanya di-flush satu kali dengan aman
    bool expected = false;
    if (memoryCardFlushed_.compare_exchange_strong(expected, true)) {
        std::function<void()> saveCb;
        {
            std::lock_guard<std::mutex> lock(callbackMutex_);
            saveCb = saveMemoryCardCallback_;
        }
        if (saveCb) {
            saveCb();
        }
    }

    isRunning_.store(false);

    std::function<void()> quitCb;
    {
        std::lock_guard<std::mutex> lock(callbackMutex_);
        quitCb = quitAppCallback_;
    }
    if (quitCb) {
        quitCb();
    }
}

bool EngineState::isPaused() const {
    return isPaused_.load();
}

bool EngineState::isRunning() const {
    return isRunning_.load();
}

OverlayMenu EngineState::getActiveOverlay() const {
    return activeOverlay_.load();
}

void EngineState::onFrameTick(const std::function<void()>& retroRunStep,
                              const std::function<void()>& renderLastFrameWithCurrentSettings) {
    if (!isRunning_.load()) {
        return;
    }

    if (!isPaused_.load()) {
        if (retroRunStep) {
            retroRunStep();
        }
    } else {
        // Game ter-pause saat Settings terbuka, tetapi frame terakhir tetap di-render
        // agar perubahan Aspect Ratio & Filter Tekstur langsung terlihat real-time.
        if (renderLastFrameWithCurrentSettings) {
            renderLastFrameWithCurrentSettings();
        }
    }
}

#ifdef USE_IMGUI
void EngineState::renderExitConfirmationModalImGui() {
    if (activeOverlay_.load() != OverlayMenu::EXIT_CONFIRMATION) {
        return;
    }

    // Bug Fix: Panggil OpenPopup hanya jika belum terbuka agar tombol Batal/Keluar merespons klik
    if (!ImGui::IsPopupOpen("Konfirmasi Keluar")) {
        ImGui::OpenPopup("Konfirmasi Keluar");
    }

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal("Konfirmasi Keluar", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::Text("Apakah Anda yakin ingin keluar?");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Ya, Keluar", ImVec2(130.0f, 44.0f))) {
            ImGui::CloseCurrentPopup();
            confirmExit();
        }
        ImGui::SameLine();
        if (ImGui::Button("Batal", ImVec2(130.0f, 44.0f))) {
            ImGui::CloseCurrentPopup();
            cancelExit();
        }
        ImGui::EndPopup();
    }
}
#endif
