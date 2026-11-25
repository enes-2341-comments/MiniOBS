#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QWidget>
#include <QDialog>
#include <QVector>
#include <QString>
#include <QRectF>
#include <QColor>
#include <QFont>
#include <QPixmap>
#include <QImage>
#include <QTimer>
#include <QElapsedTimer>
#include <QProcess>
#include <QDateTime>

class QListWidget;
class QPushButton;
class QComboBox;
class QSpinBox;
class QDoubleSpinBox;
class QSlider;
class QLabel;
class QCheckBox;
class QLineEdit;
class QPlainTextEdit;
class QSplitter;
class QDockWidget;
class QVBoxLayout;
class QStackedWidget;

// ============================================================================
// VERİ MODELLERİ
// ============================================================================

enum class SourceType {
    DisplayCapture,
    TextOverlay,
    ImageSource,
    ColorSource,
    ClockOverlay,
    TestCamera
};

enum class TransitionType {
    Cut,
    Fade,
    SlideLeft
};

struct SourceItem {
    QString id;
    QString name;
    SourceType type = SourceType::ColorSource;
    QRectF rect = QRectF(100, 100, 640, 360);
    double opacity = 1.0;        // 0.0 - 1.0
    double rotation = 0.0;       // derece
    double brightness = 0.0;     // -1.0 - +1.0
    bool visible = true;
    bool locked = false;

    // Ekran yakalama
    int screenIndex = 0;

    // Metin ve Saat
    QString textContent = "MiniOBS Canlı Yayın";
    QFont font = QFont("Arial", 42, QFont::Bold);
    QColor color = QColor(255, 255, 255);
    QColor bgColor = QColor(0, 0, 0, 140);
    QString clockFormat = "HH:mm:ss | dd.MM.yyyy";

    // Görsel
    QString imagePath;
    QPixmap cachedPixmap;
};

struct Scene {
    QString name;
    QVector<SourceItem> sources; // index 0 = en üst katman (OBS mantığı)
};

struct AudioChannel {
    QString name;
    int volume = 85;             // 0 - 100
    bool muted = false;
    bool noiseSuppression = true;
    bool noiseGate = false;
    double levelL = 0.0;         // 0.0 - 1.0
    double levelR = 0.0;
    double peakL = 0.0;
    double peakR = 0.0;
};

struct AppSettings {
    int canvasWidth = 1920;
    int canvasHeight = 1080;
    int fps = 30;

    QString recordingPath;
    QString recordingFormat = "mp4";
    QString videoBitrate = "4500k";
    QString encoder = "libx264";

    QString streamService = "Twitch";
    QString rtmpUrl = "rtmp://live.twitch.tv/app/";
    QString streamKey;

    bool showGrid = false;
    bool snapToEdges = true;
    bool confirmOnExit = true;
};

// ============================================================================
// CANLI KOMPOZİTÖR VE ETKİLEŞİMLİ TUVAL BİLEŞENİ
// ============================================================================

class CanvasWidget : public QWidget {
    Q_OBJECT
public:
    explicit CanvasWidget(bool interactive, QWidget *parent = nullptr);

    void setCanvasSize(int w, int h);
    void setScene(Scene *scene);
    void setScreenFrames(const QVector<QPixmap> &frames);
    void setSelectedIndex(int index);
    int selectedIndex() const { return m_selectedIndex; }

    void setShowGrid(bool show);
    void setSnapToEdges(bool snap);
    void setBadge(const QString &text, const QColor &color);

    void startTransition(const QImage &fromFrame, TransitionType type, int durationMs);

    static QImage renderSceneToImage(const Scene &scene,
                                     int canvasW,
                                     int canvasH,
                                     const QVector<QPixmap> &screenFrames);

signals:
    void sourceSelected(int index);
    void sourceModified();
    void propertiesRequested(int index);
    void contextActionRequested(const QString &action, int index);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    enum HandlePos {
        None = 0,
        Move,
        TopLeft, Top, TopRight,
        Right, BottomRight, Bottom, BottomLeft, Left
    };

    QRectF viewportRect() const;
    QPointF widgetToCanvas(const QPoint &pt) const;
    QPointF canvasToWidget(const QPointF &pt) const;
    QRectF canvasToWidgetRect(const QRectF &r) const;
    HandlePos hitTestHandle(const QPoint &widgetPt, const QRectF &sourceCanvasRect) const;
    int hitTestSource(const QPointF &canvasPt) const;

    bool m_interactive = true;
    int m_canvasW = 1920;
    int m_canvasH = 1080;
    Scene *m_scene = nullptr;
    QVector<QPixmap> m_screenFrames;
    int m_selectedIndex = -1;

    bool m_showGrid = false;
    bool m_snapToEdges = true;
    QString m_badgeText;
    QColor m_badgeColor;

    // Sürükleme / Boyutlandırma durumu
    HandlePos m_activeHandle = None;
    QPointF m_dragStartCanvas;
    QRectF m_dragOrigRect;

    // Geçiş animasyonu durumu
    bool m_inTransition = false;
    QImage m_transitionFrom;
    TransitionType m_transitionType = TransitionType::Fade;
    int m_transitionDuration = 300;
    QElapsedTimer m_transitionTimer;
};

// ============================================================================
// SES METRESİ VE KANAL ŞERİDİ
// ============================================================================

class VuMeterWidget : public QWidget {
    Q_OBJECT
public:
    explicit VuMeterWidget(QWidget *parent = nullptr);
    void setLevels(double left, double right, double peakL, double peakR, bool muted);
    QSize sizeHint() const override { return QSize(220, 26); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    double m_left = 0.0;
    double m_right = 0.0;
    double m_peakL = 0.0;
    double m_peakR = 0.0;
    bool m_muted = false;
};

class AudioChannelStrip : public QWidget {
    Q_OBJECT
public:
    explicit AudioChannelStrip(const AudioChannel &channel, int index, QWidget *parent = nullptr);
    void updateMeter(double left, double right, double peakL, double peakR, bool muted);
    void syncControls(const AudioChannel &channel);

signals:
    void volumeChanged(int index, int volume);
    void muteToggled(int index, bool muted);
    void filterClicked(int index);

private:
    int m_index = 0;
    QLabel *m_nameLabel = nullptr;
    QLabel *m_dbLabel = nullptr;
    VuMeterWidget *m_meter = nullptr;
    QSlider *m_slider = nullptr;
    QPushButton *m_muteBtn = nullptr;
    QPushButton *m_filterBtn = nullptr;
};

// ============================================================================
// KAYNAK ÖZELLİKLERİ DİYALOĞU
// ============================================================================

class SourcePropertiesDialog : public QDialog {
    Q_OBJECT
public:
    explicit SourcePropertiesDialog(SourceItem &item, int canvasW, int canvasH, QWidget *parent = nullptr);
    void applyToItem();

private:
    SourceItem &m_item;
    QLineEdit *m_nameEdit = nullptr;
    QDoubleSpinBox *m_xSpin = nullptr;
    QDoubleSpinBox *m_ySpin = nullptr;
    QDoubleSpinBox *m_wSpin = nullptr;
    QDoubleSpinBox *m_hSpin = nullptr;
    QSlider *m_opacitySlider = nullptr;
    QLabel *m_opacityValLabel = nullptr;
    QDoubleSpinBox *m_rotSpin = nullptr;
    QDoubleSpinBox *m_brightSpin = nullptr;
    QCheckBox *m_lockCheck = nullptr;

    // Türe özel kontroller
    QComboBox *m_screenCombo = nullptr;
    QLineEdit *m_textEdit = nullptr;
    QLineEdit *m_imagePathEdit = nullptr;
    QLineEdit *m_clockFormatEdit = nullptr;
    QPushButton *m_fontBtn = nullptr;
    QPushButton *m_colorBtn = nullptr;
    QPushButton *m_bgColorBtn = nullptr;

    QFont m_chosenFont;
    QColor m_chosenColor;
    QColor m_chosenBgColor;
};

// ============================================================================
// GENEL AYARLAR DİYALOĞU
// ============================================================================

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(AppSettings &settings, QWidget *parent = nullptr);
    void applyToSettings();

private:
    AppSettings &m_settings;
    QListWidget *m_navList = nullptr;
    QStackedWidget *m_pages = nullptr;

    // Genel
    QCheckBox *m_gridCheck = nullptr;
    QCheckBox *m_snapCheck = nullptr;
    QCheckBox *m_exitConfirmCheck = nullptr;

    // Yayın
    QComboBox *m_serviceCombo = nullptr;
    QLineEdit *m_rtmpEdit = nullptr;
    QLineEdit *m_keyEdit = nullptr;

    // Çıkış
    QLineEdit *m_recPathEdit = nullptr;
    QComboBox *m_formatCombo = nullptr;
    QComboBox *m_bitrateCombo = nullptr;
    QComboBox *m_encoderCombo = nullptr;

    // Video
    QComboBox *m_resCombo = nullptr;
    QComboBox *m_fpsCombo = nullptr;
};

// ============================================================================
// ANA PENCERE (SAF MAINWINDOW)
// ============================================================================

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    // Ana döngü
    void onFrameTick();
    void onStatusTimerTick();

    // Sahne yönetimi
    void onSceneSelected(int row);
    void onAddScene();
    void onRemoveScene();
    void onRenameScene();
    void onDuplicateScene();
    void onMoveSceneUp();
    void onMoveSceneDown();

    // Kaynak yönetimi
    void onSourceSelectedFromList(int row);
    void onSourceSelectedFromCanvas(int index);
    void onAddSourcePopup();
    void onRemoveSource();
    void onEditSourceProperties();
    void onToggleSourceVisibility();
    void onToggleSourceLock();
    void onMoveSourceUp();
    void onMoveSourceDown();
    void onCanvasContextAction(const QString &action, int index);

    // Stüdyo & Geçiş
    void onToggleStudioMode(bool checked);
    void onTriggerTransition();

    // Yayın / Kayıt / Kontroller
    void onToggleRecording();
    void onTogglePauseRecording();
    void onToggleStreaming();
    void onToggleVirtualCam();
    void onOpenSettings();

    // Ses
    void onAudioVolumeChanged(int index, int volume);
    void onAudioMuteToggled(int index, bool muted);
    void onAudioFilterClicked(int index);
    void onAddAudioChannel();

    // Dosya & Araçlar
    void onSaveCollection();
    void onLoadCollection();
    void onResetDefaultScenes();
    void onOpenRecordingsFolder();
    void onCheckFfmpeg();
    void onResetLayout();

private:
    void applyObsDarkTheme();
    void setupMenus();
    void setupCentralViewports();
    void setupDocks();
    void setupStatusBar();
    void populateDefaultSetup();

    void refreshSceneList();
    void refreshSourceList();
    void rebuildAudioMixer();
    void bindCanvasesToScenes();
    void addSourceOfType(SourceType type);
    void fitSourceToCanvas(int index);
    void centerSourceOnCanvas(int index);

    void startFfmpegProcess(QProcess *&proc, const QStringList &args, const QString &tag);
    void stopFfmpegProcess(QProcess *&proc, const QString &tag);
    void pipeFrameToProcess(QProcess *proc, const QImage &frame);

    void appendLog(const QString &level, const QString &message);
    void saveJsonToFile(const QString &filePath);
    bool loadJsonFromFile(const QString &filePath);
    QString defaultConfigPath() const;
    QString formatDuration(qint64 seconds) const;

    // Durum verileri
    AppSettings m_settings;
    QVector<Scene> m_scenes;
    QVector<AudioChannel> m_audioChannels;

    int m_previewSceneIdx = 0;
    int m_programSceneIdx = 0;
    int m_selectedSourceIdx = -1;
    bool m_studioMode = false;

    // Kayıt / Yayın / Sanal Kamera
    bool m_isRecording = false;
    bool m_isRecordPaused = false;
    bool m_isStreaming = false;
    bool m_isVirtualCam = false;
    qint64 m_recordSeconds = 0;
    qint64 m_streamSeconds = 0;
    int m_droppedFrames = 0;
    QProcess *m_recordProcess = nullptr;
    QProcess *m_streamProcess = nullptr;

    // Zamanlayıcılar & FPS
    QTimer *m_renderTimer = nullptr;
    QTimer *m_statusTimer = nullptr;
    QElapsedTimer m_fpsClock;
    int m_frameCounter = 0;
    double m_measuredFps = 0.0;
    double m_lastRenderMs = 0.0;

    // Merkezi Tuval UI
    QSplitter *m_viewportSplitter = nullptr;
    CanvasWidget *m_previewCanvas = nullptr;
    QWidget *m_studioCenterPanel = nullptr;
    CanvasWidget *m_programCanvas = nullptr;
    QPushButton *m_studioTransitionBtn = nullptr;

    // Dock Panelleri
    QDockWidget *m_scenesDock = nullptr;
    QDockWidget *m_sourcesDock = nullptr;
    QDockWidget *m_mixerDock = nullptr;
    QDockWidget *m_transitionsDock = nullptr;
    QDockWidget *m_controlsDock = nullptr;
    QDockWidget *m_logDock = nullptr;

    // Panel İçi Bileşenler
    QListWidget *m_scenesList = nullptr;
    QListWidget *m_sourcesList = nullptr;
    QWidget *m_mixerContainer = nullptr;
    QVBoxLayout *m_mixerLayout = nullptr;
    QVector<AudioChannelStrip*> m_mixerStrips;

    QComboBox *m_transitionCombo = nullptr;
    QSpinBox *m_transitionDurationSpin = nullptr;

    QPushButton *m_streamBtn = nullptr;
    QPushButton *m_recordBtn = nullptr;
    QPushButton *m_pauseRecBtn = nullptr;
    QPushButton *m_virtualCamBtn = nullptr;
    QPushButton *m_studioModeBtn = nullptr;
    QPushButton *m_settingsBtn = nullptr;

    QPlainTextEdit *m_logView = nullptr;

    // Durum Çubuğu
    QLabel *m_liveStatusLabel = nullptr;
    QLabel *m_recStatusLabel = nullptr;
    QLabel *m_perfStatusLabel = nullptr;
    QLabel *m_dropStatusLabel = nullptr;
};

#endif // MAINWINDOW_H