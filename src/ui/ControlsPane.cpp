#include "ControlsPane.h"

#include <QAbstractItemView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTableWidgetItem>

#include <algorithm>

namespace sint {
namespace {

struct KeyDef {
    const char* label;
    int code;  // virtual key Windows, senza bit di modificatore
};

const std::vector<KeyDef>& keyDefs() {
    static const std::vector<KeyDef> defs = {
        {"Backspace", 0x08}, {"Tab", 0x09}, {"Invio", 0x0D}, {"Esc", 0x1B},
        {"Spazio", 0x20}, {"PgUp", 0x21}, {"PgDn", 0x22}, {"Fine", 0x23},
        {"Home", 0x24}, {"Sinistra", 0x25}, {"Su", 0x26}, {"Destra", 0x27},
        {"Giu", 0x28}, {"Ins", 0x2D}, {"Canc", 0x2E},
        {"0", 0x30}, {"1", 0x31}, {"2", 0x32}, {"3", 0x33}, {"4", 0x34},
        {"5", 0x35}, {"6", 0x36}, {"7", 0x37}, {"8", 0x38}, {"9", 0x39},
        {"A", 0x41}, {"B", 0x42}, {"C", 0x43}, {"D", 0x44}, {"E", 0x45},
        {"F", 0x46}, {"G", 0x47}, {"H", 0x48}, {"I", 0x49}, {"J", 0x4A},
        {"K", 0x4B}, {"L", 0x4C}, {"M", 0x4D}, {"N", 0x4E}, {"O", 0x4F},
        {"P", 0x50}, {"Q", 0x51}, {"R", 0x52}, {"S", 0x53}, {"T", 0x54},
        {"U", 0x55}, {"V", 0x56}, {"W", 0x57}, {"X", 0x58}, {"Y", 0x59},
        {"Z", 0x5A},
        {"Numpad0", 0x60}, {"Numpad1", 0x61}, {"Numpad2", 0x62},
        {"Numpad3", 0x63}, {"Numpad4", 0x64}, {"Numpad5", 0x65},
        {"Numpad6", 0x66}, {"Numpad7", 0x67}, {"Numpad8", 0x68},
        {"Numpad9", 0x69}, {"Numpad*", 0x6A}, {"Numpad+", 0x6B},
        {"Numpad-", 0x6D}, {"Numpad.", 0x6E}, {"Numpad/", 0x6F},
        {";", 0xBA}, {"=", 0xBB}, {",", 0xBC}, {"-", 0xBD}, {".", 0xBE},
        {"/", 0xBF}, {"`", 0xC0}, {"[", 0xDB}, {"\\", 0xDC}, {"]", 0xDD},
        {"'", 0xDE},
        {"F1", 0x70}, {"F2", 0x71}, {"F3", 0x72}, {"F4", 0x73},
        {"F5", 0x74}, {"F6", 0x75}, {"F7", 0x76}, {"F8", 0x77},
        {"F9", 0x78}, {"F10", 0x79}, {"F11", 0x7A}, {"F12", 0x7B},
        {"F13", 0x7C}, {"F14", 0x7D}, {"F15", 0x7E}, {"F16", 0x7F},
        {"F17", 0x80}, {"F18", 0x81}, {"F19", 0x82}, {"F20", 0x83},
        {"F21", 0x84}, {"F22", 0x85}, {"F23", 0x86}, {"F24", 0x87}};
    return defs;
}

struct ModifierDef {
    const char* label;
    int code;
};

const std::vector<ModifierDef>& modifierDefs() {
    static const std::vector<ModifierDef> defs = {
        {"—", 0x000}, {"Ctrl", 0x100}, {"Alt", 0x200}, {"Shift", 0x400},
        {"Ctrl+Alt", 0x300}, {"Ctrl+Shift", 0x500}, {"Alt+Shift", 0x600},
        {"Ctrl+Alt+Shift", 0x700}};
    return defs;
}

int findComboIndex(const QComboBox* combo, int data) {
    const int index = combo->findData(data);
    return index >= 0 ? index : 0;
}

void selectKeyCode(QComboBox* combo, int code) {
    int index = combo->findData(code);
    if (index < 0) {
        // Tasti non inclusi nell'elenco (per esempio tasti multimediali):
        // non cadere sul primo item, aggiungere una voce con il codice reale.
        combo->addItem(QStringLiteral("0x%1").arg(code, 0, 16), code);
        index = combo->count() - 1;
    }
    combo->setCurrentIndex(index);
}

}  // namespace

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
    table_->horizontalHeaderItem(2)->setToolTip(
        QStringLiteral("Canale MIDI; con Tipo = KEY diventa il modificatore"));
    table_->horizontalHeaderItem(3)->setToolTip(
        QStringLiteral("Valore MIDI; con Tipo = KEY diventa il tasto della tastiera"));
    const int widths[] = {180, 90, 110, 210, 120, 115, 90};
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

    // Per MIDI si sceglie il canale e un valore numerico; per KEY i due campi
    // diventano modificatore e nome del tasto del computer.
    auto* channel = new QComboBox(table_);
    channel->setObjectName(QStringLiteral("channelCombo"));
    channel->addItem(QStringLiteral("ANY"), 0);
    for (int c = 1; c <= 16; ++c) channel->addItem(QString::number(c), c);

    auto* modifier = new QComboBox(table_);
    modifier->setObjectName(QStringLiteral("modifierCombo"));
    modifier->setToolTip(QStringLiteral("Modificatore del tasto (solo per KEY)"));
    for (const ModifierDef& def : modifierDefs()) modifier->addItem(
        QString::fromLatin1(def.label), def.code);

    auto* value = new QSpinBox(table_);
    value->setObjectName(QStringLiteral("valueSpin"));
    value->setRange(0, 0x3ff);

    auto* key = new QComboBox(table_);
    key->setObjectName(QStringLiteral("keyCombo"));
    key->setMaxVisibleItems(12);
    key->setToolTip(QStringLiteral("Tasto della tastiera del computer (solo per KEY)"));
    for (const KeyDef& def : keyDefs()) key->addItem(QString::fromLatin1(def.label), def.code);

    auto* channelStack = new QStackedWidget(table_);
    channelStack->addWidget(channel);
    channelStack->addWidget(modifier);
    auto* valueStack = new QStackedWidget(table_);
    valueStack->addWidget(value);
    valueStack->addWidget(key);

    auto* rule = new QComboBox(table_);
    rule->addItems({QStringLiteral("ANY"), QStringLiteral("EQUALS"), QStringLiteral("MIN")});
    rule->setCurrentText(QString::fromStdString(b.valueRule));

    auto* pass = new QCheckBox(table_);
    pass->setChecked(!b.consume);
    pass->setToolTip(QStringLiteral("Se attivo, il messaggio MIDI viene inviato anche al synth"));

    const bool isKey = b.triggerType == "KEY";
    channelStack->setCurrentIndex(isKey ? 1 : 0);
    valueStack->setCurrentIndex(isKey ? 1 : 0);
    if (isKey) {
        modifier->setCurrentIndex(findComboIndex(modifier, b.value & 0x700));
        selectKeyCode(key, b.value & ~0x700);
    } else {
        channel->setCurrentIndex(findComboIndex(channel, b.channel));
        value->setValue(b.value);
    }
    rule->setDisabled(isKey);
    pass->setDisabled(isKey);

    table_->setCellWidget(row, 0, action);
    table_->setCellWidget(row, 1, type);
    table_->setCellWidget(row, 2, channelStack);
    table_->setCellWidget(row, 3, valueStack);
    table_->setCellWidget(row, 4, rule);
    table_->setCellWidget(row, 5, pass);
    table_->setCellWidget(row, 6, buttonCell(QStringLiteral("Impara")));

    const auto updateKind = [=]() {
        const bool keyTrigger = type->currentText() == QStringLiteral("KEY");
        channelStack->setCurrentIndex(keyTrigger ? 1 : 0);
        valueStack->setCurrentIndex(keyTrigger ? 1 : 0);
        rule->setDisabled(keyTrigger);
        pass->setDisabled(keyTrigger);
    };
    connect(type, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this, updateKind](int) { updateKind(); emitChanged(); });
    for (QComboBox* combo : {action, channel, modifier, key, rule}) {
        if (combo == type) continue;
        connect(combo, qOverload<int>(&QComboBox::currentIndexChanged),
                this, &ControlsPane::emitChanged);
    }
    connect(value, qOverload<int>(&QSpinBox::valueChanged), this, &ControlsPane::emitChanged);
    connect(pass, &QCheckBox::toggled, this, &ControlsPane::emitChanged);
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
        auto* channel = table_->cellWidget(row, 2)
                            ->findChild<QComboBox*>(QStringLiteral("channelCombo"));
        auto* modifier = table_->cellWidget(row, 2)
                             ->findChild<QComboBox*>(QStringLiteral("modifierCombo"));
        auto* value = table_->cellWidget(row, 3)
                          ->findChild<QSpinBox*>(QStringLiteral("valueSpin"));
        auto* key = table_->cellWidget(row, 3)
                        ->findChild<QComboBox*>(QStringLiteral("keyCombo"));
        auto* rule = qobject_cast<QComboBox*>(table_->cellWidget(row, 4));
        auto* pass = qobject_cast<QCheckBox*>(table_->cellWidget(row, 5));
        if (!action || !type || !channel || !modifier || !value || !key || !rule || !pass)
            continue;
        MidiBinding b;
        b.id = row + 1;
        b.action = action->currentText().toStdString();
        b.triggerType = type->currentText().toStdString();
        if (b.triggerType == "KEY") {
            b.channel = 0;
            b.value = modifier->currentData().toInt() | key->currentData().toInt();
        } else {
            b.channel = channel->currentData().toInt();
            b.value = value->value();
        }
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
    auto* typeCombo = qobject_cast<QComboBox*>(table_->cellWidget(row, 1));
    auto* channelCombo = table_->cellWidget(row, 2)
                             ->findChild<QComboBox*>(QStringLiteral("channelCombo"));
    auto* modifier = table_->cellWidget(row, 2)
                         ->findChild<QComboBox*>(QStringLiteral("modifierCombo"));
    auto* spin = table_->cellWidget(row, 3)->findChild<QSpinBox*>(QStringLiteral("valueSpin"));
    auto* key = table_->cellWidget(row, 3)->findChild<QComboBox*>(QStringLiteral("keyCombo"));
    if (!typeCombo || !channelCombo || !modifier || !spin || !key) return;

    QSignalBlocker b1(typeCombo), b2(channelCombo), b3(modifier), b4(spin), b5(key);
    typeCombo->setCurrentText(type);
    const bool isKey = type == QStringLiteral("KEY");
    if (isKey) {
        modifier->setCurrentIndex(findComboIndex(modifier, value & 0x700));
        selectKeyCode(key, value & ~0x700);
    } else {
        channelCombo->setCurrentIndex(findComboIndex(channelCombo, channel));
        spin->setValue(value);
    }
    qobject_cast<QStackedWidget*>(table_->cellWidget(row, 2))
        ->setCurrentIndex(isKey ? 1 : 0);
    qobject_cast<QStackedWidget*>(table_->cellWidget(row, 3))
        ->setCurrentIndex(isKey ? 1 : 0);
    qobject_cast<QComboBox*>(table_->cellWidget(row, 4))->setDisabled(isKey);
    qobject_cast<QCheckBox*>(table_->cellWidget(row, 5))->setDisabled(isKey);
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
