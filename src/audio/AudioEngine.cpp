#include "AudioEngine.h"

#include "../core/Library.h"

#include <algorithm>
#include <cstring>
#include <exception>
#include <utility>

namespace sint {
namespace {

bool channelMatches(const TrackSettings& t, int channelZeroBased) {
    return t.enabled && (t.receiveChannel == 0 || t.receiveChannel == channelZeroBased + 1);
}

bool noteInRange(const TrackSettings& t, int note) {
    return note >= t.splitLeft && note <= t.splitRight;
}

bool bindingMatches(const MidiBinding& b, int type, int channelOneBased, int data1, int data2) {
    const int expectedType = (type == 1) ? 1 : (type == 2) ? 2 : 3;
    if (b.triggerType == "NOTE" && expectedType != 1) return false;
    if (b.triggerType == "CC" && expectedType != 2) return false;
    if (b.triggerType == "PROGRAM" && expectedType != 3) return false;
    if (b.triggerType != "NOTE" && b.triggerType != "CC" && b.triggerType != "PROGRAM") return false;
    if (b.value != data1) return false;
    if (b.channel != 0 && b.channel != channelOneBased) return false;
    if (b.valueRule == "EQUALS") {
        const int target = b.minValue;
        return (expectedType == 2 || expectedType == 1) ? data2 == target : true;
    }
    if (b.valueRule == "MIN") return data2 >= b.minValue;
    return true;
}

}  // namespace

AudioEngine::AudioEngine() {
    left_.assign(8192, 0.0f);
    right_.assign(8192, 0.0f);
    settings_ = new_fluid_settings();
    fluid_settings_setnum(settings_, "synth.sample-rate", static_cast<double>(synthSampleRate_));
    fluid_settings_setint(settings_, "synth.polyphony", maxPolyphony_);
    fluid_settings_setint(settings_, "synth.reverb.active", 1);
    fluid_settings_setint(settings_, "synth.chorus.active", 1);
    synth_ = new_fluid_synth(settings_);
    auto* initial = new EngineState();
    for (int i = 0; i < kTracks; ++i) initial->tracks[i] = TrackSettings{};
    state_.store(initial, std::memory_order_release);
    retiredStates_.emplace_back(initial);
}

AudioEngine::~AudioEngine() {
    closeAudio();
    closeMidi();
    {
        std::lock_guard<std::mutex> lock(retiredMutex_);
        retiredStates_.clear();
    }
    if (synth_) delete_fluid_synth(synth_);
    if (settings_) delete_fluid_settings(settings_);
}

std::vector<std::string> AudioEngine::audioDevices() const {
    std::vector<std::string> out;
    try {
        RtAudio audio(RtAudio::WINDOWS_WASAPI);
        // RtAudio non garantisce che gli ID dei dispositivo siano indici consecutivi:
        // WASAPI assegna ID arbitrari. getDeviceInfo(i) con un indice restituisce
        // una struttura vuota, quindi bisogna usare gli ID restituiti da getDeviceIds().
        const auto ids = audio.getDeviceIds();
        unsigned defaultId = audio.getDefaultOutputDevice();
        const auto append = [&](unsigned id) {
            const auto info = audio.getDeviceInfo(id);
            if (info.outputChannels == 0 || info.name.empty()) return;
            if (std::find(out.begin(), out.end(), info.name) == out.end())
                out.push_back(info.name);
        };
        // Il dispositivo predefinito deve essere il primo della lista, così
        // corrisponde al comportamento quando il nome salvato è vuoto.
        if (defaultId != 0) append(defaultId);
        for (unsigned id : ids) {
            if (id != defaultId) append(id);
        }
    } catch (const std::exception& e) {
        // Senza dispositivi WASAPI l'app resta utilizzabile e propone la rilettura
        // dell'elenco, senza chiudersi.
        logMessage("Enumerazione audio WASAPI non riuscita: " + std::string(e.what()));
    }
    return out;
}

std::vector<std::string> AudioEngine::midiDevices() const {
    std::vector<std::string> out;
    try {
        RtMidiIn midi;
        for (unsigned i = 0; i < midi.getPortCount(); ++i) out.push_back(midi.getPortName(i));
    } catch (const RtMidiError& e) {
        (void)e;
    }
    return out;
}

bool AudioEngine::openAudio(const std::string& deviceName, int sampleRate,
                            int bufferFrames, std::string* error) {
    closeAudio();

    const auto fail = [&](const std::string& message) {
        {
            std::lock_guard<std::mutex> lock(errorMutex_);
            lastError_ = message;
        }
        if (error) *error = message;
        audio_.reset();
        audioRunning_ = false;
        return false;
    };

    try {
        audio_ = std::make_unique<RtAudio>(RtAudio::WINDOWS_WASAPI);
        const auto ids = audio_->getDeviceIds();
        if (ids.empty())
            return fail("Nessun dispositivo di output audio WASAPI disponibile");

        unsigned device = audio_->getDefaultOutputDevice();
        if (std::find(ids.begin(), ids.end(), device) == ids.end()) device = ids.front();
        if (!deviceName.empty()) {
            // Un nome salvato ma non più presente non deve bloccare l'avvio:
            // in quel caso resta il dispositivo predefinito.
            for (unsigned id : ids) {
                const auto info = audio_->getDeviceInfo(id);
                if (info.outputChannels > 0 && info.name == deviceName) {
                    device = id;
                    break;
                }
            }
        }
        RtAudio::StreamParameters params;
        params.deviceId = device;
        params.nChannels = std::min(2u, audio_->getDeviceInfo(device).outputChannels);
        if (params.nChannels == 0)
            return fail("Il dispositivo di output selezionato non ha canali di uscita");
        params.firstChannel = 0;
        unsigned frames = static_cast<unsigned>(clampInt(bufferFrames, 64, 512));
        RtAudio::StreamOptions options;
        options.streamName = "SoundfontMidiPerformer";
        if (audio_->openStream(&params, nullptr, RTAUDIO_FLOAT32,
                               static_cast<unsigned>(sampleRate), &frames,
                               &AudioEngine::audioCallback, this, &options) != RTAUDIO_NO_ERROR)
            return fail(audio_->getErrorText());
        if (sampleRate != synthSampleRate_) {
            std::string synthError;
            if (!recreateSynth(sampleRate, &synthError)) return fail(synthError);
        }
        if (audio_->startStream() != RTAUDIO_NO_ERROR)
            return fail(audio_->getErrorText());
        audioRunning_ = true;
        return true;
    } catch (const std::exception& e) {
        return fail("Audio WASAPI: " + std::string(e.what()));
    }
}

void AudioEngine::closeAudio() {
    if (audio_ && audioRunning_) audio_->stopStream();
    audioRunning_ = false;
    audio_.reset();
    // Nessun callback audio è più in corso: sicuro spegnere le voci residue e
    // azzerare la mappa, altrimenti note premute prima del cambio dispositivo
    // resterebbero appese al riavvio dello stream.
    applyPanic();
}

bool AudioEngine::openMidiInputs(const std::vector<std::string>& deviceNames, std::string* error) {
    closeMidi();
    try {
        // Una istanza RtMidiIn temporanea per enumerare le porte disponibili.
        RtMidiIn probe;
        const unsigned count = probe.getPortCount();
        std::vector<std::string> available;
        for (unsigned i = 0; i < count; ++i) available.push_back(probe.getPortName(i));

        auto shouldOpen = [&](const std::string& name) {
            if (deviceNames.empty()) return true;  // compat: vuoto = tutti/disponibile
            return std::find(deviceNames.begin(), deviceNames.end(), name) != deviceNames.end();
        };

        bool openedAny = false;
        for (unsigned i = 0; i < count; ++i) {
            const std::string name = available[i];
            if (!shouldOpen(name)) continue;
            auto midi = std::make_unique<RtMidiIn>();
            midi->ignoreTypes(true, true, true);  // SysEx, clock, active sensing
            midi->openPort(i, "SoundfontMidiPerformer MIDI In");
            midi->setCallback(&AudioEngine::midiCallback, this);
            midiInputs_.push_back(std::move(midi));
            openedAny = true;
        }

        // Nessuna porta selezionata trovata: non è un errore fatale, ma lo segnalo.
        if (!openedAny && !deviceNames.empty() && error) {
            *error = "Nessuna delle porte MIDI selezionate è disponibile";
        }
        return true;
    } catch (const RtMidiError& e) {
        if (error) *error = e.getMessage();
        closeMidi();
        return false;
    }
}

void AudioEngine::closeMidi() {
    for (auto& midi : midiInputs_) {
        if (!midi) continue;
        try { midi->closePort(); } catch (const RtMidiError&) {}
    }
    midiInputs_.clear();
}

bool AudioEngine::audioRunning() const { return audioRunning_; }

bool AudioEngine::setPolyphony(int voices) {
    const int clamped = clampInt(voices, 16, 256);
    maxPolyphony_ = clamped;
    // Il valore resta valido anche quando il synth viene ricreato per un cambio sample rate.
    fluid_settings_setint(settings_, "synth.polyphony", clamped);
    if (!synth_) return true;
    if (fluid_synth_set_polyphony(synth_, clamped) != FLUID_OK) {
        std::lock_guard<std::mutex> lock(errorMutex_);
        lastError_ = "Impossibile applicare la polifonia richiesta";
        return false;
    }
    return true;
}

bool AudioEngine::loadSoundFont(const std::string& path, std::string* error) {
    SoundFontRef font;
    font.id = "active";
    font.path = path;
    font.valid = true;
    return setSoundFontLibrary({font}, "active", error);
}

void AudioEngine::reloadFontSlots() {
    if (!synth_) return;
    bool first = true;
    for (auto& slot : fontSlots_) {
        slot.sfontId = fluid_synth_sfload(synth_, slot.path.c_str(), first ? 1 : 0);
        if (slot.sfontId != FLUID_FAILED) {
            fluid_synth_set_bank_offset(synth_, slot.sfontId, slot.bankBase);
            first = false;
        }
    }
}

bool AudioEngine::setSoundFontLibrary(const std::vector<SoundFontRef>& fonts,
                                      const std::string& activeId, std::string* error) {
    if (!synth_) {
        if (error) *error = "Motore sonoro non inizializzato";
        return false;
    }
    for (const auto& slot : fontSlots_) {
        if (slot.sfontId >= 0) fluid_synth_sfunload(synth_, slot.sfontId, 1);
    }
    fontSlots_.clear();

    // Viene caricato solo il SoundFont attivo: i banchi alternativi restano
    // nella libreria ma non occupano RAM finché l'utente non li seleziona.
    auto chosen = std::find_if(fonts.begin(), fonts.end(),
                               [&](const SoundFontRef& f) { return f.id == activeId; });
    if (chosen == fonts.end())
        chosen = std::find_if(fonts.begin(), fonts.end(),
                              [](const SoundFontRef& f) { return f.valid && !f.path.empty(); });
    if (chosen != fonts.end() && chosen->valid && !chosen->path.empty()) {
        FontSlot slot;
        slot.id = chosen->id.empty() ? "active" : chosen->id;
        slot.path = chosen->path;
        slot.bankBase = 0;
        fontSlots_.push_back(slot);
    }

    reloadFontSlots();
    soundFontId_ = -1;
    soundFontPath_.clear();
    for (const auto& slot : fontSlots_) {
        if (slot.sfontId != FLUID_FAILED) {
            soundFontId_ = slot.sfontId;
            soundFontPath_ = slot.path;
            break;
        }
    }
    const EngineState* st = state_.load(std::memory_order_acquire);
    if (st) applyStateToSynth(*st);
    if (soundFontId_ < 0) {
        logMessage("SoundFont: nessun file valido caricato");
        if (error) *error = "Nessun SoundFont valido nel library";
        return false;
    }
    logMessage("SoundFont caricato: " + soundFontPath_);
    return true;
}

void AudioEngine::applyStateToSynth(const EngineState& st) {
    if (!synth_) return;
    fluid_synth_set_reverb_on(synth_, st.global.reverbOn ? 1 : 0);
    fluid_synth_set_chorus_on(synth_, st.global.chorusOn ? 1 : 0);
    static const double rooms[4] = {0.35, 0.62, 0.82, 0.55};
    fluid_synth_set_reverb_roomsize(synth_, rooms[clampInt(st.global.reverbType, 0, 3)]);
    fluid_synth_set_chorus_depth(synth_, 2.0 + st.global.chorusDepth);
    for (int i = 0; i < kTracks; ++i) {
        const auto& t = st.tracks[i];
        fluid_synth_cc(synth_, i, 0, clampInt(t.bankMSB, 0, 127));
        fluid_synth_cc(synth_, i, 32, clampInt(t.bankLSB, 0, 127));
        fluid_synth_program_change(synth_, i, clampInt(t.program, 1, 128) - 1);
        fluid_synth_cc(synth_, i, 7, clampInt(t.volume, 0, 127));
        fluid_synth_cc(synth_, i, 11, clampInt(t.expression, 0, 127));
        fluid_synth_cc(synth_, i, 10,
                       static_cast<int>((clampInt(t.pan, -63, 63) + 63) * 127.0 / 126.0));
        fluid_synth_cc(synth_, i, 91, clampInt(t.reverbSend, 0, 127));
        fluid_synth_cc(synth_, i, 93, clampInt(t.chorusSend, 0, 127));
    }
}

bool AudioEngine::recreateSynth(int sampleRate, std::string* error) {
    if (synth_) {
        delete_fluid_synth(synth_);
        synth_ = nullptr;
    }
    soundFontId_ = -1;
    fluid_settings_setnum(settings_, "synth.sample-rate", static_cast<double>(sampleRate));
    fluid_settings_setint(settings_, "synth.polyphony", maxPolyphony_);
    synth_ = new_fluid_synth(settings_);
    if (!synth_) {
        if (error) *error = "Impossibile inizializzare il motore sonoro";
        return false;
    }
    synthSampleRate_ = sampleRate;
    soundFontId_ = -1;
    activeNotes_.clearAll();  // il vecchio synth (e le sue voci) non esiste più
    holdNotes_.clearAll();
    reloadFontSlots();
    for (const auto& slot : fontSlots_) {
        if (slot.sfontId != FLUID_FAILED) { soundFontId_ = slot.sfontId; break; }
    }
    const EngineState* st = state_.load(std::memory_order_acquire);
    if (st) applyStateToSynth(*st);
    return true;
}

void AudioEngine::updateState(const Scene& scene, const std::vector<MidiBinding>& bindings,
                              int globalTranspose) {
    auto* next = new EngineState();
    next->tracks = scene.tracks;
    next->global = scene.global;
    next->bindings = bindings;
    next->globalTranspose = clampInt(globalTranspose, -kMaxTranspose, kMaxTranspose);
    EngineState* old = state_.exchange(next, std::memory_order_acq_rel);
    if (old) {
        std::lock_guard<std::mutex> lock(retiredMutex_);
        retiredStates_.emplace_back(old);
    }
    applyStateToSynth(*next);
    // Se un controllo viene disabilitato mentre il suo valore era attivo,
    // riportiamo il canale GM a riposo: sustain e modulation vengono rilasciati
    // e il pitch bend torna al centro, così non restano effetti "incollati".
    if (old && synth_) {
        for (int i = 0; i < kTracks; ++i) {
            const auto& before = old->tracks[i];
            const auto& after = next->tracks[i];
            if (before.receiveSustain && !after.receiveSustain)
                fluid_synth_cc(synth_, i, 64, 0);
            if (before.receiveModulation && !after.receiveModulation)
                fluid_synth_cc(synth_, i, 1, 0);
            if (before.receivePitchBend && !after.receivePitchBend)
                fluid_synth_pitch_bend(synth_, i, 8192);
            // Hold: il rilascio delle note latched avviene nel thread audio,
            // così non corre con l'elaborazione dei messaggi MIDI.
            if (before.hold &&
                (!after.hold || holdNeedsRelease(before, after, old->globalTranspose,
                                                  next->globalTranspose)))
                holdReleaseMask_.fetch_or(std::uint32_t(1) << i, std::memory_order_acq_rel);
        }
    }
    if (!audioRunning_) drainHoldReleases();
}

void AudioEngine::panic() {
    panicRequested_.store(true, std::memory_order_release);
    // Senza stream attivo non c'è un thread audio che esegua la richiesta.
    if (!audioRunning_) applyPanic();
}

void AudioEngine::applyPanic() {
    activeNotes_.clearAll();
    holdNotes_.clearAll();
    if (!synth_) return;
    for (int ch = 0; ch < kTracks; ++ch) {
        fluid_synth_all_notes_off(synth_, ch);
        fluid_synth_all_sounds_off(synth_, ch);
    }
}

void AudioEngine::releaseHeldNote(int track, const HeldNote& note) {
    if (track < 0 || track >= kTracks) return;
    int played = note.playedNote;
    if (!activeNotes_.noteOff(track, note.channel, note.rawNote, &played))
        played = note.playedNote;
    if (synth_) fluid_synth_noteoff(synth_, track, played);
}

void AudioEngine::releaseHeldNotes(int track) {
    for (const HeldNote& note : holdNotes_.takeHeld(track)) releaseHeldNote(track, note);
}

void AudioEngine::drainHoldReleases() {
    const std::uint32_t mask = holdReleaseMask_.exchange(0, std::memory_order_acq_rel);
    for (int i = 0; i < kTracks; ++i)
        if (mask & (std::uint32_t(1) << i)) releaseHeldNotes(i);
}

bool AudioEngine::holdNeedsRelease(const TrackSettings& before, const TrackSettings& after,
                                   int oldGlobalTranspose, int newGlobalTranspose) {
    return before.enabled != after.enabled ||
           before.receiveChannel != after.receiveChannel ||
           before.splitLeft != after.splitLeft || before.splitRight != after.splitRight ||
           before.transpose + oldGlobalTranspose != after.transpose + newGlobalTranspose ||
           before.bankMSB != after.bankMSB || before.bankLSB != after.bankLSB ||
           before.program != after.program;
}

void AudioEngine::playbackNoteOn(int channel, int note, int velocity) {
    if (synth_ && channel >= 0 && channel < kTracks)
        fluid_synth_noteon(synth_, channel, std::clamp(note, 0, 127),
                           std::clamp(velocity, 1, 127));
}

void AudioEngine::playbackNoteOff(int channel, int note) {
    if (synth_ && channel >= 0 && channel < kTracks)
        fluid_synth_noteoff(synth_, channel, std::clamp(note, 0, 127));
}

void AudioEngine::playbackControl(int channel, int cc, int value) {
    if (synth_ && channel >= 0 && channel < kTracks)
        fluid_synth_cc(synth_, channel, std::clamp(cc, 0, 127), std::clamp(value, 0, 127));
}

void AudioEngine::playbackProgram(int channel, int program) {
    if (synth_ && channel >= 0 && channel < kTracks)
        fluid_synth_program_change(synth_, channel, std::clamp(program, 0, 127));
}

void AudioEngine::playbackAllNotesOff() {
    if (!synth_) return;
    for (int channel = 0; channel < kTracks; ++channel) {
        fluid_synth_all_notes_off(synth_, channel);
        fluid_synth_all_sounds_off(synth_, channel);
    }
}

bool AudioEngine::popControl(ControlEvent& event) { return controlQueue_.pop(event); }

std::string AudioEngine::lastError() const {
    std::lock_guard<std::mutex> lock(errorMutex_);
    return lastError_;
}

void AudioEngine::midiCallback(double, std::vector<unsigned char>* message, void* userData) {
    auto* self = static_cast<AudioEngine*>(userData);
    if (!self || !message || message->empty()) return;
    const MidiEvent e = decodeMidi(*message, self->lastMidiStatus_);
    self->midiQueue_.push(e);
    // Il thread audio svuota midiQueue_ prima che la UI possa leggerla: il learn
    // usa una coda separata, altrimenti non vedrebbe mai i messaggi in arrivo.
    self->learnQueue_.push(e);
    self->midiMessages_.fetch_add(1, std::memory_order_relaxed);
}

void AudioEngine::processMidi(const MidiEvent& e) {
    if (!isChannelMessage(e.status)) return;  // system common/realtime: ignorati
    const int status = e.status & 0xf0;
    const int channel = e.status & 0x0f;
    const EngineState* st = state_.load(std::memory_order_acquire);
    if (!st) return;

    const bool noteOff = isNoteOff(e);

    // 1) Note Off (anche "Note On con velocity 0"): viene rilasciato prima dei
    //    binding, sulle sole tracce che hanno davvero avviato la nota. Così un
    //    binding con "consume" non può lasciare note appese, e un cambiamento
    //    di split/canale/enabled durante la nota non perde il rilascio.
    if (noteOff) {
        for (int i = 0; i < kTracks; ++i) {
            int playedNote = e.data1;
            // Con l'hold attivo il Note Off viene "mangiato": la nota resta
            // sonora e il prossimo accordo sostituirà il gruppo trattenuto.
            if (st->tracks[i].hold && holdNotes_.noteOff(i, channel, e.data1, &playedNote))
                continue;
            // La chiave è la nota grezza in ingresso: il rilascio usa la nota
            // effettiva memorizzata all'Note On, anche se il traspose è cambiato.
            if (activeNotes_.noteOff(i, channel, e.data1, &playedNote))
                fluid_synth_noteoff(synth_, i, playedNote);
        }
    }

    // 2) Binding: NOTE (on e off), CC e PROGRAM.
    int controlType = 0;
    if (noteOff || status == 0x90) controlType = 1;
    else if (status == 0xb0) controlType = 2;
    else if (status == 0xc0) controlType = 3;

    if (controlType != 0) {
        for (const auto& b : st->bindings) {
            if (!bindingMatches(b, controlType, channel + 1, e.data1, e.data2)) continue;
            const auto action = actionFromName(b.action);
            if (!action) continue;
            ControlEvent ce;
            ce.action = static_cast<int>(*action);
            controlQueue_.push(ce);
            if (b.consume) return;
        }
    }

    if (noteOff) return;  // già gestito al punto 1

    // 3) Note On, CC, PROGRAM, aftertouch e pitch bend verso le tracce.
    for (int i = 0; i < kTracks; ++i) {
        const auto& t = st->tracks[i];
        if (!channelMatches(t, channel)) continue;
        switch (status) {
            case 0x90:
                // Lo split filtra la nota suonata (coordinata della tastiera);
                // il traspose agisce dopo, solo sull'altezza inviata al synth.
                if (noteInRange(t, e.data1)) {
                    const int played = clampInt(e.data1 + st->globalTranspose + t.transpose,
                                                0, 127);
                    if (t.hold) {
                        // Nuovo accordo: prima rilascia quello trattenuto.
                        for (const HeldNote& old : holdNotes_.noteOn(i, channel, e.data1, played))
                            releaseHeldNote(i, old);
                    } else if (holdNotes_.hasHeld(i)) {
                        releaseHeldNotes(i);
                    }
                    fluid_synth_noteon(synth_, i, played, e.data2);
                    activeNotes_.noteOn(i, channel, e.data1, played);
                }
                break;
            case 0xb0:
                if (!acceptsControlChange(t, e.data1)) break;
                if (e.data1 == 120 || e.data1 == 123) {
                    fluid_synth_all_notes_off(synth_, i);
                    activeNotes_.clearTrack(i);
                    holdNotes_.clearTrack(i);
                } else if (e.data1 == 121) {
                    fluid_synth_cc(synth_, i, 7, t.volume);
                    fluid_synth_cc(synth_, i, 10, static_cast<int>((t.pan + 63) * 127.0 / 126.0));
                    fluid_synth_cc(synth_, i, 91, t.reverbSend);
                    fluid_synth_cc(synth_, i, 93, t.chorusSend);
                } else {
                    fluid_synth_cc(synth_, i, e.data1, e.data2);
                }
                break;
            case 0xc0:
                fluid_synth_program_change(synth_, i, e.data1);
                break;
            case 0xd0:
                fluid_synth_channel_pressure(synth_, i, e.data1);
                break;
            case 0xe0:
                if (acceptsPitchBend(t))
                    fluid_synth_pitch_bend(synth_, i, (e.data2 << 7) | e.data1);
                break;
            default:
                break;
        }
    }
}

int AudioEngine::audioCallback(void* out, void* in, unsigned int frames, double,
                               RtAudioStreamStatus, void* userData) {
    auto* self = static_cast<AudioEngine*>(userData);
    (void)in;
    if (!self || !out) return 0;
    if (self->panicRequested_.exchange(false, std::memory_order_acq_rel)) self->applyPanic();
    self->drainHoldReleases();
    MidiEvent event;
    while (self->midiQueue_.pop(event)) self->processMidi(event);
    self->render(static_cast<float*>(out), frames);
    return 0;
}

void AudioEngine::render(float* out, unsigned int frames) {
    if (frames > left_.size()) frames = static_cast<unsigned int>(left_.size());
    std::memset(left_.data(), 0, frames * sizeof(float));
    std::memset(right_.data(), 0, frames * sizeof(float));
    float* dry[2] = {left_.data(), right_.data()};
    float* fx[2] = {left_.data(), right_.data()};
    if (synth_) fluid_synth_process(synth_, static_cast<int>(frames), 2, fx, 2, dry);
    for (unsigned int i = 0; i < frames; ++i) {
        out[i * 2] = left_[i];
        out[i * 2 + 1] = right_[i];
    }
}

}  // namespace sint
