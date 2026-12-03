#pragma once

#include <QComboBox>
#include <QDialog>
#include <QFileSystemModel>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QModelIndex>
#include <QPushButton>
#include <QTabWidget>
#include <QTimer>
#include <QTreeView>
#include <QToolBar>
#include <QVector>

#include "../audio/AudioEngine.h"
#include "../core/Types.h"
#include "ControlsPane.h"
#include "KaraokePlayerPane.h"
#include "ScorePane.h"
#include "SettingsPane.h"
#include "TracksPane.h"

namespace sint {

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private slots:
    void onRegistrationCombo(int index);
    void onSceneButton();
    void onPlaylistCombo(int index);
    void onPlaylistItemDoubleClicked(QListWidgetItem* item);
    void onTracksChanged(const std::array<TrackSettings, kTracks>& tracks);
    void onGlobalFxChanged(const GlobalFx& fx);
    void onBindingsChanged(const std::vector<MidiBinding>& bindings);
    void onPageChanged(int page);
    void pollEngine();
    void saveNow();

    void onNewRegistration();
    void onNewRegistrationFromMidi();
    void onDuplicateRegistration();
    void onRenameRegistration();
    void onDeleteRegistration();
    void onAssignScore();
    void onRemoveScore();
    void onAddPlaylist();
    void onRemovePlaylist();
    void onAddToPlaylist();
    void onRemoveFromPlaylist();
    void onMovePlaylistItemUp();
    void onMovePlaylistItemDown();
    void onPlaylistSelectionChanged();
    void onImport();
    void onExport();
    void onAudioApply();
    void onPolyphonyChanged(int voices);
    void onGlobalTransposeChanged(int semitones);
    void onMidiApply();
    void onAddSoundFont();
    void onRemoveSoundFont(const QString& id);
    void onOptionsChanged();
    void onRestoreBindings();
    void onScoreDetachToggled(bool checked);
    void onScoreFullscreenToggled(bool checked);
    void onLearnRequested(int row);
    void onOpenKaraokeFile();
    void onFileTreeDoubleClicked(const QModelIndex& index);
    void onOpenSelectedFileInKaraoke();
    void onImportSelectedMidiFile();

private:
    void buildUi();
    void refreshAll();
    void refreshDeviceLists();
    void refreshRegistrationCombo();
    void refreshPlaylists();
    void updatePlaylistButtons();
    void refreshSceneButtons();
    void refreshScore();
    void refreshTracks();
    void refreshControls();
    void refreshSettings();
    void scheduleSave();
    void applySceneToEngine();
    void applyRegistrationViewPolicy();
    void setActiveScene(int scene, bool fromMidi = false);
    void dispatchAction(int action);
    void moveRegistration(int delta);
    void movePlaylist(int delta);
    void movePlaylistItem(int delta);
    void embedScore(bool detached);
    void setFullscreen(bool enabled);
    void checkConflicts(const std::vector<MidiBinding>& bindings);
    QString selectedMidiFilePath() const;
    void importMidiFilePath(const QString& path);
    Registration* currentRegistration();
    const Registration* currentRegistration() const;

    AudioEngine engine_;
    AppSettings settings_;
    QTimer pollTimer_;
    QTimer saveTimer_;
    bool updatingUi_ = false;
    bool learning_ = false;
    int learnRow_ = -1;

    QComboBox* registrationCombo_ = nullptr;
    QComboBox* playlistCombo_ = nullptr;
    QListWidget* playlistItems_ = nullptr;
    QPushButton* playlistMoveUp_ = nullptr;
    QPushButton* playlistMoveDown_ = nullptr;
    QTreeView* fileTree_ = nullptr;
    QFileSystemModel* fsModel_ = nullptr;
    QTabWidget* tabs_ = nullptr;
    QWidget* scoreHolder_ = nullptr;
    QLabel* sceneLabel_ = nullptr;
    QLabel* statusLabel_ = nullptr;

    ScorePane* scorePane_ = nullptr;
    KaraokePlayerPane* karaokePane_ = nullptr;
    TracksPane* tracksPane_ = nullptr;
    ControlsPane* controlsPane_ = nullptr;
    SettingsPane* settingsPane_ = nullptr;

    QVector<QPushButton*> sceneButtons_;
    QDialog* scoreDialog_ = nullptr;
    QDialog* fullscreenDialog_ = nullptr;
    bool updatingDetach_ = false;
    QString lastError_;
};

}  // namespace sint
