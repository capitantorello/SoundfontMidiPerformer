#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <fluidsynth.h>
#include <fluidsynth/settings.h>
#include <fluidsynth/synth.h>
#include <rtaudio/RtAudio.h>
#include <rtmidi/RtMidi.h>

#include "MidiUtil.h"
#include "MpscQueue.h"
#include "SpscQueue.h"
#include "../core/Types.h"

namespace sint {

class AudioEngine {
public:
    struct ControlEvent {
        int action = -1;  // indice di Action
    };
    using MidiEvent = sint::MidiEvent;

    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    std::vector<std::string> audioDevices() const;
    std::vector<std::string> midiDevices() const;

    bool openAudio(const std::string& deviceName, int sampleRate,
                   int bufferFrames, std::string* error);
    bool setPolyphony(int voices);
    void closeAudio();
    bool openMidiInputs(const std::vector<std::string>& deviceNames, std::string* error);
    void closeMidi();
    bool audioRunning() const;

    bool loadSoundFont(const std::string& path, std::string* error);
    bool setSoundFontLibrary(const std::vector<SoundFontRef>& fonts,
                             const std::string& activeId, std::string* error);

    void updateState(const Scene& scene, const std::vector<MidiBinding>& bindings,
                     int globalTranspose);
    void panic();

    // API usata dal tab Lettore Karaoke: comandi diretti al synth GM.
    bool synthReady() const { return synth_ != nullptr; }
    void playbackNoteOn(int channel, int note, int velocity);
    void playbackNoteOff(int channel, int note);
    void playbackControl(int channel, int cc, int value);
    void playbackProgram(int channel, int program);
    void playbackAllNotesOff();

    bool popControl(ControlEvent& event);
    bool popMidi(MidiEvent& event) { return midiQueue_.pop(event); }
    bool popLearn(MidiEvent& event) { return learnQueue_.pop(event); }
    int midiMessageCount() const { return midiMessages_.load(std::memory_order_relaxed); }
    std::string lastError() const;

private:
    struct EngineState {
        std::array<TrackSettings, kTracks> tracks;
        GlobalFx global;
        std::vector<MidiBinding> bindings;
        int globalTranspose = 0;
    };
    struct FontSlot {
        std::string id;
        std::string path;
        int bankBase = 0;
        int sfontId = -1;
    };

    static int audioCallback(void* out, void* in, unsigned int frames, double time,
                             RtAudioStreamStatus status, void* userData);
    static void midiCallback(double timeStamp, std::vector<unsigned char>* message, void* userData);
    void processMidi(const MidiEvent& event);
    void render(float* out, unsigned int frames);
    void applyPanic();
    void applyStateToSynth(const EngineState& st);
    void releaseHeldNote(int track, const HeldNote& note);
    void releaseHeldNotes(int track);
    void drainHoldReleases();
    static bool holdNeedsRelease(const TrackSettings& before, const TrackSettings& after,
                                 int oldGlobalTranspose, int newGlobalTranspose);
    void reloadFontSlots();
    bool recreateSynth(int sampleRate, std::string* error);

    std::unique_ptr<RtAudio> audio_;
    std::vector<std::unique_ptr<RtMidiIn>> midiInputs_;
    fluid_settings_t* settings_ = nullptr;
    fluid_synth_t* synth_ = nullptr;
    int soundFontId_ = -1;
    int synthSampleRate_ = 48000;
    int maxPolyphony_ = 128;
    std::string soundFontPath_;
    std::vector<FontSlot> fontSlots_;
    bool audioRunning_ = false;

    std::vector<float> left_;
    std::vector<float> right_;
    std::vector<std::unique_ptr<EngineState>> retiredStates_;
    mutable std::mutex retiredMutex_;
    std::atomic<EngineState*> state_{nullptr};

    MpscQueue<MidiEvent, 2048> midiQueue_;
    MpscQueue<MidiEvent, 256> learnQueue_;  // copia per il MIDI learn della UI
    SpscQueue<ControlEvent, 256> controlQueue_;
    NoteTracker activeNotes_;
    HoldTracker holdNotes_;
    // Bit per traccia: il main thread chiede al thread audio di rilasciare le
    // note in hold quando il flag viene disattivato o la scena cambia.
    std::atomic<std::uint32_t> holdReleaseMask_{0};
    std::uint8_t lastMidiStatus_ = 0;  // Running status, scritto solo dal callback MIDI
    std::atomic<bool> panicRequested_{false};
    std::atomic<int> midiMessages_{0};
    std::string lastError_;
    mutable std::mutex errorMutex_;
};

}  // namespace sint
