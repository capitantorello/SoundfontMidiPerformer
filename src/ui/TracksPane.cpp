#include "TracksPane.h"

#include "MidiNames.h"

#include <QAbstractItemView>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStringList>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <algorithm>

namespace sint {

TracksPane::TracksPane(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);

    table_ = new QTableWidget(kTracks, 11, this);
    table_->setHorizontalHeaderLabels({QStringLiteral("#"), QStringLiteral("ON"),
                                       QStringLiteral("CH"), QStringLiteral("TRS"),
                                       QStringLiteral("PRG"), QStringLiteral("VOL"),
                                       QStringLiteral("PAN"), QStringLiteral("REV"),
                                       QStringLiteral("CHR"), QStringLiteral("SPLIT"),
                                       QStringLiteral("DETT")});
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(false);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setAlternatingRowColors(true);

    const QStringList programNames = gmProgramNames();
    for (int row = 0; row < kTracks; ++row) {
        auto* num = new QTableWidgetItem(QString::number(row + 1));
        num->setFlags(Qt::ItemIsEnabled);
        table_->setItem(row, 0, num);

        enabled_[row] = new QCheckBox(this);
        enabled_[row]->setChecked(true);
        table_->setCellWidget(row, 1, enabled_[row]);

        channels_[row] = new QComboBox(this);
        channels_[row]->addItem(QStringLiteral("OMNI"), 0);
        for (int ch = 1; ch <= 16; ++ch)
            channels_[row]->addItem(QString::number(ch), ch);
        channels_[row]->setCurrentIndex(row + 1);
        table_->setCellWidget(row, 2, channels_[row]);

        transposes_[row] = new QSpinBox(this);
        transposes_[row]->setRange(-kMaxTranspose, kMaxTranspose);
        transposes_[row]->setToolTip(QStringLiteral(
            "Semitoni della traccia: si sommano al traspose globale. "
            "La nota in ingresso resta invariata per split e binding NOTE."));
        table_->setCellWidget(row, 3, transposes_[row]);

        programs_[row] = new QComboBox(this);
        programs_[row]->setMaxVisibleItems(12);
        for (int p = 0; p < programNames.size(); ++p)
            programs_[row]->addItem(programNames.at(p), p + 1);
        programs_[row]->setCurrentIndex(0);
        programs_[row]->setToolTip(QStringLiteral("Programma GM (1–128)"));
        table_->setCellWidget(row, 4, programs_[row]);

        QWidget* volWidget = makeNumeric(0, 127, &volumes_[row], nullptr);
        QWidget* panWidget = makeNumeric(-63, 63, &pans_[row], nullptr);
        table_->setCellWidget(row, 5, volWidget);
        table_->setCellWidget(row, 6, panWidget);

        reverb_[row] = new QSpinBox(this);
        reverb_[row]->setRange(0, 127);
        chorus_[row] = new QSpinBox(this);
        chorus_[row]->setRange(0, 127);
        table_->setCellWidget(row, 7, reverb_[row]);
        table_->setCellWidget(row, 8, chorus_[row]);

        auto* split = new QTableWidgetItem;
        split->setFlags(Qt::ItemIsEnabled);
        table_->setItem(row, 9, split);
        refreshSplitLabel(row, 0, 127);

        auto* details = new QTableWidgetItem(QStringLiteral("..."));
        details->setFlags(Qt::ItemIsEnabled);
        table_->setItem(row, 10, details);

        connect(enabled_[row], &QCheckBox::toggled, this, &TracksPane::emitChanged);
        connect(channels_[row], qOverload<int>(&QComboBox::currentIndexChanged),
                this, &TracksPane::emitChanged);
        connect(transposes_[row], qOverload<int>(&QSpinBox::valueChanged),
                this, &TracksPane::emitChanged);
        connect(programs_[row], qOverload<int>(&QComboBox::currentIndexChanged),
                this, &TracksPane::emitChanged);
        connect(volumes_[row], &QSlider::valueChanged, this, &TracksPane::emitChanged);
        connect(pans_[row], &QSlider::valueChanged, this, &TracksPane::emitChanged);
        connect(reverb_[row], qOverload<int>(&QSpinBox::valueChanged), this, &TracksPane::emitChanged);
        connect(chorus_[row], qOverload<int>(&QSpinBox::valueChanged), this, &TracksPane::emitChanged);
    }
    table_->resizeColumnsToContents();
    // Tutte le colonne possono essere ridimensionate dall'utente.
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    const int widths[] = {30, 35, 75, 60, 190, 110, 115, 65, 65, 95, 45};
    for (int col = 0; col < 11; ++col) table_->setColumnWidth(col, widths[col]);
    connect(table_, &QTableWidget::cellClicked, this, &TracksPane::onSelectionChanged);
    root->addWidget(table_, 1);

    auto* advanced = new QGroupBox(QStringLiteral("Avanzate (traccia selezionata)"), this);
    auto* advLayout = new QGridLayout(advanced);
    bankMsb_ = new QSpinBox(advanced); bankMsb_->setRange(0, 127);
    bankLsb_ = new QSpinBox(advanced); bankLsb_->setRange(0, 127);
    expression_ = new QSpinBox(advanced); expression_->setRange(0, 127);

    advLayout->addWidget(new QLabel(QStringLiteral("Bank MSB"), advanced), 0, 0);
    advLayout->addWidget(bankMsb_, 0, 1);
    advLayout->addWidget(new QLabel(QStringLiteral("LSB"), advanced), 0, 2);
    advLayout->addWidget(bankLsb_, 0, 3);
    advLayout->addWidget(new QLabel(QStringLiteral("Espressione"), advanced), 0, 4);
    advLayout->addWidget(expression_, 0, 5);

    splitMin_ = new QComboBox(advanced);
    splitMax_ = new QComboBox(advanced);
    splitMin_->setMaxVisibleItems(12);
    splitMax_->setMaxVisibleItems(12);
    for (int n = 0; n < 128; ++n) {
        const QString name = midiNoteName(n);
        splitMin_->addItem(name, n);
        splitMax_->addItem(name, n);
    }
    splitMin_->setCurrentIndex(0);
    splitMax_->setCurrentIndex(127);
    auto* splitReset = new QPushButton(QStringLiteral("Tutta la tastiera"), advanced);
    splitPreview_ = new QLabel(advanced);

    advLayout->addWidget(new QLabel(QStringLiteral("Split da"), advanced), 1, 0);
    advLayout->addWidget(splitMin_, 1, 1);
    advLayout->addWidget(new QLabel(QStringLiteral("Split a"), advanced), 1, 2);
    advLayout->addWidget(splitMax_, 1, 3);
    advLayout->addWidget(splitReset, 1, 4);
    advLayout->addWidget(splitPreview_, 1, 5, 1, 3);

    receiveSustain_ = new QCheckBox(QStringLiteral("Sustain (CC64)"), advanced);
    receivePitchBend_ = new QCheckBox(QStringLiteral("Pitch bend"), advanced);
    receiveModulation_ = new QCheckBox(QStringLiteral("Modulazione (CC1)"), advanced);
    receiveSustain_->setToolTip(QStringLiteral("Ricevi il pedale sustain (CC 64) su questa traccia"));
    receivePitchBend_->setToolTip(QStringLiteral("Ricevi i messaggi Pitch Bend su questa traccia"));
    receiveModulation_->setToolTip(QStringLiteral("Ricevi la modulazione (CC 1) su questa traccia"));
    advLayout->addWidget(new QLabel(QStringLiteral("Ricevi:"), advanced), 2, 0);
    advLayout->addWidget(receiveSustain_, 2, 1);
    advLayout->addWidget(receivePitchBend_, 2, 2);
    advLayout->addWidget(receiveModulation_, 2, 3, 1, 3);
    advLayout->setColumnStretch(5, 1);

    connect(bankMsb_, qOverload<int>(&QSpinBox::valueChanged), this, &TracksPane::emitChanged);
    connect(bankLsb_, qOverload<int>(&QSpinBox::valueChanged), this, &TracksPane::emitChanged);
    connect(expression_, qOverload<int>(&QSpinBox::valueChanged), this, &TracksPane::emitChanged);
    connect(receiveSustain_, &QCheckBox::toggled, this, &TracksPane::emitChanged);
    connect(receivePitchBend_, &QCheckBox::toggled, this, &TracksPane::emitChanged);
    connect(receiveModulation_, &QCheckBox::toggled, this, &TracksPane::emitChanged);
    connect(splitMin_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &TracksPane::onSplitChanged);
    connect(splitMax_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &TracksPane::onSplitChanged);
    connect(splitReset, &QPushButton::clicked, this, &TracksPane::onSplitReset);
    root->addWidget(advanced);

    auto* fx = new QGroupBox(QStringLiteral("Effetti globali"), this);
    auto* fxLayout = new QHBoxLayout(fx);
    reverbOn_ = new QCheckBox(QStringLiteral("Reverbero"), fx);
    reverbType_ = new QComboBox(fx);
    reverbType_->addItems({QStringLiteral("Small room"), QStringLiteral("Large room"),
                           QStringLiteral("Hall"), QStringLiteral("Plate")});
    chorusOn_ = new QCheckBox(QStringLiteral("Chorus"), fx);
    chorusDepth_ = new QSpinBox(fx);
    chorusDepth_->setRange(1, 3);
    fxLayout->addWidget(reverbOn_);
    fxLayout->addWidget(reverbType_);
    fxLayout->addWidget(chorusOn_);
    fxLayout->addWidget(new QLabel(QStringLiteral("Profondità"), fx));
    fxLayout->addWidget(chorusDepth_);
    fxLayout->addStretch(1);
    connect(reverbOn_, &QCheckBox::toggled, this, &TracksPane::emitGlobalChanged);
    connect(chorusOn_, &QCheckBox::toggled, this, &TracksPane::emitGlobalChanged);
    connect(reverbType_, qOverload<int>(&QComboBox::currentIndexChanged), this, &TracksPane::emitGlobalChanged);
    connect(chorusDepth_, qOverload<int>(&QSpinBox::valueChanged), this, &TracksPane::emitGlobalChanged);
    root->addWidget(fx);
}

QWidget* TracksPane::makeNumeric(int min, int max, QSlider** slider, QSpinBox**) {
    auto* w = new QWidget(this);
    auto* layout = new QHBoxLayout(w);
    layout->setContentsMargins(2, 0, 2, 0);
    *slider = new QSlider(Qt::Horizontal, w);
    (*slider)->setRange(min, max);
    (*slider)->setMaximumWidth(90);
    layout->addWidget(*slider, 1);
    w->setLayout(layout);
    return w;
}

void TracksPane::refreshSplitLabel(int row, int left, int right) {
    QTableWidgetItem* item = table_->item(row, 9);
    if (!item) {
        item = new QTableWidgetItem;
        item->setFlags(Qt::ItemIsEnabled);
        table_->setItem(row, 9, item);
    }
    item->setText(splitRangeLabel(left, right));
}

void TracksPane::setTracks(const std::array<TrackSettings, kTracks>& tracks) {
    updating_ = true;
    cached_ = tracks;
    // I controlli "Avanzate" appartengono alla vecchia scena: non devono
    // sovrascrivere i nuovi valori quando cambia la registrazione/scena.
    selectedRow_ = -1;
    for (int i = 0; i < kTracks; ++i) {
        const auto& t = tracks[i];
        QSignalBlocker b1(enabled_[i]), b2(channels_[i]), b3(programs_[i]);
        QSignalBlocker b4(volumes_[i]), b5(pans_[i]), b6(reverb_[i]), b7(chorus_[i]);
        QSignalBlocker b8(transposes_[i]);
        enabled_[i]->setChecked(t.enabled);
        channels_[i]->setCurrentIndex(channels_[i]->findData(t.receiveChannel));
        transposes_[i]->setValue(clampInt(t.transpose, -kMaxTranspose, kMaxTranspose));
        const int prg = clampInt(t.program, 1, 128) - 1;
        programs_[i]->setCurrentIndex(prg);
        programs_[i]->setToolTip(QStringLiteral("%1 — GM %2")
                                     .arg(gmProgramName(prg + 1)).arg(prg + 1));
        volumes_[i]->setValue(t.volume);
        pans_[i]->setValue(t.pan);
        reverb_[i]->setValue(t.reverbSend);
        chorus_[i]->setValue(t.chorusSend);
        refreshSplitLabel(i, t.splitLeft, t.splitRight);
    }
    onSelectionChanged();
    updating_ = false;
}

void TracksPane::setGlobalFx(const GlobalFx& fx) {
    updating_ = true;
    QSignalBlocker b1(reverbOn_), b2(reverbType_), b3(chorusOn_), b4(chorusDepth_);
    reverbOn_->setChecked(fx.reverbOn);
    reverbType_->setCurrentIndex(clampInt(fx.reverbType, 0, 3));
    chorusOn_->setChecked(fx.chorusOn);
    chorusDepth_->setValue(clampInt(fx.chorusDepth, 1, 3));
    updating_ = false;
}

std::array<TrackSettings, kTracks> TracksPane::tracks() const {
    auto result = cached_;
    for (int i = 0; i < kTracks; ++i) {
        auto& t = result[i];
        t.enabled = enabled_[i]->isChecked();
        t.receiveChannel = channels_[i]->currentData().toInt();
        t.transpose = clampInt(transposes_[i]->value(), -kMaxTranspose, kMaxTranspose);
        const int prg = programs_[i]->currentData().toInt();
        t.program = prg >= 1 && prg <= 128 ? prg : 1;
        t.volume = volumes_[i]->value();
        t.pan = pans_[i]->value();
        t.reverbSend = reverb_[i]->value();
        t.chorusSend = chorus_[i]->value();
    }
    const int row = clampInt(selectedRow_, 0, kTracks - 1);
    result[row].bankMSB = bankMsb_->value();
    result[row].bankLSB = bankLsb_->value();
    result[row].expression = expression_->value();
    result[row].splitLeft = splitMin_->currentIndex();
    result[row].splitRight = splitMax_->currentIndex();
    result[row].receiveSustain = receiveSustain_->isChecked();
    result[row].receivePitchBend = receivePitchBend_->isChecked();
    result[row].receiveModulation = receiveModulation_->isChecked();
    for (auto& t : result)
        if (t.splitLeft > t.splitRight) std::swap(t.splitLeft, t.splitRight);
    return result;
}

GlobalFx TracksPane::globalFx() const {
    GlobalFx fx;
    fx.reverbOn = reverbOn_->isChecked();
    fx.reverbType = reverbType_->currentIndex();
    fx.chorusOn = chorusOn_->isChecked();
    fx.chorusDepth = chorusDepth_->value();
    return fx;
}

void TracksPane::emitChanged() {
    if (updating_) return;
    cached_ = tracks();
    emit tracksChanged(cached_);
}

void TracksPane::emitGlobalChanged() {
    if (updating_) return;
    emit globalFxChanged(globalFx());
}

void TracksPane::onSelectionChanged() {
    const int row = clampInt(table_->currentRow(), 0, kTracks - 1);
    if (selectedRow_ >= 0 && selectedRow_ != row) {
        // Salva i valori avanzati della riga precedente.
        cached_[selectedRow_].bankMSB = bankMsb_->value();
        cached_[selectedRow_].bankLSB = bankLsb_->value();
        cached_[selectedRow_].expression = expression_->value();
        cached_[selectedRow_].splitLeft = splitMin_->currentIndex();
        cached_[selectedRow_].splitRight = splitMax_->currentIndex();
        cached_[selectedRow_].receiveSustain = receiveSustain_->isChecked();
        cached_[selectedRow_].receivePitchBend = receivePitchBend_->isChecked();
        cached_[selectedRow_].receiveModulation = receiveModulation_->isChecked();
    }
    selectedRow_ = row;
    const auto& t = cached_[row];
    QSignalBlocker b1(bankMsb_), b2(bankLsb_), b3(expression_);
    QSignalBlocker b4(splitMin_), b5(splitMax_);
    QSignalBlocker b6(receiveSustain_), b7(receivePitchBend_), b8(receiveModulation_);
    bankMsb_->setValue(t.bankMSB);
    bankLsb_->setValue(t.bankLSB);
    expression_->setValue(t.expression);
    splitMin_->setCurrentIndex(clampInt(t.splitLeft, 0, 127));
    splitMax_->setCurrentIndex(clampInt(t.splitRight, 0, 127));
    receiveSustain_->setChecked(t.receiveSustain);
    receivePitchBend_->setChecked(t.receivePitchBend);
    receiveModulation_->setChecked(t.receiveModulation);
    splitPreview_->setText(splitRangeLabel(t.splitLeft, t.splitRight));
}

void TracksPane::onSplitChanged() {
    if (updating_) return;
    int lo = splitMin_->currentIndex();
    int hi = splitMax_->currentIndex();
    if (lo > hi) {
        QSignalBlocker b1(splitMin_), b2(splitMax_);
        if (sender() == splitMin_) splitMax_->setCurrentIndex(lo);
        else splitMin_->setCurrentIndex(hi);
        lo = splitMin_->currentIndex();
        hi = splitMax_->currentIndex();
    }
    cached_[selectedRow_].splitLeft = lo;
    cached_[selectedRow_].splitRight = hi;
    refreshSplitLabel(selectedRow_, lo, hi);
    splitPreview_->setText(splitRangeLabel(lo, hi));
    emitChanged();
}

void TracksPane::onSplitReset() {
    if (updating_) return;
    {
        QSignalBlocker b1(splitMin_), b2(splitMax_);
        splitMin_->setCurrentIndex(0);
        splitMax_->setCurrentIndex(127);
    }
    cached_[selectedRow_].splitLeft = 0;
    cached_[selectedRow_].splitRight = 127;
    refreshSplitLabel(selectedRow_, 0, 127);
    splitPreview_->setText(splitRangeLabel(0, 127));
    emitChanged();
}

}  // namespace sint
