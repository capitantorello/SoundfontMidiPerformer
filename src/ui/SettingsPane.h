#pragma once

#include <QString>
#include <QStringList>
#include <QWidget>

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QListWidget>
#include <QSpinBox>

#include "../core/Types.h"

namespace sint {

class SettingsPane : public QWidget {
    Q_OBJECT

public:
    explicit SettingsPane(QWidget* parent = nullptr);

    void setSettings(const AppSettings& settings);
    AppSettings settings() const;  // restituisce solo i campi gestiti da questa scheda

    void setDeviceLists(const QStringList& audioDevices, const QStringList& midiDevices);
    void setStatus(const QString& text, bool error);

signals:
    void audioApplyRequested();
    void polyphonyChanged(int voices);
    void globalTransposeChanged(int semitones);
    void midiApplyRequested();
    void soundFontAddRequested();
    void soundFontRemoveRequested(const QString& id);
    void optionsChanged();

private:
    QComboBox* audioDevice_ = nullptr;
    QComboBox* sampleRate_ = nullptr;
    QSpinBox* bufferFrames_ = nullptr;
    QSpinBox* polyphony_ = nullptr;
    QSpinBox* transpose_ = nullptr;
    QListWidget* midiDevicesList_ = nullptr;
    QListWidget* soundFonts_ = nullptr;
    QSpinBox* lines_ = nullptr;
    QSpinBox* chars_ = nullptr;
    QCheckBox* remember_ = nullptr;
    QCheckBox* wrap_ = nullptr;
    QCheckBox* fullscreen_ = nullptr;
    QCheckBox* detached_ = nullptr;
    QLabel* status_ = nullptr;
    QStringList midiDevices_;
    QStringList selectedMidiInputs_;
};

}  // namespace sint
