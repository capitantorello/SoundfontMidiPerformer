#include "ScorePane.h"

#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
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

int textFontPointSize(int zoom) { return std::max(6, qRound(10.0 * zoom / 100.0)); }

// Il numero di colonne dipende dalla larghezza reale del visualizzatore e
// dallo zoom, con il limite configurato come tetto massimo.
int textWrapColumns(const ScoreRef& score, const UiSettings& ui, int viewWidth, int zoom) {
    const QFontMetrics metrics(QFont(QStringLiteral("Consolas"), textFontPointSize(zoom)));
    const int charWidth = std::max(1, metrics.horizontalAdvance(QStringLiteral("M")));
    const int available = std::max(120, viewWidth - 32);
    const int byWidth = std::max(20, available / charWidth);
    return std::min(textCharsPerLine(score, ui), byWidth);
}

int textLinesPerPageForView(const ScoreRef& score, const UiSettings& ui, int viewHeight,
                            int zoom) {
    const QFontMetrics metrics(QFont(QStringLiteral("Consolas"), textFontPointSize(zoom)));
    const int lineHeight = std::max(1, metrics.lineSpacing());
    const int available = std::max(80, viewHeight - 24);
    const int byHeight = std::max(5, available / lineHeight);
    const int configured = score.linesPerPage > 0 ? std::max(5, score.linesPerPage)
                                                  : std::max(5, ui.linesPerPage);
    // Lo zoom deve cambiare il numero di pagine: con zoom alto mostro meno righe,
    // con zoom basso posso mostrarne di più fino al limite configurato.
    return std::min(configured, byHeight);
}

// A capo sulle parole: non taglia le parole a metà come faceva il vecchio
// taglio fisso a 100 caratteri, e mantiene le righe vuote del file TXT.
QStringList wrapTextLines(const QStringList& source, int maxChars) {
    QStringList result;
    for (const QString& original : source) {
        if (original.isEmpty()) {
            result.append(QString());
            continue;
        }
        QString line = original;
        while (line.size() > maxChars) {
            int split = -1;
            for (int i = maxChars; i >= 1; --i) {
                if (line.at(i).isSpace()) {
                    split = i;
                    break;
                }
            }
            if (split < 0) split = maxChars;  // token più lungo della riga
            QString chunk = line.left(split);
            while (!chunk.isEmpty() && chunk.back().isSpace()) chunk.chop(1);
            if (!chunk.isEmpty()) result.append(chunk);
            line = line.mid(split);
            while (!line.isEmpty() && line.front().isSpace()) line.remove(0, 1);
        }
        if (!line.isEmpty()) result.append(line);
    }
    return result;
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
    view_->setFont(QFont(QStringLiteral("Consolas"), 10));
    view_->setWordWrap(true);
    // Il testo e gli accordi allineati devono partire sempre dalla stessa
    // colonna: centrare il blocco <pre> spostava ogni riga in modo diverso.
    view_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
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
    rawTextLines_.clear();
    textLines_.clear();
    lastWrapWidth_ = -1;
    lastTextZoom_ = -1;
    page_ = 1;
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
        while (!in.atEnd()) rawTextLines_.append(in.readLine());
        f.close();
        hasScore_ = true;
        // La larghezza reale del pannello decide quante colonne mostrare:
        // nessuna riga viene mai tagliata, viene solo mandata a capo.
        reflowText();
    }
    setPage(1);
}

void ScorePane::clearScore(const QString& message) {
    hasScore_ = false;
    pageCount_ = 0;
    page_ = 1;
    rawTextLines_.clear();
    textLines_.clear();
    lastWrapWidth_ = -1;
    lastTextZoom_ = -1;
    view_->setText(message);
    updateToolbar();
}

void ScorePane::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (hasScore_ && score_.kind == "TXT") reflowText();
}

void ScorePane::reflowText() {
    if (!hasScore_ || score_.kind != "TXT") return;
    const int columns = textWrapColumns(score_, ui_, view_->width(), zoom_);
    const int perPage = std::max(1, textLinesPerPageForView(score_, ui_, view_->height(), zoom_));

    const int oldPerPage =
        (!textLines_.isEmpty() && pageCount_ > 0)
            ? std::max(1, (static_cast<int>(textLines_.size()) + pageCount_ - 1) / pageCount_)
            : perPage;
    const int firstLine = std::max(0, (page_ - 1) * oldPerPage);

    const bool wrapChanged = columns != lastWrapWidth_ || zoom_ != lastTextZoom_;
    if (wrapChanged) {
        lastWrapWidth_ = columns;
        lastTextZoom_ = zoom_;
        textLines_ = wrapTextLines(rawTextLines_, columns);
    }

    pageCount_ = std::max(1, (static_cast<int>(textLines_.size()) + perPage - 1) / perPage);
    page_ = std::max(1, std::min(firstLine / perPage + 1, pageCount_));
    updateToolbar();
    renderPage();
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
    if (hasScore_ && score_.kind == "TXT") {
        lastWrapWidth_ = -1;
        lastTextZoom_ = -1;
        reflowText();
    } else {
        renderPage();
    }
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
    const int perPage = textLinesPerPageForView(score_, ui_, view_->height(), zoom_);
    const int start = (page_ - 1) * perPage;
    QStringList chunk;
    for (int i = 0; i < perPage && start + i < textLines_.size(); ++i)
        chunk.append(textLines_.at(start + i));
    const int fontPt = textFontPointSize(zoom_);
    const QString html =
        QStringLiteral("<pre style='font-family:Consolas,monospace;font-size:%1pt;'>")
            .arg(fontPt) +
        chunk.join(QStringLiteral("\n")).toHtmlEscaped() + QStringLiteral("</pre>");
    view_->setText(html);
}

void ScorePane::renderImage() {
    if (image_.isNull()) return;
    const QSize base = view_->size() - QSize(16, 16);
    const QSize target(std::max(1, base.width() * zoom_ / 100),
                       std::max(1, base.height() * zoom_ / 100));
    view_->setPixmap(QPixmap::fromImage(image_).scaled(
        target, Qt::KeepAspectRatio, Qt::SmoothTransformation));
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
