#include "ControlsPane.h"

#include <QAbstractItemView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QSignalBlocker>
#include <QTableWidgetItem>

#include <algorithm>

namespace sint {

ControlsPane::ControlsPane(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);

    warning_ = new QLabel(this);
    warning_->setWordWrap(true);
    warning_->setStyleSheet(QStringLiteral("color: #ffcc80;"));
    warning_->hide();
    root->addWidget(warning_);

    table_ = new QTableWidget(0, 7, this);
    table_->setHorizontalHeaderLabels({QStringLiteral("Azione"), QStringLiteral("Tipo"),
                                       QStringLiteral("Canale"), QStringLiteral("Valore"),
                                       QStringLiteral("Regola"), QStringLiteral("Passa al synth"),
                                       QStringLiteral("Impara")});
    table_->verticalHeader()->setVisible(false);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setAlternatingRowColors(true);
    // Tutte le colonne possono essere ridimensionate dall'utente.
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table_->horizontalHeader()->setMinimumSectionSize(60);
    const int widths[] = {180, 90, 80, 80, 120, 115, 90};
    for (int col = 0; col < 7; ++col) table_->setColumnWidth(col, widths[col]);
    connect(table_, &QTableWidget::cellChanged, this, &ControlsPane::emitChanged);
    root->addWidget(table_, 1);

    auto* buttons = new QHBoxLayout();
    auto* add = new QPushButton(QStringLiteral("+ Nuova regola"), this);
    auto* remove = new QPushButton(QStringLiteral("Rimuovi"), this);
    auto* defaults = new QPushButton(QStringLiteral("Ripristina mappa di default"), this);
    connect(add, &QPushButton::clicked, this, &ControlsPane::onAdd);
    connect(remove, &QPushButton::clicked, this, &ControlsPane::onRemove);
    connect(defaults, &QPushButton::clicked, this, &ControlsPane::restoreDefaultsRequested);
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addWidget(defaults);
    buttons->addStretch(1);
    root->addLayout(buttons);
}

void ControlsPane::addRow(const MidiBinding& b) {
    const int row = table_->rowCount();
    table_->insertRow(row);

    auto* action = new QComboBox(table_);
    for (const auto& name : allActionNames()) action->addItem(QString::fromStdString(name));
    action->setCurrentText(QString::fromStdString(b.action));

    auto* type = new QComboBox(table_);
    type->addItems({QStringLiteral("NOTE"), QStringLiteral("CC"),
                    QStringLiteral("PROGRAM"), QStringLiteral("KEY")});
    type->setCurrentText(QString::fromStdString(b.triggerType));

    auto* channel = new QComboBox(table_);
    channel->addItem(QStringLiteral("ANY"), 0);
    for (int c = 1; c <= 16; ++c) channel->addItem(QString::number(c), c);
    const int chIdx = channel->findData(b.channel);
    channel->setCurrentIndex(chIdx >= 0 ? chIdx : 0);

    auto* value = new QSpinBox(table_);
    value->setRange(0, 0x3ff);
    value->setValue(b.value);

    auto* rule = new QComboBox(table_);
    rule->addItems({QStringLiteral("ANY"), QStringLiteral("EQUALS"), QStringLiteral("MIN")});
    rule->setCurrentText(QString::fromStdString(b.valueRule));

    auto* pass = new QCheckBox(table_);
    pass->setChecked(!b.consume);
    pass->setToolTip(QStringLiteral("Se attivo, il messaggio MIDI viene inviato anche al synth"));

    table_->setCellWidget(row, 0, action);
    table_->setCellWidget(row, 1, type);
    table_->setCellWidget(row, 2, channel);
    table_->setCellWidget(row, 3, value);
    table_->setCellWidget(row, 4, rule);
    table_->setCellWidget(row, 5, pass);
    table_->setCellWidget(row, 6, buttonCell(QStringLiteral("Impara")));

    for (QWidget* w : {static_cast<QWidget*>(action), static_cast<QWidget*>(type),
                       static_cast<QWidget*>(channel), static_cast<QWidget*>(value),
                       static_cast<QWidget*>(rule), static_cast<QWidget*>(pass)}) {
        if (auto* combo = qobject_cast<QComboBox*>(w))
            connect(combo, qOverload<int>(&QComboBox::currentIndexChanged),
                    this, &ControlsPane::emitChanged);
        else if (auto* spin = qobject_cast<QSpinBox*>(w))
            connect(spin, qOverload<int>(&QSpinBox::valueChanged),
                    this, &ControlsPane::emitChanged);
        else if (auto* check = qobject_cast<QCheckBox*>(w))
            connect(check, &QCheckBox::toggled, this, &ControlsPane::emitChanged);
    }
}

QWidget* ControlsPane::buttonCell(const QString& text) {
    auto* w = new QWidget(table_);
    auto* layout = new QHBoxLayout(w);
    layout->setContentsMargins(2, 0, 2, 0);
    auto* button = new QPushButton(text, w);
    layout->addWidget(button);
    w->setLayout(layout);
    connect(button, &QPushButton::clicked, this, &ControlsPane::onLearn);
    return w;
}

void ControlsPane::setBindings(const std::vector<MidiBinding>& bindings) {
    updating_ = true;
    table_->setRowCount(0);
    for (const auto& b : bindings) addRow(b);
    updating_ = false;
}

std::vector<MidiBinding> ControlsPane::bindings() const {
    std::vector<MidiBinding> out;
    for (int row = 0; row < table_->rowCount(); ++row) {
        auto* action = qobject_cast<QComboBox*>(table_->cellWidget(row, 0));
        auto* type = qobject_cast<QComboBox*>(table_->cellWidget(row, 1));
        auto* channel = qobject_cast<QComboBox*>(table_->cellWidget(row, 2));
        auto* value = qobject_cast<QSpinBox*>(table_->cellWidget(row, 3));
        auto* rule = qobject_cast<QComboBox*>(table_->cellWidget(row, 4));
        auto* pass = qobject_cast<QCheckBox*>(table_->cellWidget(row, 5));
        if (!action || !type || !channel || !value || !rule || !pass) continue;
        MidiBinding b;
        b.id = row + 1;
        b.action = action->currentText().toStdString();
        b.triggerType = type->currentText().toStdString();
        b.channel = channel->currentData().toInt();
        b.value = value->value();
        b.valueRule = rule->currentText().toStdString();
        b.minValue = 0;
        b.consume = !pass->isChecked();
        out.push_back(b);
    }
    return out;
}

int ControlsPane::currentRow() const { return table_->currentRow(); }

void ControlsPane::setLearned(int row, const QString& type, int channel, int value) {
    if (row < 0 || row >= table_->rowCount()) return;
    QSignalBlocker blockers[3] = {
        QSignalBlocker(qobject_cast<QComboBox*>(table_->cellWidget(row, 1))),
        QSignalBlocker(qobject_cast<QComboBox*>(table_->cellWidget(row, 2))),
        QSignalBlocker(qobject_cast<QSpinBox*>(table_->cellWidget(row, 3)))
    };
    qobject_cast<QComboBox*>(table_->cellWidget(row, 1))->setCurrentText(type);
    qobject_cast<QComboBox*>(table_->cellWidget(row, 2))->setCurrentIndex(
        qobject_cast<QComboBox*>(table_->cellWidget(row, 2))->findData(channel));
    qobject_cast<QSpinBox*>(table_->cellWidget(row, 3))->setValue(value);
    emitChanged();
}

void ControlsPane::appendLearned(const QString& action, const QString& type, int channel, int value) {
    MidiBinding b;
    b.action = action.toStdString();
    b.triggerType = type.toStdString();
    b.channel = channel;
    b.value = value;
    addRow(b);
    emitChanged();
}

void ControlsPane::showConflictWarning(const QString& text) {
    warning_->setText(text);
    warning_->setVisible(!text.isEmpty());
}

void ControlsPane::onAdd() {
    MidiBinding b;
    b.id = table_->rowCount() + 1;
    b.action = actionName(Action::PageNext);
    addRow(b);
    table_->setCurrentCell(table_->rowCount() - 1, 0);
    emitChanged();
}

void ControlsPane::onRemove() {
    const int row = currentRow();
    if (row >= 0) table_->removeRow(row);
    emitChanged();
}

void ControlsPane::onLearn() {
    for (int row = 0; row < table_->rowCount(); ++row) {
        auto* w = table_->cellWidget(row, 6);
        if (!w) continue;
        auto* button = w->findChild<QPushButton*>();
        if (button && button->isDown()) { emit learnRequested(row); return; }
    }
    const int row = currentRow();
    if (row >= 0) emit learnRequested(row);
}

void ControlsPane::emitChanged() {
    if (updating_) return;
    emit bindingsChanged(bindings());
}

}  // namespace sint
