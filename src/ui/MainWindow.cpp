#include "MainWindow.h"

#include <QAbstractItemView>
#include <QAction>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStyle>
#include <QSplitter>
#include <QStatusBar>
#include <QVBoxLayout>

#include <algorithm>

#include "../core/Library.h"
#include "../core/MidiImport.h"
#include "../core/Pack.h"
#include "../core/Zip.h"

namespace sint {
namespace {

QString scoreKindFor(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("pdf")) return QStringLiteral("PDF");
    if (suffix == QStringLiteral("txt")) return QStringLiteral("TXT");
    return QStringLiteral("IMAGE");
}

int keyCode(QKeyEvent* event) {
    int code = static_cast<int>(event->nativeVirtualKey());
    if (event->modifiers() & Qt::ControlModifier) code |= 0x100;
    if (event->modifiers() & Qt::AltModifier) code |= 0x200;
    if (event->modifiers() & Qt::ShiftModifier) code |= 0x400;
    return code;
}

QString sceneShortcutLabel(int scene) {
    if (scene <= 12) return QStringLiteral("F%1").arg(scene);
    return QStringLiteral("Ctrl+F%1").arg(scene - 12);
}

}  // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    std::string loadError;
    settings_ = loadSettings(&loadError);
    if (!loadError.empty()) {
        QMessageBox::warning(this, QStringLiteral("Configurazione"),
                             QString::fromStdString("Impossibile leggere la configurazione: " + loadError +
                                                    "\nVerranno usati i valori predefiniti."));
    }
    normalizeSettings(settings_);
    if (settings_.registrations.empty()) settings_ = defaultSettings();
    settings_.activeRegistrationIndex =
        clampInt(settings_.activeRegistrationIndex, 0, static_cast<int>(settings_.registrations.size()) - 1);

    buildUi();
    refreshAll();
    refreshDeviceLists();

    connect(&pollTimer_, &QTimer::timeout, this, &MainWindow::pollEngine);
    pollTimer_.start(20);
    saveTimer_.setSingleShot(true);
    saveTimer_.setInterval(500);
    connect(&saveTimer_, &QTimer::timeout, this, &MainWindow::saveNow);

    std::string error;
    if (!engine_.openAudio(settings_.audio.deviceId,
                           settings_.audio.sampleRate, settings_.audio.bufferFrames, &error)) {
        lastError_ = QString::fromStdString(error);
        statusLabel_->setText(QStringLiteral("Audio non avviato: ") + lastError_);
    }
    error.clear();
    if (!engine_.openMidiInputs(settings_.midiInputs, &error)) {
        if (!error.empty()) logMessage("MIDI: " + error);
    }
    error.clear();
    if (!settings_.soundFonts.empty() &&
        !engine_.setSoundFontLibrary(settings_.soundFonts, settings_.activeSoundFontId, &error)) {
        lastError_ = QString::fromStdString(error);
        statusLabel_->setText(QStringLiteral("SoundFont: ") + lastError_);
    } else if (settings_.soundFonts.empty()) {
        statusLabel_->setText(QStringLiteral("Nessun SoundFont caricato — caricare un file .sf2 dalle Impostazioni"));
    }
    applySceneToEngine();
    settingsPane_->setStatus(statusLabel_->text(), !lastError_.isEmpty());
}

MainWindow::~MainWindow() {
    saveTimer_.stop();
    saveNow();
}

void MainWindow::buildUi() {
    setWindowTitle(QStringLiteral("SoundfontMidiPerformer — Expander GM 16 tracce"));
    resize(1024, 600);
    setMinimumSize(1024, 600);

    auto* fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
    auto* importAction = fileMenu->addAction(QStringLiteral("&Importa .scenepack..."));
    auto* exportAction = fileMenu->addAction(QStringLiteral("&Esporta .scenepack..."));
    fileMenu->addSeparator();
    auto* saveAction = fileMenu->addAction(QStringLiteral("&Salva ora"));
    fileMenu->addSeparator();
    auto* quitAction = fileMenu->addAction(QStringLiteral("&Esci"));
    connect(importAction, &QAction::triggered, this, &MainWindow::onImport);
    connect(exportAction, &QAction::triggered, this, &MainWindow::onExport);
    connect(saveAction, &QAction::triggered, this, &MainWindow::saveNow);
    connect(quitAction, &QAction::triggered, this, &QWidget::close);

    auto* regMenu = menuBar()->addMenu(QStringLiteral("&Brano"));
    connect(regMenu->addAction(QStringLiteral("&Nuova")), &QAction::triggered,
            this, &MainWindow::onNewRegistration);
    connect(regMenu->addAction(QStringLiteral("Crea brano da midi file")), &QAction::triggered,
            this, &MainWindow::onNewRegistrationFromMidi);
    connect(regMenu->addAction(QStringLiteral("Apri nel Lettore Karaoke...")), &QAction::triggered,
            this, &MainWindow::onOpenKaraokeFile);
    connect(regMenu->addAction(QStringLiteral("&Duplica")), &QAction::triggered,
            this, &MainWindow::onDuplicateRegistration);
    connect(regMenu->addAction(QStringLiteral("&Rinomina")), &QAction::triggered,
            this, &MainWindow::onRenameRegistration);
    connect(regMenu->addAction(QStringLiteral("&Elimina")), &QAction::triggered,
            this, &MainWindow::onDeleteRegistration);
    regMenu->addSeparator();
    connect(regMenu->addAction(QStringLiteral("&Associa spartito...")), &QAction::triggered,
            this, &MainWindow::onAssignScore);
    connect(regMenu->addAction(QStringLiteral("&Rimuovi spartito")), &QAction::triggered,
            this, &MainWindow::onRemoveScore);

    auto* helpMenu = menuBar()->addMenu(QStringLiteral("&Aiuto"));
    helpMenu->addAction(QStringLiteral("Scene: F1-F12 / Ctrl+F1-F4 | PgUp/PgDn: pagina | Ctrl+PgUp/PgDn: brano"))->setEnabled(false);
    helpMenu->addAction(QStringLiteral("CC 20-31/33-36: scena diretta | CC 81/80: scena | CC 82/83: brano | CC 84/85: pagina | CC 120: Panic"))->setEnabled(false);

    auto* top = new QToolBar(QStringLiteral("Barra superiore"), this);
    top->setMovable(false);
    top->addWidget(new QLabel(QStringLiteral("Brano:"), top));
    registrationCombo_ = new QComboBox(top);
    registrationCombo_->setMinimumWidth(180);
    top->addWidget(registrationCombo_);
    top->addAction(style()->standardIcon(QStyle::SP_ArrowLeft),
                   QStringLiteral("Brano precedente"), this,
                   [this]() { moveRegistration(-1); });
    top->addAction(style()->standardIcon(QStyle::SP_ArrowRight),
                   QStringLiteral("Brano successivo"), this,
                   [this]() { moveRegistration(1); });
    top->addSeparator();
    top->addWidget(new QLabel(QStringLiteral("Playlist:"), top));
    playlistCombo_ = new QComboBox(top);
    playlistCombo_->setMinimumWidth(140);
    top->addWidget(playlistCombo_);
    top->addSeparator();
    top->addAction(QStringLiteral("Panic"), this, [this]() { dispatchAction(static_cast<int>(Action::Panic)); });
    top->addAction(QStringLiteral("Importa"), this, &MainWindow::onImport);
    top->addAction(QStringLiteral("Esporta"), this, &MainWindow::onExport);
    addToolBar(top);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    auto* sidebar = new QTabWidget(splitter);
    sidebar->setDocumentMode(true);

    auto* playlistTab = new QWidget(sidebar);
    auto* sideLayout = new QVBoxLayout(playlistTab);
    sideLayout->setContentsMargins(4, 4, 4, 4);
    playlistItems_ = new QListWidget(playlistTab);
    sideLayout->addWidget(playlistItems_, 1);
    auto* sideButtons = new QHBoxLayout();
    auto* addBrano = new QPushButton(QStringLiteral("+"), playlistTab);
    auto* removeBrano = new QPushButton(QStringLiteral("-"), playlistTab);
    playlistMoveUp_ = new QPushButton(QStringLiteral("▲"), playlistTab);
    playlistMoveDown_ = new QPushButton(QStringLiteral("▼"), playlistTab);
    addBrano->setToolTip(QStringLiteral("Aggiungi brano corrente alla playlist"));
    removeBrano->setToolTip(QStringLiteral("Rimuovi brano selezionato dalla playlist"));
    playlistMoveUp_->setToolTip(QStringLiteral("Sposta il brano selezionato prima"));
    playlistMoveDown_->setToolTip(QStringLiteral("Sposta il brano selezionato dopo"));
    sideButtons->addWidget(addBrano);
    sideButtons->addWidget(removeBrano);
    sideButtons->addWidget(playlistMoveUp_);
    sideButtons->addWidget(playlistMoveDown_);
    connect(addBrano, &QPushButton::clicked, this, &MainWindow::onAddToPlaylist);
    connect(removeBrano, &QPushButton::clicked, this, &MainWindow::onRemoveFromPlaylist);
    connect(playlistMoveUp_, &QPushButton::clicked, this, &MainWindow::onMovePlaylistItemUp);
    connect(playlistMoveDown_, &QPushButton::clicked, this, &MainWindow::onMovePlaylistItemDown);
    sideLayout->addLayout(sideButtons);
    auto* newList = new QPushButton(QStringLiteral("Nuova playlist"), playlistTab);
    auto* delList = new QPushButton(QStringLiteral("Elimina playlist"), playlistTab);
    connect(newList, &QPushButton::clicked, this, &MainWindow::onAddPlaylist);
    connect(delList, &QPushButton::clicked, this, &MainWindow::onRemovePlaylist);
    sideLayout->addWidget(newList);
    sideLayout->addWidget(delList);
    sidebar->addTab(playlistTab, QStringLiteral("Playlist"));

    auto* filesTab = new QWidget(sidebar);
    auto* filesLayout = new QVBoxLayout(filesTab);
    filesLayout->setContentsMargins(4, 4, 4, 4);
    fsModel_ = new QFileSystemModel(this);
    fsModel_->setRootPath(QString());
    fsModel_->setNameFilters({QStringLiteral("*.mid"), QStringLiteral("*.midi"),
                              QStringLiteral("*.smf"), QStringLiteral("*.kar")});
    fsModel_->setNameFilterDisables(false);
    fileTree_ = new QTreeView(filesTab);
    fileTree_->setModel(fsModel_);
    fileTree_->setRootIndex(fsModel_->index(QDir::homePath()));
    fileTree_->setSelectionMode(QAbstractItemView::SingleSelection);
    fileTree_->setExpandsOnDoubleClick(true);
    for (int c = 1; c < fsModel_->columnCount(); ++c) fileTree_->hideColumn(c);
    fileTree_->header()->hide();
    const QModelIndex home = fsModel_->index(QDir::homePath());
    fileTree_->scrollTo(home);
    fileTree_->setCurrentIndex(home);
    filesLayout->addWidget(fileTree_, 1);
    auto* fileButtons = new QHBoxLayout();
    auto* openKaraoke = new QPushButton(QStringLiteral("Apri in Karaoke"), filesTab);
    auto* importMidi = new QPushButton(QStringLiteral("Importa brano MIDI"), filesTab);
    openKaraoke->setToolTip(QStringLiteral("Apre il file selezionato nel Lettore Karaoke"));
    importMidi->setToolTip(QStringLiteral("Crea brano/spartito dal MIDI selezionato"));
    fileButtons->addWidget(openKaraoke);
    fileButtons->addWidget(importMidi);
    filesLayout->addLayout(fileButtons);
    connect(fileTree_, &QTreeView::doubleClicked, this, &MainWindow::onFileTreeDoubleClicked);
    connect(openKaraoke, &QPushButton::clicked, this, &MainWindow::onOpenSelectedFileInKaraoke);
    connect(importMidi, &QPushButton::clicked, this, &MainWindow::onImportSelectedMidiFile);
    sidebar->addTab(filesTab, QStringLiteral("File MIDI"));
    splitter->addWidget(sidebar);

    scorePane_ = new ScorePane(splitter);
    karaokePane_ = new KaraokePlayerPane(engine_, splitter);
    tracksPane_ = new TracksPane(splitter);
    controlsPane_ = new ControlsPane(splitter);
    settingsPane_ = new SettingsPane(splitter);

    tabs_ = new QTabWidget(splitter);
    scoreHolder_ = new QWidget(tabs_);
    auto* holderLayout = new QVBoxLayout(scoreHolder_);
    holderLayout->setContentsMargins(0, 0, 0, 0);
    holderLayout->addWidget(scorePane_);
    tabs_->addTab(scoreHolder_, QStringLiteral("Spartito"));
    tabs_->addTab(karaokePane_, QStringLiteral("Lettore Karaoke"));
    tabs_->addTab(tracksPane_, QStringLiteral("Tracce"));
    tabs_->addTab(controlsPane_, QStringLiteral("Controlli"));
    tabs_->addTab(settingsPane_, QStringLiteral("Impostazioni"));
    splitter->addWidget(tabs_);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);

    auto* bottom = new QWidget(this);
    // La barra delle scene deve mantenere sempre la stessa altezza: lo spazio
    // in più della finestra va al splitter, non ai pulsanti. Le 16 scene stanno
    // su una sola riga per restare leggibili anche a 1024 px di larghezza.
    bottom->setFixedHeight(40);
    bottom->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    auto* bottomLayout = new QHBoxLayout(bottom);
    bottomLayout->setContentsMargins(4, 2, 4, 2);
    sceneLabel_ = new QLabel(QStringLiteral("Scena 1"), bottom);
    sceneLabel_->setFixedWidth(150);
    bottomLayout->addWidget(sceneLabel_);
    auto* sceneGrid = new QGridLayout();
    sceneGrid->setHorizontalSpacing(2);
    sceneGrid->setVerticalSpacing(2);
    for (int i = 0; i < kScenes; ++i) {
        const int scene = i + 1;
        auto* button = new QPushButton(QString::number(scene), bottom);
        button->setCheckable(true);
        button->setFixedSize(44, 28);
        button->setToolTip(QStringLiteral("Scena %1\nTasto: %2 · CC %3")
                               .arg(scene).arg(sceneShortcutLabel(scene)).arg(sceneCc(scene)));
        connect(button, &QPushButton::clicked, this, &MainWindow::onSceneButton);
        sceneButtons_.append(button);
        sceneGrid->addWidget(button, 0, i);
    }
    bottomLayout->addLayout(sceneGrid);
    bottomLayout->addStretch(1);
    statusLabel_ = new QLabel(bottom);
    statusLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    statusLabel_->setVisible(false);
    bottomLayout->addWidget(statusLabel_, 1);
    auto* mainLayout = new QVBoxLayout();
    mainLayout->addWidget(splitter);
    mainLayout->addWidget(bottom);
    auto* container = new QWidget(this);
    container->setLayout(mainLayout);
    setCentralWidget(container);

    connect(registrationCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &MainWindow::onRegistrationCombo);
    connect(playlistCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &MainWindow::onPlaylistCombo);
    connect(playlistItems_, &QListWidget::itemDoubleClicked,
            this, &MainWindow::onPlaylistItemDoubleClicked);
    connect(playlistItems_, &QListWidget::itemSelectionChanged,
            this, &MainWindow::onPlaylistSelectionChanged);
    connect(tracksPane_, &TracksPane::tracksChanged, this, &MainWindow::onTracksChanged);
    connect(tracksPane_, &TracksPane::globalFxChanged, this, &MainWindow::onGlobalFxChanged);
    connect(controlsPane_, &ControlsPane::bindingsChanged, this, &MainWindow::onBindingsChanged);
    connect(controlsPane_, &ControlsPane::restoreDefaultsRequested, this, &MainWindow::onRestoreBindings);
    connect(controlsPane_, &ControlsPane::learnRequested, this, &MainWindow::onLearnRequested);
    connect(scorePane_, &ScorePane::pageChanged, this, &MainWindow::onPageChanged);
    connect(karaokePane_, &KaraokePlayerPane::statusMessage, this, [this](const QString& text) {
        statusLabel_->setText(text);
        statusLabel_->setVisible(!text.isEmpty());
    });
    connect(scorePane_, &ScorePane::detachRequested, this, [this]() {
        onScoreDetachToggled(!settings_.ui.scoreDetached);
    });
    connect(scorePane_, &ScorePane::fullscreenRequested, this, [this]() {
        onScoreFullscreenToggled(!settings_.ui.scoreFullscreen);
    });
    connect(settingsPane_, &SettingsPane::audioApplyRequested, this, &MainWindow::onAudioApply);
    connect(settingsPane_, &SettingsPane::polyphonyChanged, this, &MainWindow::onPolyphonyChanged);
    connect(settingsPane_, &SettingsPane::globalTransposeChanged,
            this, &MainWindow::onGlobalTransposeChanged);
    connect(settingsPane_, &SettingsPane::midiApplyRequested, this, &MainWindow::onMidiApply);
    connect(settingsPane_, &SettingsPane::soundFontAddRequested, this, &MainWindow::onAddSoundFont);
    connect(settingsPane_, &SettingsPane::soundFontRemoveRequested, this, &MainWindow::onRemoveSoundFont);
    connect(settingsPane_, &SettingsPane::optionsChanged, this, &MainWindow::onOptionsChanged);
}

Registration* MainWindow::currentRegistration() {
    const int i = settings_.activeRegistrationIndex;
    if (i < 0 || i >= static_cast<int>(settings_.registrations.size())) return nullptr;
    return &settings_.registrations[static_cast<std::size_t>(i)];
}

const Registration* MainWindow::currentRegistration() const {
    const int i = settings_.activeRegistrationIndex;
    if (i < 0 || i >= static_cast<int>(settings_.registrations.size())) return nullptr;
    return &settings_.registrations[static_cast<std::size_t>(i)];
}

void MainWindow::refreshAll() {
    updatingUi_ = true;
    refreshRegistrationCombo();
    refreshPlaylists();
    refreshSceneButtons();
    refreshTracks();
    refreshControls();
    refreshSettings();
    refreshScore();
    updatingUi_ = false;
}

void MainWindow::refreshRegistrationCombo() {
    QSignalBlocker block(registrationCombo_);
    registrationCombo_->clear();
    for (std::size_t i = 0; i < settings_.registrations.size(); ++i)
        registrationCombo_->addItem(QString::fromStdString(settings_.registrations[i].name),
                                    static_cast<int>(i));
    registrationCombo_->setCurrentIndex(settings_.activeRegistrationIndex);
}

void MainWindow::refreshPlaylists() {
    QSignalBlocker blockCombo(playlistCombo_);
    QSignalBlocker blockList(playlistItems_);
    const QString previous = playlistCombo_->currentText();
    playlistCombo_->clear();
    for (const auto& p : settings_.playlists)
        playlistCombo_->addItem(QString::fromStdString(p.name),
                                QString::fromStdString(p.id));
    if (!previous.isEmpty()) playlistCombo_->setCurrentText(previous);
    if (playlistCombo_->currentIndex() < 0 && playlistCombo_->count() > 0)
        playlistCombo_->setCurrentIndex(0);

    playlistItems_->clear();
    const int idx = playlistCombo_->currentIndex();
    if (idx < 0 || idx >= static_cast<int>(settings_.playlists.size())) return;
    const auto& p = settings_.playlists[static_cast<std::size_t>(idx)];
    for (std::size_t i = 0; i < p.items.size(); ++i) {
        const auto& id = p.items[i];
        const auto it = std::find_if(settings_.registrations.begin(), settings_.registrations.end(),
                                     [&](const Registration& r) { return r.id == id; });
        auto* item = new QListWidgetItem(QString::number(i + 1) + QStringLiteral(". ") +
                                         QString::fromStdString(it != settings_.registrations.end()
                                                                    ? it->name : "<brano mancante>"));
        item->setData(Qt::UserRole, QString::fromStdString(id));
        playlistItems_->addItem(item);
    }
    const int activeId = settings_.activeRegistrationIndex;
    if (activeId >= 0 && activeId < static_cast<int>(settings_.registrations.size())) {
        const auto& activeIdStr = settings_.registrations[static_cast<std::size_t>(activeId)].id;
        const auto it = std::find(p.items.begin(), p.items.end(), activeIdStr);
        if (it != p.items.end())
            playlistItems_->setCurrentRow(static_cast<int>(it - p.items.begin()));
    }
    updatePlaylistButtons();
}

void MainWindow::updatePlaylistButtons() {
    const int row = playlistItems_->currentRow();
    const int count = playlistItems_->count();
    playlistMoveUp_->setEnabled(row > 0);
    playlistMoveDown_->setEnabled(row >= 0 && row < count - 1);
}

void MainWindow::refreshSceneButtons() {
    const Registration* r = currentRegistration();
    const int active = clampInt(settings_.activeScene, 1, kScenes);
    for (int i = 0; i < kScenes; ++i) {
        const int scene = i + 1;
        const QString name = r ? QString::fromStdString(r->scenes[i].name) : QString();
        QPushButton* button = sceneButtons_[i];
        const QSignalBlocker block(button);
        button->setChecked(scene == active);
        const QString text = name.isEmpty() ? QString::number(scene)
                                            : QStringLiteral("%1 %2").arg(scene).arg(name);
        button->setText(button->fontMetrics().elidedText(text, Qt::ElideRight, 40));
        button->setToolTip(QStringLiteral("Scena %1%2\nTasto: %3 · CC %4")
                               .arg(scene)
                               .arg(name.isEmpty() ? QString() : QStringLiteral(" — ") + name)
                               .arg(sceneShortcutLabel(scene))
                               .arg(sceneCc(scene)));
    }
    const QString activeName = r ? QString::fromStdString(r->scenes[active - 1].name) : QString();
    const QString label = activeName.isEmpty() ? QStringLiteral("Scena %1").arg(active)
                                               : QStringLiteral("Scena %1 — %2").arg(active).arg(activeName);
    sceneLabel_->setText(sceneLabel_->fontMetrics().elidedText(label, Qt::ElideRight, 146));
    sceneLabel_->setToolTip(label);
}

void MainWindow::refreshScore() {
    Registration* r = currentRegistration();
    if (!r || !r->score) {
        scorePane_->clearScore(QStringLiteral("Nessuno spartito associato — usa Brano > Associa spartito"));
        return;
    }
    scorePane_->setScore(*r->score, settings_.ui);
    const int page = clampInt(r->currentPage, 1, std::max(1, scorePane_->pageCount()));
    r->currentPage = page;
    scorePane_->setPage(page);
}

void MainWindow::refreshTracks() {
    const Registration* r = currentRegistration();
    if (!r) return;
    tracksPane_->setTracks(r->scenes[clampInt(settings_.activeScene, 1, kScenes) - 1].tracks);
    tracksPane_->setGlobalFx(r->scenes[clampInt(settings_.activeScene, 1, kScenes) - 1].global);
}

void MainWindow::refreshControls() { controlsPane_->setBindings(settings_.bindings); }

void MainWindow::refreshSettings() { settingsPane_->setSettings(settings_); }

void MainWindow::refreshDeviceLists() {
    QStringList audio;
    for (const auto& d : engine_.audioDevices()) audio.append(QString::fromStdString(d));
    QStringList midi;
    for (const auto& d : engine_.midiDevices()) midi.append(QString::fromStdString(d));
    settingsPane_->setDeviceLists(audio, midi);
    if (!audio.isEmpty() && (settings_.audio.deviceId.empty() ||
                             !audio.contains(QString::fromStdString(settings_.audio.deviceId)))) {
        settings_.audio.deviceId = audio.first().toStdString();
    }
    settingsPane_->setSettings(settings_);
}

void MainWindow::scheduleSave() {
    if (updatingUi_) return;
    saveTimer_.start();
}

void MainWindow::saveNow() {
    std::string error;
    if (!saveSettings(settings_, &error)) {
        lastError_ = QString::fromStdString(error);
        logMessage("Salvataggio fallito: " + error);
    }
}

void MainWindow::applySceneToEngine() {
    const Registration* r = currentRegistration();
    if (!r) return;
    const auto& scene = r->scenes[clampInt(settings_.activeScene, 1, kScenes) - 1];
    engine_.updateState(scene, settings_.bindings, settings_.globalTranspose);
}

void MainWindow::applyRegistrationViewPolicy() {
    Registration* r = currentRegistration();
    if (!r) return;
    if (!r->rememberLastSceneAndPage) {
        settings_.activeScene = 1;
        r->currentPage = 1;
    } else {
        settings_.activeScene = clampInt(settings_.activeScene, 1, kScenes);
    }
}

void MainWindow::setActiveScene(int scene, bool fromMidi) {
    const int next = clampInt(scene, 1, kScenes);
    if (next == settings_.activeScene && !fromMidi) return;
    // F5.3: cambio scena = all notes off prima del nuovo snapshot.
    engine_.panic();
    settings_.activeScene = next;
    updatingUi_ = true;
    refreshSceneButtons();
    refreshTracks();
    updatingUi_ = false;
    applySceneToEngine();
    scheduleSave();
}

void MainWindow::dispatchAction(int action) {
    const Action a = static_cast<Action>(action);
    const int value = static_cast<int>(a);
    if (value >= static_cast<int>(Action::Scene1) && value <= static_cast<int>(Action::Scene16)) {
        setActiveScene(value - static_cast<int>(Action::Scene1) + 1, true);
        return;
    }
    const int holdTrack = holdTrackFromAction(a);
    if (holdTrack > 0) {
        Registration* r = currentRegistration();
        if (!r) return;
        auto& track = r->scenes[clampInt(settings_.activeScene, 1, kScenes) - 1]
                          .tracks[holdTrack - 1];
        track.hold = !track.hold;
        refreshTracks();
        applySceneToEngine();
        scheduleSave();
        return;
    }
    switch (a) {
        case Action::PlaybackPlayPause: karaokePane_->playPause(); break;
        case Action::PlaybackStop: karaokePane_->stop(); break;
        case Action::PlaybackSeekNextBar:
            karaokePane_->seekBarBeat(karaokePane_->bar() + 1, 1);
            break;
        case Action::PlaybackSeekPrevBar:
            karaokePane_->seekBarBeat(std::max(1, karaokePane_->bar() - 1), 1);
            break;
        case Action::PlaybackSpeedUp: karaokePane_->stepSpeed(0.25); break;
        case Action::PlaybackSpeedDown: karaokePane_->stepSpeed(-0.25); break;
        case Action::PlaybackTransposeUp: karaokePane_->stepTranspose(1); break;
        case Action::PlaybackTransposeDown: karaokePane_->stepTranspose(-1); break;
        case Action::PlaybackTransposeReset: karaokePane_->setTranspose(0); break;
        case Action::SceneNext: setActiveScene(settings_.activeScene + 1, true); break;
        case Action::ScenePrev: setActiveScene(settings_.activeScene - 1, true); break;
        case Action::RegistrationNext: moveRegistration(1); break;
        case Action::RegistrationPrev: moveRegistration(-1); break;
        case Action::PlaylistNext: movePlaylist(1); break;
        case Action::PlaylistPrev: movePlaylist(-1); break;
        case Action::PageNext: scorePane_->setPage(scorePane_->currentPage() + 1); break;
        case Action::PagePrev: scorePane_->setPage(scorePane_->currentPage() - 1); break;
        case Action::PageFirst: scorePane_->setPage(1); break;
        case Action::PageLast: scorePane_->setPage(scorePane_->pageCount()); break;
        case Action::Panic: engine_.panic(); break;
        case Action::ToggleScore:
            if (settings_.ui.scoreDetached) onScoreDetachToggled(false);
            else onScoreDetachToggled(true);
            break;
    }
}

void MainWindow::pollEngine() {
    AudioEngine::ControlEvent event;
    while (engine_.popControl(event)) {
        if (event.action >= 0) dispatchAction(event.action);
    }
    if (!learning_) {
        AudioEngine::MidiEvent discard;
        while (engine_.popLearn(discard)) {}
    }
    if (learning_) {
        AudioEngine::MidiEvent midi;
        while (engine_.popLearn(midi)) {
            const int status = midi.status & 0xf0;
            QString type;
            int value = -1;
            if (status == 0xb0) { type = QStringLiteral("CC"); value = midi.data1; }
            else if (status == 0x90 || status == 0x80) { type = QStringLiteral("NOTE"); value = midi.data1; }
            else if (status == 0xc0) { type = QStringLiteral("PROGRAM"); value = midi.data1; }
            if (!type.isEmpty() && value >= 0) {
                controlsPane_->setLearned(learnRow_, type, (midi.status & 0x0f) + 1, value);
                learning_ = false;
                learnRow_ = -1;
                statusLabel_->setText(QStringLiteral("Apprendimento completato"));
                statusLabel_->setVisible(true);
            }
        }
    }
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
    const int code = keyCode(event);
    if (learning_) {
        controlsPane_->setLearned(learnRow_, QStringLiteral("KEY"), 0, code);
        learning_ = false;
        learnRow_ = -1;
        statusLabel_->setText(QStringLiteral("Tasto appreso: 0x%1").arg(code, 0, 16));
        statusLabel_->setVisible(true);
        event->accept();
        return;
    }
    for (const auto& b : settings_.bindings) {
        if (b.triggerType == "KEY" && b.value == code) {
            const auto action = actionFromName(b.action);
            if (action) {
                dispatchAction(static_cast<int>(*action));
                event->accept();
                return;
            }
        }
    }
    QMainWindow::keyPressEvent(event);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    saveNow();
    engine_.closeMidi();
    engine_.closeAudio();
    QMainWindow::closeEvent(event);
}

void MainWindow::onRegistrationCombo(int index) {
    if (updatingUi_ || index < 0 || index >= static_cast<int>(settings_.registrations.size())) return;
    settings_.activeRegistrationIndex = index;
    applyRegistrationViewPolicy();
    refreshSceneButtons();
    refreshTracks();
    refreshScore();
    refreshPlaylists();
    applySceneToEngine();
    scheduleSave();
}

void MainWindow::onSceneButton() {
    auto* button = qobject_cast<QPushButton*>(sender());
    if (!button) return;
    const int index = sceneButtons_.indexOf(button);
    if (index >= 0) setActiveScene(index + 1);
}

void MainWindow::onPlaylistCombo(int index) {
    if (updatingUi_ || index < 0 || index >= static_cast<int>(settings_.playlists.size())) return;
    refreshPlaylists();
}

void MainWindow::onPlaylistItemDoubleClicked(QListWidgetItem* item) {
    if (!item) return;
    const std::string id = item->data(Qt::UserRole).toString().toStdString();
    const auto it = std::find_if(settings_.registrations.begin(), settings_.registrations.end(),
                                 [&](const Registration& r) { return r.id == id; });
    if (it == settings_.registrations.end()) return;
    settings_.activeRegistrationIndex = static_cast<int>(it - settings_.registrations.begin());
    applyRegistrationViewPolicy();
    const int listIdx = playlistCombo_->currentIndex();
    const int row = playlistItems_->row(item);
    if (listIdx >= 0 && listIdx < static_cast<int>(settings_.playlists.size()) && row >= 0)
        settings_.playlists[static_cast<std::size_t>(listIdx)].currentIndex = row;
    updatingUi_ = true;
    refreshRegistrationCombo();
    refreshSceneButtons();
    refreshTracks();
    refreshScore();
    refreshPlaylists();
    updatingUi_ = false;
    applySceneToEngine();
    scheduleSave();
}

void MainWindow::onTracksChanged(const std::array<TrackSettings, kTracks>& tracks) {
    Registration* r = currentRegistration();
    if (!r || updatingUi_) return;
    r->scenes[clampInt(settings_.activeScene, 1, kScenes) - 1].tracks = tracks;
    applySceneToEngine();
    scheduleSave();
}

void MainWindow::onGlobalFxChanged(const GlobalFx& fx) {
    Registration* r = currentRegistration();
    if (!r || updatingUi_) return;
    r->scenes[clampInt(settings_.activeScene, 1, kScenes) - 1].global = fx;
    applySceneToEngine();
    scheduleSave();
}

void MainWindow::onBindingsChanged(const std::vector<MidiBinding>& bindings) {
    if (updatingUi_) return;
    settings_.bindings = bindings;
    checkConflicts(bindings);
    applySceneToEngine();
    scheduleSave();
}

void MainWindow::onPageChanged(int page) {
    Registration* r = currentRegistration();
    if (!r || updatingUi_) return;
    r->currentPage = page;
    scheduleSave();
}

void MainWindow::checkConflicts(const std::vector<MidiBinding>& bindings) {
    for (std::size_t i = 0; i < bindings.size(); ++i) {
        for (std::size_t j = i + 1; j < bindings.size(); ++j) {
            const auto& a = bindings[i];
            const auto& b = bindings[j];
            if (a.triggerType == b.triggerType && a.value == b.value && a.channel == b.channel &&
                a.action != b.action) {
                controlsPane_->showConflictWarning(
                    QStringLiteral("Attenzione: la regola %1 e la %2 usano lo stesso controllo")
                        .arg(i + 1).arg(j + 1));
                return;
            }
        }
    }
    controlsPane_->showConflictWarning(QString());
}

void MainWindow::moveRegistration(int delta) {
    int next = settings_.activeRegistrationIndex + delta;
    const int count = static_cast<int>(settings_.registrations.size());
    if (count == 0) return;
    next = (next + count) % count;
    settings_.activeRegistrationIndex = next;
    applyRegistrationViewPolicy();
    updatingUi_ = true;
    refreshRegistrationCombo();
    refreshSceneButtons();
    refreshTracks();
    refreshScore();
    refreshPlaylists();
    updatingUi_ = false;
    applySceneToEngine();
    scheduleSave();
}

void MainWindow::movePlaylist(int delta) {
    const int count = static_cast<int>(settings_.playlists.size());
    if (count == 0) return;
    const int idx = clampInt(playlistCombo_->currentIndex(), 0, count - 1);
    const auto& p = settings_.playlists[static_cast<std::size_t>(idx)];
    if (p.items.empty()) return;
    int next = p.currentIndex + delta;
    if (next < 0) next = settings_.ui.playlistWrap ? static_cast<int>(p.items.size()) - 1 : 0;
    if (next >= static_cast<int>(p.items.size())) next = settings_.ui.playlistWrap ? 0 : static_cast<int>(p.items.size()) - 1;
    settings_.playlists[static_cast<std::size_t>(idx)].currentIndex = next;
    const std::string id = p.items[static_cast<std::size_t>(next)];
    const auto it = std::find_if(settings_.registrations.begin(), settings_.registrations.end(),
                                 [&](const Registration& r) { return r.id == id; });
    if (it == settings_.registrations.end()) return;
    settings_.activeRegistrationIndex = static_cast<int>(it - settings_.registrations.begin());
    updatingUi_ = true;
    refreshRegistrationCombo();
    refreshSceneButtons();
    refreshTracks();
    refreshScore();
    refreshPlaylists();
    updatingUi_ = false;
    applySceneToEngine();
    scheduleSave();
}

void MainWindow::movePlaylistItem(int delta) {
    const int listIdx = playlistCombo_->currentIndex();
    if (listIdx < 0 || listIdx >= static_cast<int>(settings_.playlists.size())) return;
    const int row = playlistItems_->currentRow();
    if (row < 0) return;
    auto& p = settings_.playlists[static_cast<std::size_t>(listIdx)];
    const int next = row + delta;
    if (next < 0 || next >= static_cast<int>(p.items.size())) return;

    std::swap(p.items[static_cast<std::size_t>(row)], p.items[static_cast<std::size_t>(next)]);
    const int activeId = settings_.activeRegistrationIndex;
    bool foundActive = false;
    if (activeId >= 0 && activeId < static_cast<int>(settings_.registrations.size())) {
        const auto& id = settings_.registrations[static_cast<std::size_t>(activeId)].id;
        const auto it = std::find(p.items.begin(), p.items.end(), id);
        if (it != p.items.end()) {
            p.currentIndex = static_cast<int>(it - p.items.begin());
            foundActive = true;
        }
    }
    if (!foundActive) p.currentIndex = next;
    p.currentIndex = clampInt(p.currentIndex, 0, static_cast<int>(p.items.size()) - 1);
    refreshPlaylists();
    playlistItems_->setCurrentRow(next);
    updatePlaylistButtons();
    scheduleSave();
}

void MainWindow::onMovePlaylistItemUp() {
    movePlaylistItem(-1);
}

void MainWindow::onMovePlaylistItemDown() {
    movePlaylistItem(1);
}

void MainWindow::onPlaylistSelectionChanged() {
    updatePlaylistButtons();
}

void MainWindow::embedScore(bool detached) {
    if (updatingDetach_) return;
    updatingDetach_ = true;
    if (detached) {
        if (!scoreDialog_) {
            scoreDialog_ = new QDialog(this, Qt::Window);
            scoreDialog_->setWindowTitle(QStringLiteral("Spartito"));
            scoreDialog_->resize(800, 900);
            auto* layout = new QVBoxLayout(scoreDialog_);
            layout->setContentsMargins(0, 0, 0, 0);
            connect(scoreDialog_, &QDialog::rejected, this, [this]() {
                settings_.ui.scoreDetached = false;
                settings_.ui.scoreFullscreen = false;
                embedScore(false);
                refreshSettings();
                scheduleSave();
            });
        }
        scoreHolder_->layout()->removeWidget(scorePane_);
        scoreDialog_->layout()->addWidget(scorePane_);
        scorePane_->setParent(scoreDialog_);
        scoreDialog_->show();
    } else {
        if (scoreDialog_) {
            scoreDialog_->layout()->removeWidget(scorePane_);
            scoreHolder_->layout()->addWidget(scorePane_);
            scorePane_->setParent(scoreHolder_);
            scoreDialog_->hide();
            scoreDialog_->deleteLater();
            scoreDialog_ = nullptr;
        }
    }
    updatingDetach_ = false;
}

void MainWindow::setFullscreen(bool enabled) {
    if (settings_.ui.scoreDetached && scoreDialog_) {
        if (enabled) scoreDialog_->showFullScreen();
        else scoreDialog_->showNormal();
        return;
    }
    if (enabled) {
        if (!fullscreenDialog_) {
            fullscreenDialog_ = new QDialog(this, Qt::Window);
            fullscreenDialog_->setWindowTitle(QStringLiteral("Spartito — schermo intero"));
            auto* layout = new QVBoxLayout(fullscreenDialog_);
            layout->setContentsMargins(0, 0, 0, 0);
            connect(fullscreenDialog_, &QDialog::rejected, this, [this]() {
                settings_.ui.scoreFullscreen = false;
                setFullscreen(false);
                refreshSettings();
                scheduleSave();
            });
        }
        scoreHolder_->layout()->removeWidget(scorePane_);
        fullscreenDialog_->layout()->addWidget(scorePane_);
        scorePane_->setParent(fullscreenDialog_);
        fullscreenDialog_->showFullScreen();
        scorePane_->setFitWidth(true);
    } else if (fullscreenDialog_) {
        fullscreenDialog_->layout()->removeWidget(scorePane_);
        scoreHolder_->layout()->addWidget(scorePane_);
        scorePane_->setParent(scoreHolder_);
        fullscreenDialog_->hide();
        fullscreenDialog_->deleteLater();
        fullscreenDialog_ = nullptr;
    }
}

void MainWindow::onNewRegistration() {
    Registration r;
    r.id = makeUuid();
    r.name = QStringLiteral("Nuovo brano %1").arg(settings_.registrations.size() + 1).toStdString();
    for (int i = 0; i < kScenes; ++i) r.scenes[i].index = i + 1;
    settings_.registrations.push_back(r);
    settings_.activeRegistrationIndex = static_cast<int>(settings_.registrations.size()) - 1;
    settings_.activeScene = 1;
    refreshAll();
    applySceneToEngine();
    scheduleSave();
}

void MainWindow::onOpenKaraokeFile() {
    const int index = tabs_->indexOf(karaokePane_);
    if (index >= 0) tabs_->setCurrentIndex(index);
    karaokePane_->openFile();
}

QString MainWindow::selectedMidiFilePath() const {
    if (!fileTree_ || !fsModel_) return QString();
    const QModelIndex index = fileTree_->currentIndex();
    if (!index.isValid()) return QString();
    if (fsModel_->isDir(index)) return QString();
    const QString path = fsModel_->filePath(index);
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != QStringLiteral("mid") && suffix != QStringLiteral("midi") &&
        suffix != QStringLiteral("smf") && suffix != QStringLiteral("kar"))
        return QString();
    return path;
}

void MainWindow::onFileTreeDoubleClicked(const QModelIndex& index) {
    if (!fsModel_ || fsModel_->isDir(index)) return;
    const QString path = fsModel_->filePath(index);
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != QStringLiteral("mid") && suffix != QStringLiteral("midi") &&
        suffix != QStringLiteral("smf") && suffix != QStringLiteral("kar"))
        return;
    QString error;
    const int tab = tabs_->indexOf(karaokePane_);
    if (tab >= 0) tabs_->setCurrentIndex(tab);
    if (!karaokePane_->loadFile(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("Lettore Karaoke"),
                             error.isEmpty() ? QStringLiteral("Impossibile aprire il file MIDI/Karaoke")
                                             : error);
    }
}

void MainWindow::onOpenSelectedFileInKaraoke() {
    const QString path = selectedMidiFilePath();
    if (path.isEmpty()) {
        statusLabel_->setText(QStringLiteral("Seleziona un file MIDI/KAR nel browser file"));
        statusLabel_->setVisible(true);
        return;
    }
    QString error;
    const int tab = tabs_->indexOf(karaokePane_);
    if (tab >= 0) tabs_->setCurrentIndex(tab);
    if (!karaokePane_->loadFile(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("Lettore Karaoke"),
                             error.isEmpty() ? QStringLiteral("Impossibile aprire il file MIDI/Karaoke")
                                             : error);
    }
}

void MainWindow::onImportSelectedMidiFile() {
    const QString path = selectedMidiFilePath();
    if (path.isEmpty()) {
        statusLabel_->setText(QStringLiteral("Seleziona un file MIDI/KAR nel browser file"));
        statusLabel_->setVisible(true);
        return;
    }
    importMidiFilePath(path);
}

void MainWindow::importMidiFilePath(const QString& path) {
    bool ok = false;
    const int maxScenes = QInputDialog::getInt(
        this, QStringLiteral("Crea brano da midi file"),
        QStringLiteral("Numero massimo di scene da generare (1-%1):").arg(kScenes),
        8, 1, kScenes, 1, &ok);
    if (!ok) return;

    Registration reg;
    std::string error;
    if (!createRegistrationFromMidi(path.toStdString(), maxScenes, &reg, &error)) {
        QMessageBox::warning(this, QStringLiteral("Crea brano da midi file"),
                             QString::fromStdString(error));
        return;
    }

    settings_.registrations.push_back(reg);
    settings_.activeRegistrationIndex = static_cast<int>(settings_.registrations.size()) - 1;
    settings_.activeScene = 1;
    refreshAll();
    applySceneToEngine();
    scheduleSave();

    QMessageBox::information(
        this, QStringLiteral("Crea brano da midi file"),
        QStringLiteral("Nuovo brano creato: %1\nScene generate: %2\nSpartito TXT: %3")
            .arg(QString::fromStdString(reg.name))
            .arg(reg.score ? QString::number(static_cast<int>(std::count_if(
                                 reg.scenes.begin(), reg.scenes.end(),
                                 [](const Scene& s) {
                                     return !s.name.empty() &&
                                            s.name.find("(non usata)") == std::string::npos;
                                 })))
                           : QStringLiteral("0"))
            .arg(reg.score ? QString::fromStdString(reg.score->path) : QStringLiteral("—")));
}

void MainWindow::onNewRegistrationFromMidi() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Crea brano da midi file"), QString(),
        QStringLiteral("File MIDI/Karaoke (*.mid *.midi *.smf *.kar);;Tutti i file (*.*)"));
    if (path.isEmpty()) return;
    importMidiFilePath(path);
}

void MainWindow::onDuplicateRegistration() {
    const Registration* source = currentRegistration();
    if (!source) return;
    Registration copy = *source;
    copy.id = makeUuid();
    copy.name += " (copia)";
    settings_.registrations.push_back(copy);
    settings_.activeRegistrationIndex = static_cast<int>(settings_.registrations.size()) - 1;
    refreshAll();
    scheduleSave();
}

void MainWindow::onRenameRegistration() {
    Registration* r = currentRegistration();
    if (!r) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("Rinomina brano"),
                                               QStringLiteral("Nome:"), QLineEdit::Normal,
                                               QString::fromStdString(r->name), &ok);
    if (!ok || name.isEmpty()) return;
    r->name = name.toStdString();
    refreshRegistrationCombo();
    refreshPlaylists();
    scheduleSave();
}

void MainWindow::onDeleteRegistration() {
    if (settings_.registrations.size() <= 1) {
        QMessageBox::information(this, QStringLiteral("Brani"), QStringLiteral("Deve restare almeno un brano."));
        return;
    }
    const int idx = settings_.activeRegistrationIndex;
    if (QMessageBox::question(this, QStringLiteral("Elimina brano"), QStringLiteral("Eliminare il brano corrente?"),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    const std::string id = settings_.registrations[static_cast<std::size_t>(idx)].id;
    settings_.registrations.erase(settings_.registrations.begin() + idx);
    for (auto& p : settings_.playlists)
        p.items.erase(std::remove(p.items.begin(), p.items.end(), id), p.items.end());
    settings_.activeRegistrationIndex = clampInt(idx, 0, static_cast<int>(settings_.registrations.size()) - 1);
    refreshAll();
    applySceneToEngine();
    scheduleSave();
}

void MainWindow::onAssignScore() {
    Registration* r = currentRegistration();
    if (!r) return;
    QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Seleziona spartito"), QString(),
        QStringLiteral("Spartiti (*.pdf *.txt *.jpg *.jpeg *.png);;Tutti i file (*.*)"));
    if (path.isEmpty() || !QFile::exists(path)) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("Spartito"), QStringLiteral("File non leggibile"));
        return;
    }
    const QByteArray data = f.readAll();
    f.close();
    ScoreRef score;
    score.path = path.toStdString();
    score.kind = scoreKindFor(path).toStdString();
    score.scoreId = r->score ? r->score->scoreId : makeUuid();
    score.linesPerPage = settings_.ui.linesPerPage;
    score.charsPerLine = settings_.ui.charsPerLine;
    score.sha256 = sha256Hex(reinterpret_cast<const std::uint8_t*>(data.constData()),
                             static_cast<std::size_t>(data.size()));
    r->score = score;
    r->currentPage = 1;
    refreshScore();
    scheduleSave();
}

void MainWindow::onRemoveScore() {
    Registration* r = currentRegistration();
    if (!r || !r->score) return;
    r->score.reset();
    r->currentPage = 1;
    refreshScore();
    scheduleSave();
}

void MainWindow::onAddPlaylist() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("Nuova playlist"), QStringLiteral("Nome:"),
                                               QLineEdit::Normal, QStringLiteral("Nuova playlist"), &ok);
    if (!ok || name.isEmpty()) return;
    Playlist p;
    p.id = makeUuid();
    p.name = name.toStdString();
    p.wrap = settings_.ui.playlistWrap;
    settings_.playlists.push_back(p);
    refreshPlaylists();
    scheduleSave();
}

void MainWindow::onRemovePlaylist() {
    if (settings_.playlists.size() <= 1) {
        QMessageBox::information(this, QStringLiteral("Playlist"), QStringLiteral("Deve restare almeno una playlist."));
        return;
    }
    const int idx = playlistCombo_->currentIndex();
    if (idx < 0) return;
    settings_.playlists.erase(settings_.playlists.begin() + idx);
    refreshPlaylists();
    scheduleSave();
}

void MainWindow::onAddToPlaylist() {
    const int idx = playlistCombo_->currentIndex();
    Registration* r = currentRegistration();
    if (idx < 0 || !r) return;
    auto& p = settings_.playlists[static_cast<std::size_t>(idx)];
    if (std::find(p.items.begin(), p.items.end(), r->id) != p.items.end()) return;
    p.items.push_back(r->id);
    refreshPlaylists();
    scheduleSave();
}

void MainWindow::onRemoveFromPlaylist() {
    const int idx = playlistCombo_->currentIndex();
    QListWidgetItem* item = playlistItems_->currentItem();
    if (idx < 0 || !item) return;
    auto& p = settings_.playlists[static_cast<std::size_t>(idx)];
    const int row = playlistItems_->row(item);
    if (row >= 0 && row < static_cast<int>(p.items.size())) p.items.erase(p.items.begin() + row);
    p.currentIndex = std::max(0, std::min(p.currentIndex, static_cast<int>(p.items.size()) - 1));
    refreshPlaylists();
    scheduleSave();
}

void MainWindow::onImport() {
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Importa .scenepack"), QString(),
                                                      QStringLiteral("Scene pack (*.scenepack);;Tutti i file (*.*)"));
    if (path.isEmpty()) return;
    PackPreview preview;
    std::string error;
    if (!inspectPack(path.toStdString(), &preview, &error)) {
        QMessageBox::critical(this, QStringLiteral("Importazione"),
                              QStringLiteral("Archivio non valido: ") + QString::fromStdString(error));
        return;
    }
    QMessageBox ask(this);
    ask.setWindowTitle(QStringLiteral("Anteprima .scenepack"));
    ask.setText(QStringLiteral("Brani: %1\nPlaylist: %2\nSpartiti: %3\nSoundFont: %4\nDimensione: %5 KB")
                    .arg(preview.registrations).arg(preview.playlists).arg(preview.scores)
                    .arg(preview.soundFonts).arg(preview.bytes / 1024));
    if (!preview.warnings.empty()) ask.setDetailedText(QString::fromStdString(
        [&]() { std::string s; for (const auto& w : preview.warnings) s += w + "\n"; return s; }()));
    auto* merge = ask.addButton(QStringLiteral("Unisci"), QMessageBox::AcceptRole);
    auto* replace = ask.addButton(QStringLiteral("Sostituisci tutto"), QMessageBox::DestructiveRole);
    ask.addButton(QMessageBox::Cancel);
    ask.exec();
    if (ask.clickedButton() == ask.button(QMessageBox::Cancel)) return;
    const ImportMode mode = (ask.clickedButton() == replace) ? ImportMode::Replace : ImportMode::Merge;
    (void)merge;
    ConflictPolicy policy = ConflictPolicy::CreateCopy;
    if (mode == ImportMode::Merge) {
        QMessageBox conflict(this);
        conflict.setWindowTitle(QStringLiteral("Brani con lo stesso ID"));
        conflict.setText(QStringLiteral("Come gestire i conflitti?"));
        auto* copy = conflict.addButton(QStringLiteral("Crea copia"), QMessageBox::AcceptRole);
        auto* overwrite = conflict.addButton(QStringLiteral("Sostituisci"), QMessageBox::DestructiveRole);
        auto* keep = conflict.addButton(QStringLiteral("Mantieni esistente"), QMessageBox::ActionRole);
        conflict.exec();
        if (conflict.clickedButton() == overwrite) policy = ConflictPolicy::Replace;
        else if (conflict.clickedButton() == keep) policy = ConflictPolicy::KeepExisting;
        else if (conflict.clickedButton() != copy) return;
    }
    std::vector<std::string> warnings;
    if (!importPack(path.toStdString(), settings_, mode, policy, &warnings, &error)) {
        QMessageBox::critical(this, QStringLiteral("Importazione"), QString::fromStdString(error));
        return;
    }
    normalizeSettings(settings_);
    settings_.activeRegistrationIndex = clampInt(settings_.activeRegistrationIndex, 0,
                                                 static_cast<int>(settings_.registrations.size()) - 1);
    refreshAll();
    applySceneToEngine();
    if (!warnings.empty()) {
        QString text;
        for (const auto& w : warnings) text += QString::fromStdString(w) + "\n";
        QMessageBox::warning(this, QStringLiteral("Importazione completata con avvisi"), text);
    }
}

void MainWindow::onExport() {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Esporta .scenepack"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* all = new QRadioButton(QStringLiteral("Tutti i brani e le playlist"), &dialog);
    auto* selection = new QRadioButton(QStringLiteral("Solo brano corrente"), &dialog);
    all->setChecked(true);
    auto* scores = new QCheckBox(QStringLiteral("Incorpora spartiti"), &dialog);
    scores->setChecked(true);
    auto* fonts = new QCheckBox(QStringLiteral("Incorpora SoundFont (file grandi)"), &dialog);
    layout->addWidget(all);
    layout->addWidget(selection);
    layout->addWidget(scores);
    layout->addWidget(fonts);
    auto* buttons = new QHBoxLayout();
    auto* ok = new QPushButton(QStringLiteral("Esporta..."), &dialog);
    auto* cancel = new QPushButton(QStringLiteral("Annulla"), &dialog);
    buttons->addWidget(ok);
    buttons->addWidget(cancel);
    connect(ok, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    layout->addLayout(buttons);
    if (dialog.exec() != QDialog::Accepted) return;

    ExportOptions options;
    options.all = all->isChecked();
    const Registration* r = currentRegistration();
    if (!options.all && r) options.registrationIds.insert(r->id);
    options.includeScores = scores->isChecked();
    options.includeSoundFonts = fonts->isChecked();
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Salva .scenepack"),
                                                      QStringLiteral("set.scenepack"),
                                                      QStringLiteral("Scene pack (*.scenepack)"));
    if (path.isEmpty()) return;
    std::vector<std::string> warnings;
    std::string error;
    if (!exportPack(path.toStdString(), settings_, options, &warnings, &error)) {
        QMessageBox::critical(this, QStringLiteral("Esportazione"), QString::fromStdString(error));
        return;
    }
    QString text = QStringLiteral("Esportato: %1").arg(path);
    for (const auto& w : warnings) text += QStringLiteral("\n- ") + QString::fromStdString(w);
    QMessageBox::information(this, QStringLiteral("Esportazione"), text);
}

void MainWindow::onAudioApply() {
    const AppSettings changed = settingsPane_->settings();
    settings_.audio = changed.audio;
    std::string error;
    if (!engine_.openAudio(settings_.audio.deviceId,
                           settings_.audio.sampleRate, settings_.audio.bufferFrames, &error)) {
        settingsPane_->setStatus(QString::fromStdString(error), true);
        QMessageBox::warning(this, QStringLiteral("Audio"), QString::fromStdString(error));
        return;
    }
    settingsPane_->setStatus(QStringLiteral("Audio attivo: %1 / %2 Hz / %3 frame / %4 voci")
                                 .arg(QString::fromStdString(settings_.audio.deviceId))
                                 .arg(settings_.audio.sampleRate).arg(settings_.audio.bufferFrames)
                                  .arg(settings_.audio.maxPolyphony), false);
    scheduleSave();
}

void MainWindow::onPolyphonyChanged(int voices) {
    if (updatingUi_ || settings_.audio.maxPolyphony == voices) return;
    settings_.audio.maxPolyphony = voices;
    if (!engine_.setPolyphony(voices)) {
        settingsPane_->setStatus(QString::fromStdString(engine_.lastError()), true);
        return;
    }
    settingsPane_->setStatus(QStringLiteral("Polifonia massima: %1 voci").arg(voices), false);
    scheduleSave();
}

void MainWindow::onGlobalTransposeChanged(int semitones) {
    if (updatingUi_) return;
    const int clamped = clampInt(semitones, -kMaxTranspose, kMaxTranspose);
    if (settings_.globalTranspose == clamped) return;
    settings_.globalTranspose = clamped;
    applySceneToEngine();
    settingsPane_->setStatus(QStringLiteral("Traspose globale: %1 semitoni").arg(clamped), false);
    scheduleSave();
}

void MainWindow::onMidiApply() {
    settings_.midiInputs = settingsPane_->settings().midiInputs;
    std::string error;
    if (!engine_.openMidiInputs(settings_.midiInputs, &error)) {
        settingsPane_->setStatus(QString::fromStdString(error), true);
        QMessageBox::warning(this, QStringLiteral("MIDI"), QString::fromStdString(error));
        return;
    }
    QString label;
    if (settings_.midiInputs.empty()) label = QStringLiteral("tutte le porte disponibili");
    else {
        QStringList names;
        for (const auto& name : settings_.midiInputs) names.append(QString::fromStdString(name));
        label = names.join(QStringLiteral(", "));
    }
    settingsPane_->setStatus(QStringLiteral("MIDI collegato: %1").arg(label), false);
    scheduleSave();
}

void MainWindow::onAddSoundFont() {
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("SoundFont GM"),
                                                      QString(), QStringLiteral("SoundFont (*.sf2 *.sf3)"));
    if (path.isEmpty()) return;
    SoundFontRef f;
    f.id = makeUuid();
    f.path = path.toStdString();
    f.displayName = QFileInfo(path).completeBaseName().toStdString();
    f.valid = true;
    settings_.soundFonts.push_back(f);
    settings_.activeSoundFontId = f.id;
    std::string error;
    if (!engine_.setSoundFontLibrary(settings_.soundFonts, settings_.activeSoundFontId, &error)) {
        settingsPane_->setStatus(QString::fromStdString(error), true);
        QMessageBox::warning(this, QStringLiteral("SoundFont"), QString::fromStdString(error));
    } else {
        settingsPane_->setStatus(QStringLiteral("SoundFont caricato: ") + path, false);
    }
    refreshSettings();
    refreshTracks();
    scheduleSave();
}

void MainWindow::onRemoveSoundFont(const QString& id) {
    if (id.startsWith(QStringLiteral("builtin-"))) {
        QMessageBox::information(this, QStringLiteral("SoundFont"),
                                 QStringLiteral("I SoundFont inclusi non possono essere rimossi: "
                                                "puoi solo selezionarne un altro."));
        return;
    }
    const std::string target = id.toStdString();
    settings_.soundFonts.erase(
        std::remove_if(settings_.soundFonts.begin(), settings_.soundFonts.end(),
                       [&](const SoundFontRef& f) { return f.id == target; }),
        settings_.soundFonts.end());
    if (settings_.activeSoundFontId == target) {
        settings_.activeSoundFontId = "builtin-fluid3-sf3";
        std::string error;
        if (!engine_.setSoundFontLibrary(settings_.soundFonts, settings_.activeSoundFontId, &error))
            settingsPane_->setStatus(QString::fromUtf8(error.c_str()), true);
    } else {
        engine_.setSoundFontLibrary(settings_.soundFonts, settings_.activeSoundFontId, nullptr);
    }
    applySceneToEngine();
    refreshSettings();
    refreshTracks();
    scheduleSave();
}

void MainWindow::onOptionsChanged() {
    if (updatingUi_) return;
    const AppSettings changed = settingsPane_->settings();
    settings_.ui = changed.ui;
    if (!changed.activeSoundFontId.empty() &&
        changed.activeSoundFontId != settings_.activeSoundFontId) {
        settings_.activeSoundFontId = changed.activeSoundFontId;
        std::string error;
        if (!engine_.setSoundFontLibrary(settings_.soundFonts, settings_.activeSoundFontId,
                                         &error)) {
            settingsPane_->setStatus(QString::fromUtf8(error.c_str()), true);
        } else {
            const auto it = std::find_if(
                settings_.soundFonts.begin(), settings_.soundFonts.end(),
                [&](const SoundFontRef& f) { return f.id == settings_.activeSoundFontId; });
            const QString name = it == settings_.soundFonts.end()
                                     ? QString::fromStdString(settings_.activeSoundFontId)
                                     : QString::fromStdString(it->displayName);
            settingsPane_->setStatus(QStringLiteral("SoundFont attivo: ") + name, false);
        }
    }
    refreshScore();
    refreshTracks();
    onScoreDetachToggled(settings_.ui.scoreDetached);
    onScoreFullscreenToggled(settings_.ui.scoreFullscreen);
    scheduleSave();
}

void MainWindow::onRestoreBindings() {
    if (QMessageBox::question(this, QStringLiteral("Controlli"),
                              QStringLiteral("Ripristinare la mappa di controlli predefinita?"),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    settings_.bindings = defaultSettings().bindings;
    updatingUi_ = true;
    refreshControls();
    updatingUi_ = false;
    applySceneToEngine();
    scheduleSave();
}

void MainWindow::onScoreDetachToggled(bool checked) {
    if (settings_.ui.scoreDetached == checked && scoreDialog_) return;
    settings_.ui.scoreDetached = checked;
    embedScore(checked);
    refreshSettings();
    scheduleSave();
}

void MainWindow::onScoreFullscreenToggled(bool checked) {
    if (settings_.ui.scoreFullscreen == checked && fullscreenDialog_) return;
    settings_.ui.scoreFullscreen = checked;
    setFullscreen(checked);
    refreshSettings();
    scheduleSave();
}

void MainWindow::onLearnRequested(int row) {
    if (row < 0) return;
    learning_ = true;
    learnRow_ = row;
    statusLabel_->setText(QStringLiteral("In attesa di un messaggio MIDI o di un tasto..."));
    statusLabel_->setVisible(true);
}

}  // namespace sint
