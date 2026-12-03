#include "SettingsPane.h"

#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QFrame>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace sint {

SettingsPane::SettingsPane(QWidget* parent) : QWidget(parent) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget(scroll);
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(6, 6, 6, 6);

    auto* audio = new QGroupBox(QStringLiteral("Audio"), this);
    auto* audioLayout = new QFormLayout(audio);
    audioDevice_ = new QComboBox(audio);
    sampleRate_ = new QComboBox(audio);
    sampleRate_->addItems({QStringLiteral("44100"), QStringLiteral("48000")});
    bufferFrames_ = new QSpinBox(audio);
    bufferFrames_->setRange(64, 512);
    bufferFrames_->setSingleStep(32);
    audioLayout->addRow(QStringLiteral("Dispositivo di output (WASAPI)"), audioDevice_);
    audioLayout->addRow(QStringLiteral("Sample rate"), sampleRate_);
    audioLayout->addRow(QStringLiteral("Buffer (frame)"), bufferFrames_);
    polyphony_ = new QSpinBox(audio);
    polyphony_->setRange(16, 256);
    polyphony_->setSingleStep(16);
    polyphony_->setToolTip(QStringLiteral(
        "Voci simultanee massime del motore GM. Un valore basso riduce il carico della CPU."));
    audioLayout->addRow(QStringLiteral("Polifonia massima (voci)"), polyphony_);
    connect(polyphony_, qOverload<int>(&QSpinBox::valueChanged), this,
            &SettingsPane::polyphonyChanged);
    auto* audioButtons = new QHBoxLayout();
    auto* applyAudio = new QPushButton(QStringLiteral("Applica audio"), audio);
    connect(applyAudio, &QPushButton::clicked, this, &SettingsPane::audioApplyRequested);
    audioButtons->addWidget(applyAudio);
    audioButtons->addStretch(1);
    audioLayout->addRow(QString(), audioButtons);
    root->addWidget(audio);

    auto* midi = new QGroupBox(QStringLiteral("MIDI In"), this);
    auto* midiLayout = new QVBoxLayout(midi);
    midiLayout->addWidget(new QLabel(
        QStringLiteral("Seleziona le porte MIDI da usare. Nessuna selezione = tutte le porte disponibili."),
        midi));
    midiDevicesList_ = new QListWidget(midi);
    midiDevicesList_->setMinimumHeight(90);
    midiLayout->addWidget(midiDevicesList_);
    auto* midiButtons = new QHBoxLayout();
    auto* applyMidi = new QPushButton(QStringLiteral("Applica MIDI"), midi);
    connect(applyMidi, &QPushButton::clicked, this, &SettingsPane::midiApplyRequested);
    midiButtons->addWidget(applyMidi);
    midiButtons->addStretch(1);
    midiLayout->addLayout(midiButtons);
    root->addWidget(midi);

    auto* transposeBox = new QGroupBox(QStringLiteral("Trasposizione globale"), this);
    auto* transposeLayout = new QFormLayout(transposeBox);
    transpose_ = new QSpinBox(transposeBox);
    transpose_->setRange(-kMaxTranspose, kMaxTranspose);
    transpose_->setSuffix(QStringLiteral(" st"));
    transpose_->setToolTip(QStringLiteral(
        "Semitoni applicati a tutte le tracce; si sommano al traspose della singola traccia. "
        "Le note già iniziate non vengono risintetizzate."));
    transposeLayout->addRow(QStringLiteral("Traspone tutte le tracce"), transpose_);
    transposeLayout->addRow(new QLabel(
        QStringLiteral("Intervallo -24..+24 semitoni. Lo split resta sulla nota suonata; "
                       "i binding NOTE usano la nota grezza in ingresso."), transposeBox));
    connect(transpose_, qOverload<int>(&QSpinBox::valueChanged), this,
            &SettingsPane::globalTransposeChanged);
    root->addWidget(transposeBox);

    auto* fonts = new QGroupBox(QStringLiteral("SoundFont (GM)"), this);
    auto* fontLayout = new QVBoxLayout(fonts);
    fontLayout->addWidget(new QLabel(
        QStringLiteral("Seleziona il SoundFont attivo: il peso indica la RAM indicativa richiesta."),
        fonts));
    soundFonts_ = new QListWidget(fonts);
    soundFonts_->setMinimumHeight(110);
    connect(soundFonts_, &QListWidget::currentItemChanged, this, &SettingsPane::optionsChanged);
    connect(soundFonts_, &QListWidget::itemSelectionChanged, this, &SettingsPane::optionsChanged);
    connect(soundFonts_, &QListWidget::clicked, this, &SettingsPane::optionsChanged);
    fontLayout->addWidget(soundFonts_, 1);
    auto* fontButtons = new QHBoxLayout();
    auto* addFont = new QPushButton(QStringLiteral("Aggiungi .sf2/.sf3"), fonts);
    auto* removeFont = new QPushButton(QStringLiteral("Rimuovi"), fonts);
    connect(addFont, &QPushButton::clicked, this, &SettingsPane::soundFontAddRequested);
    connect(removeFont, &QPushButton::clicked, this, [this]() {
        QListWidgetItem* item = soundFonts_->currentItem();
        if (item) emit soundFontRemoveRequested(item->data(Qt::UserRole).toString());
    });
    fontButtons->addWidget(addFont);
    fontButtons->addWidget(removeFont);
    fontButtons->addStretch(1);
    fontLayout->addLayout(fontButtons);
    root->addWidget(fonts, 1);

    auto* uiBox = new QGroupBox(QStringLiteral("Spartito e interfaccia"), this);
    auto* uiLayout = new QFormLayout(uiBox);
    lines_ = new QSpinBox(uiBox); lines_->setRange(10, 200);
    chars_ = new QSpinBox(uiBox); chars_->setRange(40, 300);
    remember_ = new QCheckBox(QStringLiteral("Ricorda scena e pagina per brano"), uiBox);
    wrap_ = new QCheckBox(QStringLiteral("Playlist ciclica"), uiBox);
    fullscreen_ = new QCheckBox(QStringLiteral("Spartito a schermo intero"), uiBox);
    detached_ = new QCheckBox(QStringLiteral("Spartito in finestra separata"), uiBox);
    uiLayout->addRow(QStringLiteral("Righe per pagina (TXT)"), lines_);
    uiLayout->addRow(QStringLiteral("Caratteri per riga (TXT)"), chars_);
    uiLayout->addRow(remember_);
    uiLayout->addRow(wrap_);
    uiLayout->addRow(fullscreen_);
    uiLayout->addRow(detached_);
    for (QCheckBox* c : {remember_, wrap_, fullscreen_, detached_})
        connect(c, &QCheckBox::toggled, this, &SettingsPane::optionsChanged);
    connect(lines_, qOverload<int>(&QSpinBox::valueChanged), this, &SettingsPane::optionsChanged);
    connect(chars_, qOverload<int>(&QSpinBox::valueChanged), this, &SettingsPane::optionsChanged);
    root->addWidget(uiBox);

    status_ = new QLabel(QStringLiteral("Audio non avviato"), this);
    status_->setWordWrap(true);
    root->addWidget(status_);

    scroll->setWidget(content);
    outer->addWidget(scroll);
}

void SettingsPane::setSettings(const AppSettings& s) {
    const int devIdx = audioDevice_->findText(QString::fromStdString(s.audio.deviceId));
    if (devIdx >= 0) audioDevice_->setCurrentIndex(devIdx);
    else if (audioDevice_->count() > 0) audioDevice_->setCurrentIndex(0);
    const int srIdx = sampleRate_->findText(QString::number(s.audio.sampleRate));
    if (srIdx >= 0) sampleRate_->setCurrentIndex(srIdx);
    bufferFrames_->setValue(s.audio.bufferFrames);
    {
        const QSignalBlocker polyphonyBlocker(polyphony_);
        polyphony_->setValue(s.audio.maxPolyphony);
    }
    {
        const QSignalBlocker transposeBlocker(transpose_);
        transpose_->setValue(clampInt(s.globalTranspose, -kMaxTranspose, kMaxTranspose));
    }
    selectedMidiInputs_.clear();
    for (const auto& input : s.midiInputs) selectedMidiInputs_.append(QString::fromStdString(input));
    for (int i = 0; i < midiDevicesList_->count(); ++i) {
        auto* item = midiDevicesList_->item(i);
        const bool checked = selectedMidiInputs_.isEmpty() ||
                             selectedMidiInputs_.contains(item->text());
        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    }
    lines_->setValue(s.ui.linesPerPage);
    chars_->setValue(s.ui.charsPerLine);
    remember_->setChecked(s.ui.rememberLastSceneAndPage);
    wrap_->setChecked(s.ui.playlistWrap);
    fullscreen_->setChecked(s.ui.scoreFullscreen);
    detached_->setChecked(s.ui.scoreDetached);

    const QSignalBlocker fontBlocker(soundFonts_);
    soundFonts_->clear();
    for (const auto& f : s.soundFonts) {
        const QString label = f.displayName.empty()
                                  ? QString::fromStdString(f.path)
                                  : QString::fromStdString(f.displayName) + QStringLiteral(" — ") +
                                        (f.valid ? QStringLiteral("OK") : QStringLiteral("non valido"));
        auto* item = new QListWidgetItem(label);
        item->setData(Qt::UserRole, QString::fromStdString(f.id));
        item->setData(Qt::UserRole + 1, QString::fromStdString(f.path));
        soundFonts_->addItem(item);
        if (f.id == s.activeSoundFontId) soundFonts_->setCurrentItem(item);
    }
}

AppSettings SettingsPane::settings() const {
    AppSettings s;
    s.audio.api = "WASAPI";
    s.audio.deviceId = audioDevice_->currentText().toStdString();
    s.audio.sampleRate = sampleRate_->currentText().toInt();
    s.audio.bufferFrames = bufferFrames_->value();
    s.audio.maxPolyphony = polyphony_->value();
    int checked = 0;
    for (int i = 0; i < midiDevicesList_->count(); ++i)
        if (midiDevicesList_->item(i)->checkState() == Qt::Checked) ++checked;
    const bool allOrNone = checked == 0 || checked == midiDevicesList_->count();
    if (!allOrNone) {
        for (int i = 0; i < midiDevicesList_->count(); ++i) {
            auto* item = midiDevicesList_->item(i);
            if (item->checkState() == Qt::Checked)
                s.midiInputs.push_back(item->text().toStdString());
        }
    }
    s.globalTranspose = transpose_->value();
    s.ui.linesPerPage = lines_->value();
    s.ui.charsPerLine = chars_->value();
    s.ui.rememberLastSceneAndPage = remember_->isChecked();
    s.ui.playlistWrap = wrap_->isChecked();
    s.ui.scoreFullscreen = fullscreen_->isChecked();
    s.ui.scoreDetached = detached_->isChecked();
    QListWidgetItem* selected = soundFonts_->currentItem();
    if (!selected && !soundFonts_->selectedItems().isEmpty())
        selected = soundFonts_->selectedItems().first();
    if (selected)
        s.activeSoundFontId = selected->data(Qt::UserRole).toString().toStdString();
    return s;
}

void SettingsPane::setDeviceLists(const QStringList& audioDevices,
                                  const QStringList& midiDevices) {
    const QString currentDevice = audioDevice_->currentText();
    audioDevice_->clear();
    audioDevice_->addItems(audioDevices);
    if (!currentDevice.isEmpty() && audioDevice_->findText(currentDevice) >= 0)
        audioDevice_->setCurrentText(currentDevice);
    else if (audioDevice_->count() > 0)
        audioDevice_->setCurrentIndex(0);

    // Preserva la selezione corrente (o l'intento "tutti" se vuoto).
    QStringList previousSelection = selectedMidiInputs_;
    if (previousSelection.isEmpty()) {
        bool hadUnchecked = false;
        for (int i = 0; i < midiDevicesList_->count(); ++i)
            if (midiDevicesList_->item(i)->checkState() != Qt::Checked) hadUnchecked = true;
        if (hadUnchecked) {
            for (int i = 0; i < midiDevicesList_->count(); ++i)
                if (midiDevicesList_->item(i)->checkState() == Qt::Checked)
                    previousSelection.append(midiDevicesList_->item(i)->text());
        }
    }

    midiDevices_ = midiDevices;
    midiDevicesList_->clear();
    for (const QString& name : midiDevices) {
        auto* item = new QListWidgetItem(name, midiDevicesList_);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        const bool checked = previousSelection.isEmpty() || previousSelection.contains(name);
        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    }
}

void SettingsPane::setStatus(const QString& text, bool error) {
    status_->setText((error ? QStringLiteral("Errore: ") : QString()) + text);
    status_->setStyleSheet(error ? QStringLiteral("color:#ff8a80;") : QStringLiteral("color:#a5d6a7;"));
}

}  // namespace sint
