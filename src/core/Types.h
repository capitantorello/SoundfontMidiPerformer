#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace sint {

constexpr int kTracks = 16;
constexpr int kScenes = 16;
constexpr int kMaxTranspose = 24;  // semitoni, applicati sommando globale + traccia
// Selezione diretta scena 1..16: CC 20..31 e CC 33..36. CC 32 (bank LSB) e
// CC 64 (sustain) non vengono usati per non rubare controlli GM al synth.
constexpr int sceneCc(int scene) { return scene <= 12 ? 19 + scene : 20 + scene; }
// F1..F12, Ctrl+F1..F4 (codici tasto Win32 usati nei binding).
constexpr int sceneKeyCode(int scene) {
    return scene <= 12 ? 0x70 + scene - 1 : 0x100 | (0x70 + scene - 13);
}

struct TrackSettings {
    bool enabled = true;
    int receiveChannel = 0;  // 0 = OMNI, 1..16
    int bankMSB = 0;
    int bankLSB = 0;
    int program = 1;  // 1..128 (GM)
    int volume = 100;
    int expression = 127;
    int pan = 0;  // -63..63
    int reverbSend = 40;
    int chorusSend = 0;
    int splitLeft = 0;
    int splitRight = 127;
    int transpose = 0;  // semitoni, -24..24; si somma al traspose globale
    bool receiveSustain = true;    // CC 64
    bool receivePitchBend = true;  // messaggi 0xE0
    bool receiveModulation = true; // CC 1
    // Hold tipo "lower" delle tastiere arranger: le note suonate restano
    // attive dopo il rilascio; un nuovo accordo sostituisce il precedente.
    bool hold = false;
};

struct GlobalFx {
    bool reverbOn = true;
    int reverbType = 1;  // 0=small room, 1=large room, 2=hall, 3=plate
    bool chorusOn = false;
    int chorusDepth = 1;  // 1..3
};

struct Scene {
    int index = 1;
    std::string name;
    std::array<TrackSettings, kTracks> tracks;
    GlobalFx global;
};

struct ScoreRef {
    std::string path;
    std::string embeddedPath;
    std::string scoreId;
    std::string kind = "PDF";  // PDF | TXT | IMAGE
    int linesPerPage = 40;
    int charsPerLine = 100;
    std::string sha256;
};

struct Registration {
    std::string id;
    std::string name;
    int order = 0;
    bool rememberLastSceneAndPage = false;
    std::optional<ScoreRef> score;
    int currentPage = 1;  // pagina dello spartito del brano, indipendente dalla scena
    std::array<Scene, kScenes> scenes;
};

struct Playlist {
    std::string id;
    std::string name;
    std::vector<std::string> items;
    int currentIndex = 0;
    bool wrap = false;
};

struct MidiBinding {
    int id = 0;  // priorità (più basso = prima)
    std::string action;
    std::string triggerType = "CC";  // NOTE | CC | PROGRAM | KEY
    int channel = 0;                 // 0 = ANY, 1..16
    int value = 0;                   // nota / CC / codice tasto
    int minValue = 0;
    std::string valueRule = "ANY";   // ANY | EQUALS | MIN
    bool consume = true;
};

struct AudioSettings {
    std::string deviceId;
    std::string api = "WASAPI";  // backend audio fisso: solo WASAPI
    int sampleRate = 48000;
    int bufferFrames = 128;
    int maxPolyphony = 128;  // voci simultanee massime del synth (16..256)
};

struct UiSettings {
    bool scoreFullscreen = false;
    bool scoreDetached = false;
    int linesPerPage = 40;
    int charsPerLine = 100;
    bool rememberLastSceneAndPage = false;
    bool playlistWrap = false;
};

struct SoundFontRef {
    std::string id;
    std::string path;
    std::string displayName;
    bool valid = false;
};

struct AppSettings {
    int version = 1;
    AudioSettings audio;
    std::vector<std::string> midiInputs;  // vuoto = tutti i dispositivi disponibili
    std::vector<SoundFontRef> soundFonts;
    std::string activeSoundFontId;
    std::vector<Registration> registrations;
    std::vector<Playlist> playlists;
    std::vector<MidiBinding> bindings;
    UiSettings ui;
    int globalTranspose = 0;  // semitoni, -24..24; si somma al traspose di ogni traccia
    int activeRegistrationIndex = -1;
    int activeScene = 1;
};

// Azioni controllabili via MIDI / tasto fisico.
enum class Action {
    Scene1, Scene2, Scene3, Scene4, Scene5, Scene6, Scene7, Scene8, Scene9, Scene10,
    Scene11, Scene12, Scene13, Scene14, Scene15, Scene16,
    SceneNext, ScenePrev,
    RegistrationNext, RegistrationPrev,
    PlaylistNext, PlaylistPrev,
    PageNext, PagePrev, PageFirst, PageLast,
    Panic, ToggleScore,
    HoldTrack1, HoldTrack2, HoldTrack3, HoldTrack4, HoldTrack5, HoldTrack6,
    HoldTrack7, HoldTrack8, HoldTrack9, HoldTrack10, HoldTrack11, HoldTrack12,
    HoldTrack13, HoldTrack14, HoldTrack15, HoldTrack16,
    PlaybackPlayPause, PlaybackStop, PlaybackSeekNextBar, PlaybackSeekPrevBar,
    PlaybackSpeedUp, PlaybackSpeedDown,
    PlaybackTransposeUp, PlaybackTransposeDown, PlaybackTransposeReset
};

std::string actionName(Action a);
std::optional<Action> actionFromName(const std::string& name);
std::vector<std::string> allActionNames();
// 1..16 per le azioni Hold track, 0 per tutte le altre.
int holdTrackFromAction(Action a);

std::string makeUuid();
int clampInt(int v, int lo, int hi);

}  // namespace sint
