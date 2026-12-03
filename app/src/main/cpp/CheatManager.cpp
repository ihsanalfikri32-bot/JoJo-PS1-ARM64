#include "CheatManager.h"
#include <fstream>
#include <sstream>

CheatManager::CheatManager() {
    loadRegionCheats(GameRegion::USA_SLUS_01060);
}

void CheatManager::bindLibretroCallbacks(RetroCheatResetFn resetFn, RetroCheatSetFn setFn) {
    std::lock_guard<std::mutex> lock(cheatMutex_);
    retroCheatReset_ = resetFn;
    retroCheatSet_ = setFn;
}

void CheatManager::onGameLoaded(GameRegion region) {
    std::lock_guard<std::mutex> lock(cheatMutex_);
    isGameLoaded_ = true;
    if (currentRegion_ != region) {
        currentRegion_ = region;
        // Pertahankan status enabled jika user sudah mengaktifkan cheat di menu sebelum boot
        std::vector<bool> prevStates;
        for (const auto& c : cheats_) prevStates.push_back(c.enabled);
        loadRegionCheats(region);
        for (size_t i = 0; i < prevStates.size() && i < cheats_.size(); ++i) {
            cheats_[i].enabled = prevStates[i];
        }
    }
    // Sinkronkan cheat tertunda setelah RAM PS1 siap
    if (retroCheatReset_ && retroCheatSet_) {
        retroCheatReset_();
        unsigned slotIndex = 0;
        for (const auto& item : cheats_) {
            if (!item.enabled) continue;
            for (const auto& line : splitMultiLineCode(item.code)) {
                retroCheatSet_(slotIndex++, true, line.c_str());
            }
        }
    }
}

void CheatManager::onGameUnloaded() {
    std::lock_guard<std::mutex> lock(cheatMutex_);
    isGameLoaded_ = false;
}

void CheatManager::loadRegionCheats(GameRegion region) {
    currentRegion_ = region;
    if (region == GameRegion::USA_SLUS_01060) {
        // Daftar GameShark lengkap JoJo's Bizarre Adventure USA (SLUS-01060)
        cheats_ = {
            {0, "Infinite Health (P1)",                   "Battle", "800B866E 0090", false},
            {1, "1-Hit KO P2 (Anti Round-Lock)",          "Battle", "D00B889A 0090+800B889A 0001", false},
            {2, "Infinite Super Combo Gauge (P1)",        "Battle", "800B868C 0090", false},
            {3, "Max Super Combo Stock Level 10 (P1)",    "Battle", "800B868E 000A", false},
            {4, "Infinite Stand Gauge (P1)",              "Battle", "800B8694 0090", false},
            {5, "P2 Stand Crash / No Stand Gauge",        "Battle", "800B88C0 0000", false},
            {6, "Infinite Round Timer",                   "Battle", "800B7F34 0063", false},
            {7, "Infinite Continues (Arcade & Story)",    "Mode",   "800B7E98 0009", false},
            {8, "Max Secret Factor & High Score",         "Mode",   "800B7EA0 FFFF", false},
            {9, "Unlock Semua Karakter Rahasia & Story",  "Unlock", "800B7E90 FFFF+800B7E92 FFFF", false}
        };
    } else {
        // Daftar GameShark lengkap JoJo no Kimyou na Bouken JPN (SLPS-02236)
        cheats_ = {
            {0, "Infinite Health (P1) [JPN]",             "Battle", "800B83CE 0090", false},
            {1, "1-Hit KO P2 (Anti Round-Lock) [JPN]",    "Battle", "D00B85FA 0090+800B85FA 0001", false},
            {2, "Infinite Super Combo Gauge (P1) [JPN]",  "Battle", "800B83EC 0090", false},
            {3, "Max Super Combo Stock Level 10 [JPN]",   "Battle", "800B83EE 000A", false},
            {4, "Infinite Stand Gauge (P1) [JPN]",        "Battle", "800B83F4 0090", false},
            {5, "P2 Stand Crash / No Stand Gauge [JPN]",  "Battle", "800B8620 0000", false},
            {6, "Infinite Round Timer [JPN]",             "Battle", "800B7C94 0063", false},
            {7, "Infinite Continues [JPN]",               "Mode",   "800B7BF8 0009", false},
            {8, "Max Secret Factor & High Score [JPN]",   "Mode",   "800B7C00 FFFF", false},
            {9, "Unlock Semua Karakter Rahasia [JPN]",    "Unlock", "800B7BF0 FFFF+800B7BF2 FFFF", false}
        };
    }
}

void CheatManager::toggleCheat(int index, bool enable) {
    {
        std::lock_guard<std::mutex> lock(cheatMutex_);
        if (index < 0 || index >= static_cast<int>(cheats_.size())) return;
        cheats_[index].enabled = enable;
    }
    syncToCore();
}

void CheatManager::setAllCheats(bool enable) {
    {
        std::lock_guard<std::mutex> lock(cheatMutex_);
        for (auto& c : cheats_) {
            c.enabled = enable;
        }
    }
    syncToCore();
}

std::vector<std::string> CheatManager::splitMultiLineCode(const std::string& rawCode) {
    std::vector<std::string> parts;
    std::string current;
    for (char ch : rawCode) {
        if (ch == '+' || ch == '\n' || ch == '\r' || ch == ';') {
            if (!current.empty()) {
                parts.push_back(current);
                current.clear();
            }
        } else {
            current.push_back(ch);
        }
    }
    if (!current.empty()) {
        parts.push_back(current);
    }
    return parts;
}

void CheatManager::syncToCore() {
    std::lock_guard<std::mutex> lock(cheatMutex_);
    // Cegah crash SIGSEGV jika dipanggil sebelum ROM selesai dimuat
    if (!isGameLoaded_ || !retroCheatReset_ || !retroCheatSet_) {
        return;
    }

    retroCheatReset_();
    unsigned slotIndex = 0;
    for (const auto& item : cheats_) {
        if (!item.enabled) continue;
        // Pecah kode multi-baris agar semua core PS1 (PCSX-ReARMed / Beetle) mengeksekusi tiap baris
        std::vector<std::string> lines = splitMultiLineCode(item.code);
        for (const auto& line : lines) {
            retroCheatSet_(slotIndex++, true, line.c_str());
        }
    }
}

bool CheatManager::importExternalCHT(const std::string& filePath) {
    std::ifstream file(filePath);
    if (!file.is_open()) return false;

    std::lock_guard<std::mutex> lock(cheatMutex_);
    std::string line, currentDesc;
    int nextId = static_cast<int>(cheats_.size());

    while (std::getline(file, line)) {
        if (line.find("_desc") != std::string::npos && line.find('=') != std::string::npos) {
            size_t firstQuote = line.find('"');
            size_t lastQuote = line.rfind('"');
            if (firstQuote != std::string::npos && lastQuote > firstQuote) {
                currentDesc = line.substr(firstQuote + 1, lastQuote - firstQuote - 1);
            }
        } else if (line.find("_code") != std::string::npos && line.find('=') != std::string::npos) {
            size_t firstQuote = line.find('"');
            size_t lastQuote = line.rfind('"');
            if (firstQuote != std::string::npos && lastQuote > firstQuote) {
                std::string code = line.substr(firstQuote + 1, lastQuote - firstQuote - 1);
                if (currentDesc.empty()) {
                    currentDesc = "Custom Cheat #" + std::to_string(nextId + 1);
                }
                cheats_.push_back({nextId++, currentDesc, "Custom .CHT", code, false});
                currentDesc.clear();
            }
        }
    }
    return true;
}

std::vector<JoJoCheatItem> CheatManager::getCheatsSnapshot() const {
    std::lock_guard<std::mutex> lock(cheatMutex_);
    return cheats_;
}

std::string CheatManager::escapeJson(const std::string& input) {
    std::string out;
    out.reserve(input.size() + 8);
    for (char c : input) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:   out += c; break;
        }
    }
    return out;
}

std::string CheatManager::exportCheatsAsJson() const {
    std::lock_guard<std::mutex> lock(cheatMutex_);
    std::ostringstream oss;
    oss << "[";
    for (size_t i = 0; i < cheats_.size(); ++i) {
        const auto& c = cheats_[i];
        oss << "{"
            << "\"id\":" << c.id << ","
            << "\"name\":\"" << escapeJson(c.name) << "\","
            << "\"category\":\"" << escapeJson(c.category) << "\","
            << "\"code\":\"" << escapeJson(c.code) << "\","
            << "\"enabled\":" << (c.enabled ? "true" : "false")
            << "}";
        if (i + 1 < cheats_.size()) oss << ",";
    }
    oss << "]";
    return oss.str();
}
