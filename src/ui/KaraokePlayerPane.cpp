#include "KaraokePlayerPane.h"

#include "MidiNames.h"

#include <QAbstractItemView>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyle>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <algorithm>

namespace sint {

KaraokePlayerPane::KaraokePlayerPane(AudioEngine& engine, QWidget* parent)
    : QWidget(parent), engine_(engine) {
    for (auto& notes : activePlayed_) notes.fill(-1);
    connect(&timer_, &QTimer::timeout, this, &KaraokePlayerPane::onTick);
    buildUi();
}

void KaraokePlayerPane::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);

    auto* toolbar = new QHBoxLayout();
    auto* open = new QPushButton(QStringLiteral("Apri MIDI / Karaoke..."), this);
    connect(open, &QPushButton::clicked, this, &KaraokePlayerPane::openFile);
    playButton_ = new QPushButton(this);
    playButton_->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    playButton_->setToolTip(QStringLiteral("Riproduci / Pausa"));
    playButton_->setFixedWidth(34);
    connect(playButton_, &QPushButton::clicked, this, &KaraokePlayerPane::playPause);
    auto* stop = new QPushButton(this);
    stop->setIcon(style()->standardIcon(QStyle::SP_MediaStop));
    stop->setToolTip(QStringLiteral("Ferma riproduzione"));
    stop->setFixedWidth(34);
    connect(stop, &QPushButton::clicked, this, &KaraokePlayerPane::stop);

    barSpin_ = new QSpinBox(this);
    barSpin_->setRange(1, 9999);
    barSpin_->setPrefix(QStringLiteral("Batt. "));
    barSpin_->setFixedWidth(90);
    beatSpin_ = new QSpinBox(this);
    beatSpin_->setRange(1, 16);
    beatSpin_->setPrefix(QStringLiteral("Bat. "));
    beatSpin_->setFixedWidth(80);
    connect(barSpin_, qOverload<int>(&QSpinBox::valueChanged),
            this, &KaraokePlayerPane::onSeekEdited);
    connect(beatSpin_, qOverload<int>(&QSpinBox::valueChanged),
            this, &KaraokePlayerPane::onSeekEdited);

    speedSpin_ = new QDoubleSpinBox(this);
    speedSpin_->setRange(1.0, 2400.0);
    speedSpin_->setSingleStep(1.0);
    speedSpin_->setDecimals(0);
    speedSpin_->setSuffix(QStringLiteral(" BPM"));
    speedSpin_->setToolTip(QStringLiteral("Tempo di riproduzione (BPM del file × velocità)"));
    speedSpin_->setValue(120.0);
    speedSpin_->setFixedWidth(100);
    connect(speedSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, &KaraokePlayerPane::onBpmEdited);

    transposeSpin_ = new QSpinBox(this);
    transposeSpin_->setRange(-24, 24);
    transposeSpin_->setPrefix(QStringLiteral("TRS "));
    transposeSpin_->setValue(0);
    transposeSpin_->setFixedWidth(78);
    transposeSpin_->setToolTip(QStringLiteral("Trasposizione della canzone, solo per la sessione"));
    connect(transposeSpin_, qOverload<int>(&QSpinBox::valueChanged),
            this, &KaraokePlayerPane::setTranspose);

    statusLabel_ = new QLabel(QStringLiteral("Nessun file caricato"), this);
    statusLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    toolbar->addWidget(open);
    toolbar->addWidget(playButton_);
    toolbar->addWidget(stop);
    toolbar->addWidget(barSpin_);
    toolbar->addWidget(beatSpin_);
    toolbar->addWidget(new QLabel(QStringLiteral("Tempo"), this));
    toolbar->addWidget(speedSpin_);
    toolbar->addWidget(transposeSpin_);
    toolbar->addWidget(statusLabel_, 1);
    root->addLayout(toolbar);

    lyricsView_ = new QTextEdit(this);
    lyricsView_->setReadOnly(true);
    lyricsView_->setFontFamily(QStringLiteral("Consolas"));
    lyricsView_->setFontPointSize(16);
    lyricsView_->setAlignment(Qt::AlignCenter);
    lyricsView_->setHtml(QStringLiteral(
        "<div style='color:#888;'>Apri un file MIDI o Karaoke per iniziare.</div>"));
    root->addWidget(lyricsView_, 2);

    auto* mixerBox = new QGroupBox(QStringLiteral("Mixer GM — solo per questa riproduzione"), this);
    auto* mixerLayout = new QVBoxLayout(mixerBox);
    mixer_ = new QTableWidget(16, 3, mixerBox);
    mixer_->setHorizontalHeaderLabels({QStringLiteral("Canale / Programma"),
                                       QStringLiteral("Volume"), QStringLiteral("Mute")});
    mixer_->verticalHeader()->setVisible(false);
    mixer_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    mixer_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    mixer_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    mixer_->setColumnWidth(1, 220);
    mixer_->setColumnWidth(2, 60);
    mixer_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mixer_->setSelectionMode(QAbstractItemView::NoSelection);
    for (int row = 0; row < 16; ++row) {
        mixer_->setRowHeight(row, 22);
        volume_[row] = 100;
        muted_[row] = false;
        auto* label = new QTableWidgetItem(
            QStringLiteral("%1 — %2").arg(row + 1).arg(gmProgramName(1)));
        label->setFlags(Qt::ItemIsEnabled);
        mixer_->setItem(row, 0, label);

        auto* slider = new QSlider(Qt::Horizontal, mixerBox);
        slider->setRange(0, 127);
        slider->setValue(100);
        slider->setProperty("ch", row);
        connect(slider, &QSlider::valueChanged, this, &KaraokePlayerPane::onVolumeChanged);
        mixer_->setCellWidget(row, 1, slider);

        auto* mute = new QCheckBox(mixerBox);
        mute->setProperty("ch", row);
        connect(mute, &QCheckBox::toggled, this, &KaraokePlayerPane::onMuteToggled);
        mixer_->setCellWidget(row, 2, mute);
    }
    mixerLayout->addWidget(mixer_);
    mixerBox->setMaximumHeight(420);
    root->addWidget(mixerBox, 1);
    setLayout(root);
}

void KaraokePlayerPane::openFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Apri MIDI / Karaoke"), QString(),
        QStringLiteral("File MIDI/Karaoke (*.mid *.midi *.smf *.kar);;Tutti i file (*.*)"));
    if (path.isEmpty()) return;
    QString error;
    if (!loadFile(path, &error))
        QMessageBox::warning(this, QStringLiteral("Lettore Karaoke"), error);
}

bool KaraokePlayerPane::loadFile(const QString& path, QString* error) {
    ParsedMidi midi;
    std::string parseError;
    if (!parseMidiFile(path.toStdString(), &midi, &parseError)) {
        if (error) *error = QString::fromStdString(parseError);
        return false;
    }
    stop();
    if (!timeline_.load(midi)) {
        if (error) *error = QStringLiteral("Il file non contiene eventi riproducibili");
        return false;
    }
    volume_.fill(100);
    muted_.fill(false);
    for (const auto& event : timeline_.events()) {
        if (event.kind == 2 && event.data1 == 7 && event.tick == 0 &&
            event.channel >= 0 && event.channel < 16)
            volume_[event.channel] = std::clamp(event.data2, 0, 127);
    }
    program_.fill(1);
    // Prende l'ultimo programma usato da ogni canale: i file .kar spesso
    // cambiano timbro dopo l'inizio invece di impostarlo a tick 0.
    for (const auto& change : midi.programs)
        if (change.channel >= 0 && change.channel < 16)
            program_[change.channel] = change.program + 1;
    for (int channel = 0; channel < 16; ++channel) {
        updateProgramLabel(channel, program_[channel]);
        QSignalBlocker blocker(mixer_->cellWidget(channel, 1));
        qobject_cast<QSlider*>(mixer_->cellWidget(channel, 1))->setValue(volume_[channel]);
        qobject_cast<QCheckBox*>(mixer_->cellWidget(channel, 2))->setChecked(false);
        engine_.playbackControl(channel, 7, volume_[channel]);
    }
    statusLabel_->setText(QStringLiteral("Caricato: %1").arg(path.section('/', -1)));
    renderLyrics();
    refreshTransport();
    return true;
}

void KaraokePlayerPane::resetState(bool silence) {
    playing_ = false;
    timer_.stop();
    if (silence) {
        engine_.playbackAllNotesOff();
        transpose_ = 0;
        speed_ = 1.0;
    }
    for (auto& notes : activePlayed_) notes.fill(-1);
    tickPos_ = -1.0;
    visibleTick_ = 0;
    nextEvent_ = 0;
    currentLine_ = -1;
    renderLyrics();
    refreshTransport();
}

void KaraokePlayerPane::stop() {
    resetState(true);
    statusLabel_->setText(timeline_.empty() ? QStringLiteral("Nessun file caricato")
                                            : QStringLiteral("Riproduzione fermata"));
}

void KaraokePlayerPane::playPause() {
    if (!loaded()) {
        openFile();
        return;
    }
    if (playing_) {
        playing_ = false;
        timer_.stop();
        engine_.playbackAllNotesOff();
        for (auto& notes : activePlayed_) notes.fill(-1);
        statusLabel_->setText(QStringLiteral("In pausa"));
    } else {
        if (!engine_.synthReady()) {
            statusLabel_->setText(QStringLiteral("Audio/SoundFont non pronto"));
            return;
        }
        playing_ = true;
        clock_.restart();
        timer_.start(20);
        statusLabel_->setText(QStringLiteral("Riproduzione in corso"));
    }
    refreshTransport();
}

void KaraokePlayerPane::onTick() {
    if (!playing_) return;
    const double elapsed = clock_.restart();
    const long long from = static_cast<long long>(tickPos_);
    const long long next = timeline_.advanceTicks(from, elapsed / 1000.0, speed_);
    emitEventsUntil(from, next);
    tickPos_ = static_cast<double>(next);
    visibleTick_ = next;
    renderLyrics();
    refreshTransport();
    if (next >= timeline_.durationTicks()) stop();
}

void KaraokePlayerPane::emitEventsUntil(long long fromTick, long long toTick) {
    const auto& events = timeline_.events();
    while (nextEvent_ < events.size() && events[nextEvent_].tick <= toTick) {
        const KaraokeEvent& event = events[nextEvent_++];
        if (event.tick <= fromTick || event.channel < 0 || event.channel >= 16) continue;
        switch (event.kind) {
            case 0: {  // Note On
                if (muted_[event.channel]) break;
                const int played = std::clamp(event.data1 + transpose_, 0, 127);
                engine_.playbackNoteOn(event.channel, played, event.data2);
                activePlayed_[event.channel][event.data1] = played;
                break;
            }
            case 1: {  // Note Off
                const int played = activePlayed_[event.channel][event.data1];
                if (played >= 0) {
                    engine_.playbackNoteOff(event.channel, played);
                    activePlayed_[event.channel][event.data1] = -1;
                }
                break;
            }
            case 2:
                engine_.playbackControl(event.channel, event.data1, event.data2);
                break;
            case 3:
                engine_.playbackProgram(event.channel, event.data1);
                updateProgramLabel(event.channel, event.data1 + 1);
                break;
            default:
                break;
        }
    }
}

void KaraokePlayerPane::silenceChannel(int channel) {
    if (channel < 0 || channel >= 16) return;
    for (int note = 0; note < 128; ++note) {
        if (activePlayed_[channel][note] >= 0) {
            engine_.playbackNoteOff(channel, activePlayed_[channel][note]);
            activePlayed_[channel][note] = -1;
        }
    }
}

void KaraokePlayerPane::seekBarBeat(int bar, int beat) {
    if (!loaded()) return;
    const bool wasPlaying = playing_;
    if (wasPlaying) {
        playing_ = false;
        timer_.stop();
        engine_.playbackAllNotesOff();
        for (auto& notes : activePlayed_) notes.fill(-1);
    }
    const long long tick = timeline_.tickForBarBeat(bar, beat);
    tickPos_ = static_cast<double>(tick) - 1.0;
    visibleTick_ = tick;
    nextEvent_ = static_cast<std::size_t>(std::lower_bound(
        timeline_.events().begin(), timeline_.events().end(), tick,
        [](const KaraokeEvent& event, long long value) { return event.tick < value; }) -
        timeline_.events().begin());
    renderLyrics();
    refreshTransport();
    if (wasPlaying) playPause();
}

void KaraokePlayerPane::setSpeed(double speed) {
    speed_ = std::clamp(speed, 0.25, 4.0);
    updateBpmSpin();
}

void KaraokePlayerPane::stepSpeed(double delta) { setSpeed(speed_ + delta); }

void KaraokePlayerPane::onBpmEdited(double value) {
    const double base = std::max(1, timeline_.tempoBpmAt(visibleTick_));
    speed_ = std::clamp(value / base, 0.25, 4.0);
    updateBpmSpin();
}

void KaraokePlayerPane::updateBpmSpin() {
    if (!speedSpin_) return;
    const double base = std::max(1, timeline_.tempoBpmAt(visibleTick_));
    QSignalBlocker blocker(speedSpin_);
    speedSpin_->setValue(std::clamp(base * speed_, 1.0, 2400.0));
}

void KaraokePlayerPane::setTranspose(int semitones) {
    transpose_ = std::clamp(semitones, -24, 24);
    QSignalBlocker blocker(transposeSpin_);
    transposeSpin_->setValue(transpose_);
}

void KaraokePlayerPane::stepTranspose(int semitones) { setTranspose(transpose_ + semitones); }

void KaraokePlayerPane::onSeekEdited() { seekBarBeat(barSpin_->value(), beatSpin_->value()); }

void KaraokePlayerPane::updateProgramLabel(int channel, int program) {
    if (channel < 0 || channel >= 16 || !mixer_->item(channel, 0)) return;
    program_[channel] = program;
    mixer_->item(channel, 0)->setText(
        QStringLiteral("%1 — %2").arg(channel + 1).arg(gmProgramName(program)));
}

void KaraokePlayerPane::onVolumeChanged(int value) {
    const int channel = sender() ? sender()->property("ch").toInt() : -1;
    if (channel < 0 || channel >= 16) return;
    volume_[channel] = value;
    engine_.playbackControl(channel, 7, value);
}

void KaraokePlayerPane::onMuteToggled(bool mute) {
    const int channel = sender() ? sender()->property("ch").toInt() : -1;
    if (channel < 0 || channel >= 16) return;
    muted_[channel] = mute;
    if (mute) silenceChannel(channel);
}

void KaraokePlayerPane::renderLyrics() {
    const auto& lines = timeline_.lines();
    if (lines.empty()) {
        lyricsView_->setHtml(QStringLiteral(
            "<div style='color:#888;'>Nessun testo karaoke nel file.</div>"));
        currentLine_ = -1;
        return;
    }
    int lineIndex = 0;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (visibleTick_ <= lines[i].endTick) { lineIndex = static_cast<int>(i); break; }
        lineIndex = static_cast<int>(i);
    }
    currentLine_ = lineIndex;

    QString html;
    const int begin = std::max(0, lineIndex - 2);
    const int end = std::min<int>(static_cast<int>(lines.size()), lineIndex + 3);
    for (int i = begin; i < end; ++i) {
        const bool current = i == lineIndex;
        const QString color = current ? QStringLiteral("#000") : QStringLiteral("#888");
        html += QStringLiteral("<div style='font-size:16pt;color:%1;").arg(color);
        if (current) html += QStringLiteral("background-color:#fff3b0;");
        html += QStringLiteral("'>");
        for (const auto& syllable : lines[i].syllables) {
            QString text = QString::fromStdString(syllable.text).toHtmlEscaped();
            text.replace(QStringLiteral(" "), QStringLiteral("&nbsp;"));
            const bool active = current && visibleTick_ >= syllable.startTick &&
                                visibleTick_ <= syllable.endTick;
            if (active)
                html += QStringLiteral("<span style='background-color:#ffeb3b;'>") + text +
                        QStringLiteral("</span>");
            else
                html += text;
        }
        html += QStringLiteral("</div>");
    }
    lyricsView_->setHtml(html);
}

void KaraokePlayerPane::refreshTransport() {
    QSignalBlocker b1(barSpin_), b2(beatSpin_), b3(transposeSpin_);
    int bar = 1;
    int beat = 1;
    timeline_.barBeatAt(visibleTick_, &bar, &beat);
    barSpin_->setValue(bar);
    beatSpin_->setValue(beat);
    transposeSpin_->setValue(transpose_);
    updateBpmSpin();
    playButton_->setIcon(style()->standardIcon(playing_ ? QStyle::SP_MediaPause
                                                        : QStyle::SP_MediaPlay));
}

}  // namespace sint
