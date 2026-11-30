#pragma once

#include <array>
#include <vector>

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QLabel>
#include <QSlider>
#include <QSpinBox>
#include <QTableWidget>
#include <QWidget>

#include "../core/Types.h"

namespace sint {

class TracksPane : public QWidget {
    Q_OBJECT

public:
    explicit TracksPane(QWidget* parent = nullptr);

    void setTracks(const std::array<TrackSettings, kTracks>& tracks);
    void setGlobalFx(const GlobalFx& fx);
    std::array<TrackSettings, kTracks> tracks() const;
    GlobalFx globalFx() const;

signals:
    void tracksChanged(const std::array<TrackSettings, kTracks>& tracks);
    void globalFxChanged(const GlobalFx& fx);

private slots:
    void emitChanged();
    void emitGlobalChanged();
    void onSelectionChanged();
    void onSplitReset();

private:
    QWidget* makeNumeric(int min, int max, QSlider** slider, QSpinBox** spin);
    void onSplitChanged(int row, QComboBox* changed);

    QTableWidget* table_ = nullptr;
    std::array<QCheckBox*, kTracks> enabled_{};
    std::array<QComboBox*, kTracks> channels_{};
    std::array<QSpinBox*, kTracks> transposes_{};
    std::array<QComboBox*, kTracks> programs_{};
    std::array<QSlider*, kTracks> volumes_{};
    std::array<QSlider*, kTracks> pans_{};
    std::array<QSpinBox*, kTracks> reverb_{};
    std::array<QSpinBox*, kTracks> chorus_{};
    std::array<QComboBox*, kTracks> splitFrom_{};
    std::array<QComboBox*, kTracks> splitTo_{};
    std::array<QCheckBox*, kTracks> receiveSustain_{};
    std::array<QCheckBox*, kTracks> receivePitchBend_{};
    std::array<QCheckBox*, kTracks> receiveModulation_{};
    std::array<QCheckBox*, kTracks> hold_{};
    std::array<TrackSettings, kTracks> cached_;

    QSpinBox* bankMsb_ = nullptr;
    QSpinBox* bankLsb_ = nullptr;
    QSpinBox* expression_ = nullptr;
    QLabel* splitPreview_ = nullptr;
    QCheckBox* reverbOn_ = nullptr;
    QComboBox* reverbType_ = nullptr;
    QCheckBox* chorusOn_ = nullptr;
    QSpinBox* chorusDepth_ = nullptr;
    int selectedRow_ = -1;
    bool updating_ = false;
};

}  // namespace sint
