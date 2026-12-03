#pragma once

#include <array>

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextEdit>
#include <QTimer>
#include <QWidget>

#include "../audio/AudioEngine.h"
#include "../core/KaraokeTimeline.h"
#include "../core/MidiFile.h"

namespace sint {

class KaraokePlayerPane : public QWidget {
    Q_OBJECT

public:
    explicit KaraokePlayerPane(AudioEngine& engine, QWidget* parent = nullptr);

    void openFile();
    bool loadFile(const QString& path, QString* error);
    bool playing() const { return playing_; }
    bool loaded() const { return !timeline_.empty(); }
    int bar() const { return barSpin_ ? barSpin_->value() : 1; }

public slots:
    void playPause();
    void stop();
    void seekBarBeat(int bar, int beat);
    void setSpeed(double speed);
    void stepSpeed(double delta);
    void setTranspose(int semitones);
    void stepTranspose(int semitones);

signals:
    void statusMessage(const QString& text);

private slots:
    void onTick();
    void onSeekEdited();
    void onBpmEdited(double value);
    void onVolumeChanged(int value);
    void onMuteToggled(bool mute);

private:
    void buildUi();
    void resetState(bool silence);
    void emitEventsUntil(long long fromTick, long long toTick);
    void silenceChannel(int channel);
    void renderLyrics();
    void refreshTransport();
    void updateBpmSpin();
    void updateProgramLabel(int channel, int program);

    AudioEngine& engine_;
    KaraokeTimeline timeline_;
    QTimer timer_;
    QElapsedTimer clock_;
    double tickPos_ = -1.0;
    long long visibleTick_ = 0;
    std::size_t nextEvent_ = 0;
    bool playing_ = false;
    double speed_ = 1.0;
    int transpose_ = 0;
    int currentLine_ = -1;

    std::array<int, 16> volume_{};
    std::array<bool, 16> muted_{};
    std::array<int, 16> program_{};
    std::array<std::array<int, 128>, 16> activePlayed_;

    QTextEdit* lyricsView_ = nullptr;
    QPushButton* playButton_ = nullptr;
    QSpinBox* barSpin_ = nullptr;
    QSpinBox* beatSpin_ = nullptr;
    QDoubleSpinBox* speedSpin_ = nullptr;
    QSpinBox* transposeSpin_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QTableWidget* mixer_ = nullptr;
};

}  // namespace sint
