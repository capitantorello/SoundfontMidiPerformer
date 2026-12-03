#include "Types.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <random>

namespace sint {

std::string actionName(Action a) {
    const int value = static_cast<int>(a);
    if (value >= static_cast<int>(Action::Scene1) && value <= static_cast<int>(Action::Scene16))
        return "Scena " + std::to_string(value - static_cast<int>(Action::Scene1) + 1);
    if (value >= static_cast<int>(Action::HoldTrack1) &&
        value <= static_cast<int>(Action::HoldTrack16))
        return "Hold traccia " + std::to_string(value - static_cast<int>(Action::HoldTrack1) + 1);
    switch (a) {
        case Action::SceneNext: return "Scena successiva";
        case Action::ScenePrev: return "Scena precedente";
        case Action::RegistrationNext: return "Registrazione successiva";
        case Action::RegistrationPrev: return "Registrazione precedente";
        case Action::PlaylistNext: return "Playlist successiva";
        case Action::PlaylistPrev: return "Playlist precedente";
        case Action::PageNext: return "Pagina successiva";
        case Action::PagePrev: return "Pagina precedente";
        case Action::PageFirst: return "Prima pagina";
        case Action::PageLast: return "Ultima pagina";
        case Action::Panic: return "Panic (all notes off)";
        case Action::ToggleScore: return "Mostra/Nascondi spartito";
        case Action::PlaybackPlayPause: return "Riproduci / Pausa MIDI";
        case Action::PlaybackStop: return "Ferma riproduzione MIDI";
        case Action::PlaybackSeekNextBar: return "Vai alla battuta successiva";
        case Action::PlaybackSeekPrevBar: return "Vai alla battuta precedente";
        case Action::PlaybackSpeedUp: return "Velocità riproduzione +";
        case Action::PlaybackSpeedDown: return "Velocità riproduzione -";
        case Action::PlaybackTransposeUp: return "Trasposizione riproduzione +1";
        case Action::PlaybackTransposeDown: return "Trasposizione riproduzione -1";
        case Action::PlaybackTransposeReset: return "Azzera trasposizione riproduzione";
    }
    return {};
}

std::optional<Action> actionFromName(const std::string& name) {
    for (int i = static_cast<int>(Action::Scene1);
         i <= static_cast<int>(Action::PlaybackTransposeReset); ++i) {
        auto a = static_cast<Action>(i);
        if (actionName(a) == name) return a;
    }
    return std::nullopt;
}

std::vector<std::string> allActionNames() {
    std::vector<std::string> out;
    for (int i = static_cast<int>(Action::Scene1);
         i <= static_cast<int>(Action::PlaybackTransposeReset); ++i)
        out.push_back(actionName(static_cast<Action>(i)));
    return out;
}

int holdTrackFromAction(Action a) {
    const int value = static_cast<int>(a);
    if (value < static_cast<int>(Action::HoldTrack1) ||
        value > static_cast<int>(Action::HoldTrack16)) return 0;
    return value - static_cast<int>(Action::HoldTrack1) + 1;
}

std::string makeUuid() {
    static std::mt19937_64 rng(std::chrono::steady_clock::now().time_since_epoch().count());
    const std::uint64_t a = rng(), b = rng();
    char buf[37];
    std::snprintf(buf, sizeof(buf), "%08x%04x-4%03x-%04x-%04x-%08x%04x",
                  static_cast<unsigned>(a >> 32), static_cast<unsigned>(a & 0xffff),
                  static_cast<unsigned>((a >> 16) & 0x0fff), static_cast<unsigned>(b >> 48),
                  static_cast<unsigned>((b >> 32) & 0xffff), static_cast<unsigned>(b & 0xffffffff),
                  static_cast<unsigned>((b >> 16) & 0xffff));
    return std::string(buf);
}

int clampInt(int v, int lo, int hi) {
    return std::max(lo, std::min(v, hi));
}

}  // namespace sint
