#pragma once

#include <QImage>
#include <QLabel>
#include <QObject>
#include <QPushButton>
#include <QResizeEvent>
#include <QSpinBox>
#include <QString>
#include <QStringList>
#include <QVBoxLayout>
#include <QWidget>

#include <QtPdf/qpdfdocument.h>

#include "../core/Types.h"

namespace sint {

class ScorePane : public QWidget {
    Q_OBJECT

public:
    explicit ScorePane(QWidget* parent = nullptr);

    void setScore(const ScoreRef& score, const UiSettings& ui);
    void clearScore(const QString& message);
    int pageCount() const { return pageCount_; }
    int currentPage() const { return page_; }
    void setPage(int page);
    void setZoom(int percent);
    void setFitWidth(bool fit);
    QString scorePath() const { return QString::fromStdString(score_.path); }

signals:
    void pageChanged(int page);
    void detachRequested();
    void fullscreenRequested();

private slots:
    void onPrev();
    void onNext();
    void onPageEdited();
    void onZoomIn();
    void onZoomOut();
    void onFitToggled(bool checked);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void renderPage();
    void renderPdf();
    void renderText();
    void renderImage();
    void reflowText();
    void updateToolbar();

    QPdfDocument pdf_;
    QImage image_;
    QStringList rawTextLines_;
    QStringList textLines_;
    int lastWrapWidth_ = -1;
    int lastTextZoom_ = -1;
    ScoreRef score_;
    UiSettings ui_;
    int page_ = 1;
    int pageCount_ = 0;
    int zoom_ = 100;
    bool fitWidth_ = true;
    bool hasScore_ = false;

    QLabel* view_ = nullptr;
    QSpinBox* pageSpin_ = nullptr;
    QLabel* pageLabel_ = nullptr;
    QSpinBox* zoomSpin_ = nullptr;
    QPushButton* fitButton_ = nullptr;
};

}  // namespace sint
