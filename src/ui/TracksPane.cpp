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

    table_ = new QTableWidget(kTracks, 16, this);
    table_->setHorizontalHeaderLabels({QStringLiteral("#"), QStringLiteral("ON"),
                                       QStringLiteral("CH"), QStringLiteral("TRS"),
                                       QStringLiteral("PRG"), QStringLiteral("VOL"),
                                       QStringLiteral("PAN"), QStringLiteral("REV"),
                                       QStringLiteral("CHR"), QStringLiteral("DA"),
                                       QStringLiteral("A"), QStringLiteral("SUS"),
                                       QStringLiteral("PB"), QStringLiteral("MOD"),
                                       QStringLiteral("HOLD"), QStringLiteral("DETT")});
    table_->horizontalHeaderItem(9)->setToolTip(
        QStringLiteral("Split da: nota MIDI minima suonata che raggiunge la traccia (inclusiva)"));
    table_->horizontalHeaderItem(10)->setToolTip(
        QStringLiteral("Split a: nota MIDI massima suonata che raggiunge la traccia (inclusiva)"));
    table_->horizontalHeaderItem(11)->setToolTip(QStringLiteral("Ricevi sustain (CC 64)"));
    table_->horizontalHeaderItem(12)->setToolTip(QStringLiteral("Ricevi pitch bend"));
    table_->horizontalHeaderItem(13)->setToolTip(QStringLiteral("Ricevi modulazione (CC 1)"));
    table_->horizontalHeaderItem(14)->setToolTip(QStringLiteral(
        "Hold tipo lower: le note restano suonate dopo il rilascio; un nuovo accordo le sostituisce"));
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(false);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setAlternatingRowColors(true);

    const QStringList programNames = gmProgramNames();
    auto fillNotes = [](QComboBox* box) {
        box->setMaxVisibleItems(12);
        for (int n = 0; n < 128; ++n) box->addItem(midiNoteName(n), n);
    };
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

        splitFrom_[row] = new QComboBox(this);
        splitTo_[row] = new QComboBox(this);
        fillNotes(splitFrom_[row]);
        fillNotes(splitTo_[row]);
        splitFrom_[row]->setCurrentIndex(0);
        splitTo_[row]->setCurrentIndex(127);
        table_->setCellWidget(row, 9, splitFrom_[row]);
        table_->setCellWidget(row, 10, splitTo_[row]);

        receiveSustain_[row] = new QCheckBox(this);
        receivePitchBend_[row] = new QCheckBox(this);
        receiveModulation_[row] = new QCheckBox(this);
        receiveSustain_[row]->setChecked(true);
        receivePitchBend_[row]->setChecked(true);
        receiveModulation_[row]->setChecked(true);
        receiveSustain_[row]->setToolTip(QStringLiteral("Ricevi il pedale sustain (CC 64) su questa traccia"));
        receivePitchBend_[row]->setToolTip(QStringLiteral("Ricevi i messaggi Pitch Bend su questa traccia"));
        receiveModulation_[row]->setToolTip(QStringLiteral("Ricevi la modulazione (CC 1) su questa traccia"));
        hold_[row] = new QCheckBox(this);
        hold_[row]->setToolTip(QStringLiteral(
            "Hold della parte lower: suona un accordo, lo rilasci e resta attivo; "
            "il prossimo accordo lo sostituisce"));
        table_->setCellWidget(row, 11, receiveSustain_[row]);
        table_->setCellWidget(row, 12, receivePitchBend_[row]);
        table_->setCellWidget(row, 13, receiveModulation_[row]);
        table_->setCellWidget(row, 14, hold_[row]);

        auto* details = new QTableWidgetItem(QStringLiteral("..."));
        details->setFlags(Qt::ItemIsEnabled);
        table_->setItem(row, 15, details);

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
        connect(receiveSustain_[row], &QCheckBox::toggled, this, &TracksPane::emitChanged);
        connect(receivePitchBend_[row], &QCheckBox::toggled, this, &TracksPane::emitChanged);
        connect(receiveModulation_[row], &QCheckBox::toggled, this, &TracksPane::emitChanged);
        connect(hold_[row], &QCheckBox::toggled, this, &TracksPane::emitChanged);
        connect(splitFrom_[row], qOverload<int>(&QComboBox::currentIndexChanged), this,
                [this, row](int) { onSplitChanged(row, splitFrom_[row]); });
        connect(splitTo_[row], qOverload<int>(&QComboBox::currentIndexChanged), this,
                [this, row](int) { onSplitChanged(row, splitTo_[row]); });
    }
    table_->resizeColumnsToContents();
    // Tutte le colonne possono essere ridimensionate dall'utente.
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    const int widths[] = {24, 32, 54, 46, 130, 70, 70, 40, 40,
                          60, 60, 36, 36, 38, 44, 26};
    for (int col = 0; col < 16; ++col) table_->setColumnWidth(col, widths[col]);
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

    auto* splitReset = new QPushButton(QStringLiteral("Tutta la tastiera"), advanced);
    splitReset->setToolTip(
        QStringLiteral("Ripristina lo split 0–127 sulla traccia selezionata"));
    splitPreview_ = new QLabel(advanced);

    advLayout->addWidget(new QLabel(QStringLiteral("Split (riga selezionata)"), advanced), 1, 0);
    advLayout->addWidget(splitReset, 1, 1);
    advLayout->addWidget(splitPreview_, 1, 2, 1, 4);
    advLayout->setColumnStretch(5, 1);

    connect(bankMsb_, qOverload<int>(&QSpinBox::valueChanged), this, &TracksPane::emitChanged);
    connect(bankLsb_, qOverload<int>(&QSpinBox::valueChanged), this, &TracksPane::emitChanged);
    connect(expression_, qOverload<int>(&QSpinBox::valueChanged), this, &TracksPane::emitChanged);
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
    (*slider)->setMaximumWidth(64);
    layout->addWidget(*slider, 1);
    w->setLayout(layout);
    return w;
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
        QSignalBlocker b8(transposes_[i]), b9(splitFrom_[i]), b10(splitTo_[i]);
        QSignalBlocker b11(receiveSustain_[i]), b12(receivePitchBend_[i]),
            b13(receiveModulation_[i]), b14(hold_[i]);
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
        splitFrom_[i]->setCurrentIndex(clampInt(t.splitLeft, 0, 127));
        splitTo_[i]->setCurrentIndex(clampInt(t.splitRight, 0, 127));
        receiveSustain_[i]->setChecked(t.receiveSustain);
        receivePitchBend_[i]->setChecked(t.receivePitchBend);
        receiveModulation_[i]->setChecked(t.receiveModulation);
        hold_[i]->setChecked(t.hold);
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
        t.splitLeft = splitFrom_[i]->currentIndex();
        t.splitRight = splitTo_[i]->currentIndex();
        t.receiveSustain = receiveSustain_[i]->isChecked();
        t.receivePitchBend = receivePitchBend_[i]->isChecked();
        t.receiveModulation = receiveModulation_[i]->isChecked();
        t.hold = hold_[i]->isChecked();
    }
    const int row = clampInt(selectedRow_, 0, kTracks - 1);
    result[row].bankMSB = bankMsb_->value();
    result[row].bankLSB = bankLsb_->value();
    result[row].expression = expression_->value();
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
    }
    selectedRow_ = row;
    const auto& t = cached_[row];
    QSignalBlocker b1(bankMsb_), b2(bankLsb_), b3(expression_);
    bankMsb_->setValue(t.bankMSB);
    bankLsb_->setValue(t.bankLSB);
    expression_->setValue(t.expression);
    splitPreview_->setText(splitRangeLabel(t.splitLeft, t.splitRight));
}

void TracksPane::onSplitChanged(int row, QComboBox* changed) {
    if (updating_) return;
    int lo = splitFrom_[row]->currentIndex();
    int hi = splitTo_[row]->currentIndex();
    if (lo > hi) {
        QSignalBlocker b1(splitFrom_[row]), b2(splitTo_[row]);
        if (changed == splitFrom_[row]) splitTo_[row]->setCurrentIndex(lo);
        else splitFrom_[row]->setCurrentIndex(hi);
        lo = splitFrom_[row]->currentIndex();
        hi = splitTo_[row]->currentIndex();
    }
    cached_[row].splitLeft = lo;
    cached_[row].splitRight = hi;
    if (row == selectedRow_)
        splitPreview_->setText(splitRangeLabel(lo, hi));
    emitChanged();
}

void TracksPane::onSplitReset() {
    if (updating_) return;
    const int row = clampInt(selectedRow_, 0, kTracks - 1);
    {
        QSignalBlocker b1(splitFrom_[row]), b2(splitTo_[row]);
        splitFrom_[row]->setCurrentIndex(0);
        splitTo_[row]->setCurrentIndex(127);
    }
    cached_[row].splitLeft = 0;
    cached_[row].splitRight = 127;
    splitPreview_->setText(splitRangeLabel(0, 127));
    emitChanged();
}

}  // namespace sint
