#include "ScorePane.h"

#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QStyle>
#include <QTextStream>
#include <QToolButton>

#include <algorithm>

namespace sint {
namespace {

// Gli spartiti generati dal MIDI sono TXT essenziali (testi e accordi allineati):
// le loro metriche di paginazione prendono precedenza sulle preferenze generali.
int textLinesPerPage(const ScoreRef& score, const UiSettings& ui) {
    return score.linesPerPage > 0 ? std::max(5, score.linesPerPage)
                                  : std::max(5, ui.linesPerPage);
}

int textCharsPerLine(const ScoreRef& score, const UiSettings& ui) {
    return score.charsPerLine > 0 ? std::max(20, score.charsPerLine)
                                  : std::max(20, ui.charsPerLine);
}

}  // namespace

ScorePane::ScorePane(QWidget* parent) : QWidget(parent), pdf_(this) {
    auto* toolbar = new QHBoxLayout();
    toolbar->setContentsMargins(4, 4, 4, 4);
    toolbar->setSpacing(4);

    auto* prev = new QPushButton(style()->standardIcon(QStyle::SP_ArrowLeft), QString(), this);
    auto* next = new QPushButton(style()->standardIcon(QStyle::SP_ArrowRight), QString(), this);
    prev->setFixedWidth(34);
    next->setFixedWidth(34);
    prev->setToolTip(QStringLiteral("Pagina precedente (PgUp / CC 85)"));
    next->setToolTip(QStringLiteral("Pagina successiva (PgDn / CC 84)"));
    connect(prev, &QPushButton::clicked, this, &ScorePane::onPrev);
    connect(next, &QPushButton::clicked, this, &ScorePane::onNext);

    pageSpin_ = new QSpinBox(this);
    pageSpin_->setMinimum(1);
    pageSpin_->setMaximum(1);
    pageSpin_->setFixedWidth(60);
    pageSpin_->setToolTip(QStringLiteral("Vai a pagina"));
    connect(pageSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &ScorePane::onPageEdited);
    pageLabel_ = new QLabel(QStringLiteral("/ 1"), this);

    auto* zoomOut = new QPushButton(QStringLiteral("-"), this);
    auto* zoomIn = new QPushButton(QStringLiteral("+"), this);
    zoomOut->setFixedWidth(28);
    zoomIn->setFixedWidth(28);
    zoomOut->setToolTip(QStringLiteral("Riduci zoom"));
    zoomIn->setToolTip(QStringLiteral("Aumenta zoom"));
    connect(zoomOut, &QPushButton::clicked, this, &ScorePane::onZoomOut);
    connect(zoomIn, &QPushButton::clicked, this, &ScorePane::onZoomIn);
    zoomSpin_ = new QSpinBox(this);
    zoomSpin_->setRange(25, 400);
    zoomSpin_->setSingleStep(25);
    zoomSpin_->setSuffix(QStringLiteral("%"));
    zoomSpin_->setFixedWidth(78);
    connect(zoomSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &ScorePane::setZoom);

    fitButton_ = new QPushButton(QStringLiteral("Adatta"), this);
    fitButton_->setCheckable(true);
    fitButton_->setChecked(true);
    connect(fitButton_, &QPushButton::toggled, this, &ScorePane::onFitToggled);

    auto* full = new QPushButton(QStringLiteral("Schermo intero"), this);
    auto* detach = new QPushButton(QStringLiteral("Stacca >"), this);
    connect(full, &QPushButton::clicked, this, &ScorePane::fullscreenRequested);
    connect(detach, &QPushButton::clicked, this, &ScorePane::detachRequested);

    toolbar->addWidget(prev);
    toolbar->addWidget(next);
    toolbar->addWidget(pageSpin_);
    toolbar->addWidget(pageLabel_);
    toolbar->addStretch(1);
    toolbar->addWidget(zoomOut);
    toolbar->addWidget(zoomSpin_);
    toolbar->addWidget(zoomIn);
    toolbar->addWidget(fitButton_);
    toolbar->addWidget(full);
    toolbar->addWidget(detach);

    view_ = new QLabel(this);
    view_->setAlignment(Qt::AlignCenter);
    view_->setBackgroundRole(QPalette::Window);
    view_->setAutoFillBackground(true);
    view_->setText(QStringLiteral("Nessuno spartito associato — scegli un file dal Brano"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(toolbar);
    layout->addWidget(view_, 1);
    setLayout(layout);
}

void ScorePane::setScore(const ScoreRef& score, const UiSettings& ui) {
    score_ = score;
    ui_ = ui;
    fitWidth_ = true;
    fitButton_->setChecked(true);
    zoom_ = 100;
    zoomSpin_->setValue(100);
    image_ = QImage();
    textLines_.clear();
    pdf_.close();

    const QString path = QString::fromStdString(score.path);
    if (path.isEmpty() || !QFile::exists(path)) {
        clearScore(QStringLiteral("File spartito non trovato: ") + path);
        return;
    }
    if (score.kind == "PDF") {
        const auto err = pdf_.load(path);
        if (err != QPdfDocument::NoError || pdf_.status() != QPdfDocument::Ready ||
            pdf_.pageCount() <= 0) {
            clearScore(QStringLiteral("PDF non valido: ") + path);
            return;
        }
        pageCount_ = pdf_.pageCount();
        hasScore_ = true;
    } else if (score.kind == "IMAGE") {
        if (!image_.load(path)) {
            clearScore(QStringLiteral("Immagine non valida: ") + path);
            return;
        }
        pageCount_ = 1;
        hasScore_ = true;
    } else {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            clearScore(QStringLiteral("File di testo non leggibile: ") + path);
            return;
        }
        QTextStream in(&f);
        in.setCodec("UTF-8");
        const int maxChars = textCharsPerLine(score, ui);
        while (!in.atEnd()) {
            QString line = in.readLine();
            while (line.size() > maxChars) {
                textLines_.append(line.left(maxChars));
                line = line.mid(maxChars);
            }
            textLines_.append(line);
        }
        f.close();
        const int perPage = textLinesPerPage(score, ui);
        pageCount_ = std::max(1, (textLines_.size() + perPage - 1) / perPage);
        hasScore_ = true;
    }
    setPage(1);
}

void ScorePane::clearScore(const QString& message) {
    hasScore_ = false;
    pageCount_ = 0;
    page_ = 1;
    view_->setText(message);
    updateToolbar();
}

void ScorePane::setPage(int page) {
    if (!hasScore_) return;
    page_ = std::max(1, std::min(page, pageCount_));
    renderPage();
    updateToolbar();
    emit pageChanged(page_);
}

void ScorePane::setZoom(int percent) {
    zoom_ = std::max(25, std::min(percent, 400));
    if (zoomSpin_->value() != zoom_) zoomSpin_->setValue(zoom_);
    renderPage();
}

void ScorePane::setFitWidth(bool fit) {
    fitWidth_ = fit;
    if (fitButton_->isChecked() != fit) fitButton_->setChecked(fit);
    renderPage();
}

void ScorePane::renderPage() {
    if (!hasScore_) return;
    if (score_.kind == "PDF") renderPdf();
    else if (score_.kind == "TXT") renderText();
    else renderImage();
}

void ScorePane::renderPdf() {
    if (page_ < 1 || page_ > pageCount_) return;
    const QSizeF pt = pdf_.pageSize(page_ - 1);
    const double scale = fitWidth_ && pt.width() > 0
                             ? std::max(10.0, view_->width() - 24.0) / pt.width()
                             : (zoom_ / 100.0) * 1.333;
    const QSize target(qMax(64, qRound(pt.width() * scale)),
                       qMax(64, qRound(pt.height() * scale)));
    const QImage rendered = pdf_.render(page_ - 1, target);
    if (rendered.isNull()) {
        clearScore(QStringLiteral("Errore durante il rendering della pagina PDF"));
        return;
    }
    view_->setPixmap(QPixmap::fromImage(rendered).scaled(
        view_->size() - QSize(16, 16), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

void ScorePane::renderText() {
    const int perPage = textLinesPerPage(score_, ui_);
    const int start = (page_ - 1) * perPage;
    QStringList chunk;
    for (int i = 0; i < perPage && start + i < textLines_.size(); ++i)
        chunk.append(textLines_.at(start + i));
    const QString html = QStringLiteral("<pre style='font-family:Consolas,monospace;font-size:10pt;'>") +
                         chunk.join(QStringLiteral("\n")).toHtmlEscaped() +
                         QStringLiteral("</pre>");
    view_->setText(html);
}

void ScorePane::renderImage() {
    if (image_.isNull()) return;
    view_->setPixmap(QPixmap::fromImage(image_).scaled(
        view_->size() - QSize(16, 16), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

void ScorePane::updateToolbar() {
    pageSpin_->blockSignals(true);
    pageSpin_->setMaximum(std::max(1, pageCount_));
    pageSpin_->setValue(std::max(1, page_));
    pageSpin_->blockSignals(false);
    pageLabel_->setText(QStringLiteral("/ %1").arg(std::max(1, pageCount_)));
}

void ScorePane::onPrev() { setPage(page_ - 1); }
void ScorePane::onNext() { setPage(page_ + 1); }
void ScorePane::onPageEdited() { setPage(pageSpin_->value()); }
void ScorePane::onZoomIn() { setZoom(zoom_ + 25); }
void ScorePane::onZoomOut() { setZoom(zoom_ - 25); }
void ScorePane::onFitToggled(bool checked) { setFitWidth(checked); }

}  // namespace sint
