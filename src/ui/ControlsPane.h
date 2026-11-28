#pragma once

#include <vector>

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QWidget>

#include "../core/Types.h"

namespace sint {

class ControlsPane : public QWidget {
    Q_OBJECT

public:
    explicit ControlsPane(QWidget* parent = nullptr);

    void setBindings(const std::vector<MidiBinding>& bindings);
    std::vector<MidiBinding> bindings() const;
    int currentRow() const;
    void setLearned(int row, const QString& type, int channel, int value);
    void appendLearned(const QString& action, const QString& type, int channel, int value);
    void showConflictWarning(const QString& text);

signals:
    void bindingsChanged(const std::vector<MidiBinding>& bindings);
    void learnRequested(int row);
    void restoreDefaultsRequested();

private slots:
    void onAdd();
    void onRemove();
    void onLearn();
    void emitChanged();

private:
    void addRow(const MidiBinding& binding);
    QWidget* buttonCell(const QString& text);

    QTableWidget* table_ = nullptr;
    QLabel* warning_ = nullptr;
    bool updating_ = false;
};

}  // namespace sint
