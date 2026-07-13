#include "MainWindow.hpp"

#include "CurveEditorWidget.hpp"
#include "PreviewWidget.hpp"
#include "ScopePanelWidget.hpp"
#include "colorcore/core/Error.hpp"
#include "colorcore/diagnostics/HardwareInfo.hpp"
#include "colorcore/processing/ColorConversion.hpp"
#include "colorcore/processing/Lut.hpp"
#include "colorcore/processing/MultithreadedProcessor.hpp"
#include "colorcore/processing/SimdProcessor.hpp"
#include "colorcore/scopes/ScopeAnalyzer.hpp"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QImage>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <QWidget>
#include <QtGlobal>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

[[nodiscard]] QString toQString(const std::string& value) {
    return QString::fromStdString(value);
}

[[nodiscard]] QString toQString(std::string_view value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

[[nodiscard]] QString formatError(const colorcore::core::Error& error) {
    QString text = toQString(colorcore::core::toString(error.code()));
    text += ": ";
    text += toQString(error.message());
    if (!error.detail().empty()) {
        text += "\n";
        text += toQString(error.detail());
    }
    return text;
}

[[nodiscard]] int checkedImageDimension(std::uint32_t value) {
    const auto maximum = static_cast<std::uint32_t>(std::numeric_limits<int>::max());
    return static_cast<int>(std::min(value, maximum));
}

[[nodiscard]] int checkedImageStride(std::size_t value) {
    const auto maximum = static_cast<std::size_t>(std::numeric_limits<int>::max());
    return static_cast<int>(std::min(value, maximum));
}

[[nodiscard]] std::filesystem::path pathFromQString(const QString& value) {
#if defined(_WIN32)
    return std::filesystem::path(value.toStdWString());
#else
    return std::filesystem::path(value.toStdString());
#endif
}

[[nodiscard]] std::size_t defaultScopeWorkerCount() {
    const unsigned int hardwareThreads = std::thread::hardware_concurrency();
    if (hardwareThreads <= 1U) {
        return 1U;
    }

    return static_cast<std::size_t>(std::min<unsigned int>(hardwareThreads - 1U, 4U));
}

[[nodiscard]] QString scopeScaleText(colorcore::scopes::ScopeScale scale) {
    return scale == colorcore::scopes::ScopeScale::Logarithmic ? QStringLiteral("log") : QStringLiteral("linear");
}

[[nodiscard]] std::chrono::milliseconds refreshInterval(colorcore::scopes::ScopeRefreshMode mode) {
    switch (mode) {
    case colorcore::scopes::ScopeRefreshMode::Fixed10Fps:
        return std::chrono::milliseconds(100);
    case colorcore::scopes::ScopeRefreshMode::Fixed5Fps:
        return std::chrono::milliseconds(200);
    case colorcore::scopes::ScopeRefreshMode::EveryFrame:
    case colorcore::scopes::ScopeRefreshMode::EverySecondFrame:
    case colorcore::scopes::ScopeRefreshMode::EveryFourthFrame:
        return std::chrono::milliseconds(0);
    }

    return std::chrono::milliseconds(0);
}

[[nodiscard]] QString formatDuration(std::chrono::microseconds duration) {
    const double seconds = static_cast<double>(duration.count()) / 1'000'000.0;
    return QStringLiteral("%1 s").arg(seconds, 0, 'f', 2);
}

[[nodiscard]] int playbackTimerIntervalMs(colorcore::media::Rational frameRate) {
    const double fps = colorcore::media::rationalToDouble(frameRate);
    if (!std::isfinite(fps) || fps <= 0.0) {
        return 33;
    }

    return std::clamp(static_cast<int>(std::lround(1'000.0 / fps)), 1, 1'000);
}

[[nodiscard]] colorcore::media::ProxyResolution proxyResolutionFromIndex(int index) noexcept {
    switch (index) {
    case 0:
        return colorcore::media::ProxyResolution::P360;
    case 2:
        return colorcore::media::ProxyResolution::P720;
    case 1:
    default:
        return colorcore::media::ProxyResolution::P540;
    }
}

[[nodiscard]] std::optional<colorcore::media::ImageDimensions>
exportDimensionsFromIndex(int index, colorcore::media::ImageDimensions source) noexcept {
    if (index <= 0) {
        return std::nullopt;
    }
    if (source.width == 0U || source.height == 0U) {
        return std::nullopt;
    }

    std::uint32_t targetHeight = 720U;
    switch (index) {
    case 1:
        targetHeight = 720U;
        break;
    case 2:
        targetHeight = 540U;
        break;
    case 3:
        targetHeight = 360U;
        break;
    default:
        return std::nullopt;
    }

    const double scale = static_cast<double>(targetHeight) / static_cast<double>(source.height);
    auto targetWidth = static_cast<std::uint32_t>(std::max(2.0, std::round(static_cast<double>(source.width) * scale)));
    if ((targetWidth % 2U) != 0U) {
        --targetWidth;
    }
    if ((targetHeight % 2U) != 0U) {
        --targetHeight;
    }

    return colorcore::media::ImageDimensions{std::max<std::uint32_t>(2U, targetWidth),
                                             std::max<std::uint32_t>(2U, targetHeight)};
}

[[nodiscard]] std::optional<colorcore::processing::FrameDimensions>
imageExportDimensionsFromIndex(int index, colorcore::processing::FrameDimensions source) noexcept {
    if (index <= 0 || source.width == 0U || source.height == 0U) {
        return std::nullopt;
    }

    double scale = 1.0;
    switch (index) {
    case 1:
        scale = 0.5;
        break;
    case 2:
        scale = 0.25;
        break;
    default:
        return std::nullopt;
    }

    return colorcore::processing::FrameDimensions{
        std::max<std::uint32_t>(1U, static_cast<std::uint32_t>(std::round(static_cast<double>(source.width) * scale))),
        std::max<std::uint32_t>(1U,
                                static_cast<std::uint32_t>(std::round(static_cast<double>(source.height) * scale)))};
}

[[nodiscard]] std::optional<colorcore::media::Rational> exportFrameRateFromIndex(int index) noexcept {
    switch (index) {
    case 1:
        return colorcore::media::Rational{24, 1};
    case 2:
        return colorcore::media::Rational{30, 1};
    case 3:
        return colorcore::media::Rational{60, 1};
    case 0:
    default:
        return std::nullopt;
    }
}

[[nodiscard]] QString previewSourceText(colorcore::media::PreviewMediaSource source) {
    return source == colorcore::media::PreviewMediaSource::Proxy ? QStringLiteral("Proxy") : QStringLiteral("Original");
}

[[nodiscard]] QString formatBytes(std::uintmax_t bytes) {
    const double mebibytes = static_cast<double>(bytes) / (1024.0 * 1024.0);
    return QStringLiteral("%1 MiB").arg(mebibytes, 0, 'f', 2);
}

[[nodiscard]] QString boolText(bool value) {
    return value ? QStringLiteral("yes") : QStringLiteral("no");
}

[[nodiscard]] int backendIndex(colorcore::processing::ProcessingBackend backend) noexcept {
    switch (backend) {
    case colorcore::processing::ProcessingBackend::Scalar:
        return 0;
    case colorcore::processing::ProcessingBackend::MultithreadedScalar:
        return 1;
    case colorcore::processing::ProcessingBackend::SSE41:
        return 2;
    case colorcore::processing::ProcessingBackend::AVX2:
        return 3;
    case colorcore::processing::ProcessingBackend::Automatic:
        return 4;
    }

    return 4;
}

[[nodiscard]] colorcore::processing::ProcessingBackend backendFromIndex(int index) noexcept {
    switch (index) {
    case 0:
        return colorcore::processing::ProcessingBackend::Scalar;
    case 1:
        return colorcore::processing::ProcessingBackend::MultithreadedScalar;
    case 2:
        return colorcore::processing::ProcessingBackend::SSE41;
    case 3:
        return colorcore::processing::ProcessingBackend::AVX2;
    case 4:
    default:
        return colorcore::processing::ProcessingBackend::Automatic;
    }
}

[[nodiscard]] QString backendText(colorcore::processing::ProcessingBackend backend) {
    switch (backend) {
    case colorcore::processing::ProcessingBackend::Scalar:
        return QStringLiteral("Scalar");
    case colorcore::processing::ProcessingBackend::MultithreadedScalar:
        return QStringLiteral("Multithreaded scalar");
    case colorcore::processing::ProcessingBackend::SSE41:
        return QStringLiteral("SSE4.1");
    case colorcore::processing::ProcessingBackend::AVX2:
        return QStringLiteral("AVX2");
    case colorcore::processing::ProcessingBackend::Automatic:
        return QStringLiteral("Automatic");
    }

    return QStringLiteral("Automatic");
}

[[nodiscard]] QString backendSummary(colorcore::processing::ProcessingBackend requested,
                                     colorcore::diagnostics::CpuFeatures features) {
    const auto selected = colorcore::processing::selectBackend(requested, features);
    if (requested == selected) {
        return backendText(requested);
    }

    return QStringLiteral("%1 (%2)").arg(backendText(requested), backendText(selected));
}

[[nodiscard]] QImage imageFromRgbaBytes(const std::vector<std::uint8_t>& bytes, std::uint32_t widthValue,
                                        std::uint32_t heightValue, std::size_t bytesPerLineValue) {
    const int width = checkedImageDimension(widthValue);
    const int height = checkedImageDimension(heightValue);
    const int bytesPerLine = checkedImageStride(bytesPerLineValue);

    const QImage image(bytes.data(), width, height, bytesPerLine, QImage::Format_RGBA8888);
    return image.copy();
}

void addSliderRow(QFormLayout& layout, QString label, QSlider& slider, QLabel& valueLabel, QPushButton& resetButton) {
    auto* rowWidget = new QWidget();
    auto* rowLayout = new QHBoxLayout(rowWidget);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(6);
    rowLayout->addWidget(&slider, 1);
    rowLayout->addWidget(&valueLabel);
    rowLayout->addWidget(&resetButton);
    layout.addRow(std::move(label), rowWidget);
}

} // namespace

MainWindow::MainWindow(colorcore::diagnostics::Logger& logger, QWidget* parent)
    : QMainWindow(parent), logger_(logger), previewThreadPool_(defaultScopeWorkerCount(), 64U),
      scopeThreadPool_(defaultScopeWorkerCount(), 32U) {
    setWindowTitle(tr("ColorCore"));
    resize(1180, 720);
    previewRefreshTimer_ = new QTimer(this);
    previewRefreshTimer_->setSingleShot(true);
    previewRefreshTimer_->setInterval(120);
    connect(previewRefreshTimer_, &QTimer::timeout, this, [this]() { applyProcessing(); });
    videoFrameTimer_ = new QTimer(this);
    videoFrameTimer_->setInterval(33);
    connect(videoFrameTimer_, &QTimer::timeout, this, [this]() { displayNextVideoFrame(); });
    proxyProgressTimer_ = new QTimer(this);
    proxyProgressTimer_->setInterval(200);
    connect(proxyProgressTimer_, &QTimer::timeout, this, [this]() { pollProxyGeneration(); });
    exportProgressTimer_ = new QTimer(this);
    exportProgressTimer_->setInterval(200);
    connect(exportProgressTimer_, &QTimer::timeout, this, [this]() { pollVideoExport(); });

    createActions();
    createLayout();
    scopeThread_ = std::jthread([this](std::stop_token stopToken) { scopeWorkerLoop(stopToken); });
    statusBar()->showMessage(tr("Ready"));
}

MainWindow::~MainWindow() {
    if (videoFrameTimer_ != nullptr) {
        videoFrameTimer_->stop();
    }
    if (videoSession_) {
        videoSession_->stop();
        videoSession_.reset();
    }
    if (proxyProgressTimer_ != nullptr) {
        proxyProgressTimer_->stop();
    }
    if (proxyJob_) {
        proxyJob_->cancel();
        proxyJob_->wait();
        proxyJob_.reset();
    }
    if (exportProgressTimer_ != nullptr) {
        exportProgressTimer_->stop();
    }
    if (videoExportJob_) {
        videoExportJob_->cancel();
        videoExportJob_->wait();
        videoExportJob_.reset();
    }

    {
        const std::lock_guard lock(scopeMutex_);
        pendingScopeRequest_.reset();
    }

    scopeThread_.request_stop();
    scopeCondition_.notify_all();
    if (scopeThread_.joinable()) {
        scopeThread_.join();
    }
    previewThreadPool_.requestStop();
    scopeThreadPool_.requestStop();
}

void MainWindow::createActions() {
    auto* fileMenu = menuBar()->addMenu(tr("&File"));
    auto* openImageAction = fileMenu->addAction(tr("&Open Image..."));
    openImageAction->setShortcut(QKeySequence::Open);
    connect(openImageAction, &QAction::triggered, this, [this]() { openImage(); });

    auto* openVideoAction = fileMenu->addAction(tr("Open Video..."));
    connect(openVideoAction, &QAction::triggered, this, [this]() { openVideo(); });

    auto* openLutAction = fileMenu->addAction(tr("Open LUT..."));
    connect(openLutAction, &QAction::triggered, this, [this]() { openLut(); });

    saveImageAction_ = fileMenu->addAction(tr("Save Processed Image..."));
    connect(saveImageAction_, &QAction::triggered, this, [this]() { saveProcessedImage(); });

    exportVideoAction_ = fileMenu->addAction(tr("Export Video..."));
    connect(exportVideoAction_, &QAction::triggered, this, [this]() { exportVideo(); });

    cancelExportAction_ = fileMenu->addAction(tr("Cancel Export"));
    connect(cancelExportAction_, &QAction::triggered, this, [this]() { cancelVideoExport(); });

    fileMenu->addSeparator();
    auto* exitAction = fileMenu->addAction(tr("E&xit"));
    connect(exitAction, &QAction::triggered, qApp, &QApplication::quit);

    auto* editMenu = menuBar()->addMenu(tr("&Edit"));
    auto* resetAllAction = editMenu->addAction(tr("Reset All Adjustments"));
    connect(resetAllAction, &QAction::triggered, this, [this]() { resetAllAdjustments(); });

    auto* viewMenu = menuBar()->addMenu(tr("&View"));
    auto* fitAction = viewMenu->addAction(tr("Fit to Window"));
    connect(fitAction, &QAction::triggered, this, [this]() { previewWidget_->setFitToWindow(true); });

    auto* zoomInAction = viewMenu->addAction(tr("Zoom In"));
    zoomInAction->setShortcut(QKeySequence::ZoomIn);
    connect(zoomInAction, &QAction::triggered, this, [this]() { previewWidget_->zoomIn(); });

    auto* zoomOutAction = viewMenu->addAction(tr("Zoom Out"));
    zoomOutAction->setShortcut(QKeySequence::ZoomOut);
    connect(zoomOutAction, &QAction::triggered, this, [this]() { previewWidget_->zoomOut(); });

    auto* actualSizeAction = viewMenu->addAction(tr("Actual Size"));
    connect(actualSizeAction, &QAction::triggered, this, [this]() { previewWidget_->resetZoom(); });

    auto* processingMenu = menuBar()->addMenu(tr("&Processing"));
    auto* backendGroup = new QActionGroup(this);
    backendGroup->setExclusive(true);

    const auto addBackendAction = [this, processingMenu, backendGroup](
                                      QString label, colorcore::processing::ProcessingBackend backend) -> QAction* {
        auto* action = processingMenu->addAction(std::move(label));
        action->setCheckable(true);
        action->setActionGroup(backendGroup);
        action->setChecked(selectedProcessingBackend_ == backend);
        connect(action, &QAction::triggered, this, [this, backend]() { setProcessingBackend(backend); });
        return action;
    };

    scalarBackendAction_ = addBackendAction(tr("Scalar Backend"), colorcore::processing::ProcessingBackend::Scalar);
    threadedBackendAction_ =
        addBackendAction(tr("Multithreaded Backend"), colorcore::processing::ProcessingBackend::MultithreadedScalar);
    sseBackendAction_ = addBackendAction(tr("SSE4.1 Backend"), colorcore::processing::ProcessingBackend::SSE41);
    avxBackendAction_ = addBackendAction(tr("AVX2 Backend"), colorcore::processing::ProcessingBackend::AVX2);
    automaticBackendAction_ =
        addBackendAction(tr("Automatic Backend"), colorcore::processing::ProcessingBackend::Automatic);

    auto* playbackMenu = menuBar()->addMenu(tr("&Playback"));
    playVideoAction_ = playbackMenu->addAction(tr("Play"));
    connect(playVideoAction_, &QAction::triggered, this, [this]() { playVideo(); });

    pauseVideoAction_ = playbackMenu->addAction(tr("Pause"));
    connect(pauseVideoAction_, &QAction::triggered, this, [this]() { pauseVideo(); });

    stopVideoAction_ = playbackMenu->addAction(tr("Stop"));
    connect(stopVideoAction_, &QAction::triggered, this, [this]() { stopVideo(); });

    stepVideoAction_ = playbackMenu->addAction(tr("Step Frame"));
    connect(stepVideoAction_, &QAction::triggered, this, [this]() { stepVideoFrame(); });

    auto* proxyMenu = menuBar()->addMenu(tr("Pro&xy"));
    generateProxyAction_ = proxyMenu->addAction(tr("Generate Proxy"));
    connect(generateProxyAction_, &QAction::triggered, this, [this]() { generateProxy(); });

    cancelProxyAction_ = proxyMenu->addAction(tr("Cancel Proxy Generation"));
    connect(cancelProxyAction_, &QAction::triggered, this, [this]() { cancelProxyGeneration(); });

    deleteProxyAction_ = proxyMenu->addAction(tr("Delete Proxy"));
    connect(deleteProxyAction_, &QAction::triggered, this, [this]() { deleteCurrentProxy(); });

    relinkProxyAction_ = proxyMenu->addAction(tr("Relink Proxy"));
    connect(relinkProxyAction_, &QAction::triggered, this, [this]() { relinkProxy(); });

    proxyMenu->addSeparator();
    useOriginalAction_ = proxyMenu->addAction(tr("Use Original"));
    connect(useOriginalAction_, &QAction::triggered, this, [this]() { useOriginalPreview(); });

    useProxyAction_ = proxyMenu->addAction(tr("Use Proxy"));
    connect(useProxyAction_, &QAction::triggered, this, [this]() { useProxyPreview(); });

    auto* helpMenu = menuBar()->addMenu(tr("&Help"));
    auto* aboutAction = helpMenu->addAction(tr("About ColorCore"));
    connect(aboutAction, &QAction::triggered, this, [this]() { showAbout(); });

    auto* hardwareAction = helpMenu->addAction(tr("Hardware Information"));
    connect(hardwareAction, &QAction::triggered, this, [this]() { showHardwareInformation(); });

    auto* diagnosticsAction = helpMenu->addAction(tr("Diagnostics"));
    connect(diagnosticsAction, &QAction::triggered, this, [this]() { showDiagnostics(); });

    auto* toolbar = addToolBar(tr("Main"));
    toolbar->setMovable(false);
    toolbar->addAction(openImageAction);
    toolbar->addAction(openVideoAction);
    toolbar->addAction(openLutAction);
    toolbar->addAction(saveImageAction_);
    toolbar->addAction(exportVideoAction_);
    toolbar->addSeparator();
    toolbar->addAction(fitAction);
    toolbar->addAction(zoomInAction);
    toolbar->addAction(zoomOutAction);
    toolbar->addAction(actualSizeAction);
    toolbar->addSeparator();
    toolbar->addAction(playVideoAction_);
    toolbar->addAction(pauseVideoAction_);
    toolbar->addAction(stopVideoAction_);
    toolbar->addAction(stepVideoAction_);
    toolbar->addSeparator();
    toolbar->addAction(generateProxyAction_);
    toolbar->addAction(useOriginalAction_);
    toolbar->addAction(useProxyAction_);
    toolbar->addSeparator();
    toolbar->addAction(resetAllAction);
}

void MainWindow::createLayout() {
    auto* centralWidget = new QWidget(this);
    auto* rootLayout = new QHBoxLayout(centralWidget);
    rootLayout->setContentsMargins(8, 8, 8, 8);
    rootLayout->setSpacing(8);

    previewWidget_ = new PreviewWidget(centralWidget);
    rootLayout->addWidget(previewWidget_, 1);

    auto* scrollArea = new QScrollArea(centralWidget);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setMinimumWidth(280);
    scrollArea->setMaximumWidth(360);

    auto* sidePanel = new QWidget(scrollArea);
    sidePanel->setMinimumWidth(260);
    auto* sideLayout = new QVBoxLayout(sidePanel);
    sideLayout->setContentsMargins(8, 8, 8, 8);
    sideLayout->setSpacing(12);

    auto* mediaHeading = new QLabel(tr("Media"), sidePanel);
    QFont headingFont = mediaHeading->font();
    headingFont.setBold(true);
    mediaHeading->setFont(headingFont);
    sideLayout->addWidget(mediaHeading);

    imageInfoLabel_ = new QLabel(tr("No image loaded"), sidePanel);
    imageInfoLabel_->setWordWrap(true);
    sideLayout->addWidget(imageInfoLabel_);

    auto* videoHeading = new QLabel(tr("Video"), sidePanel);
    videoHeading->setFont(headingFont);
    sideLayout->addWidget(videoHeading);

    auto* videoPanel = new QWidget(sidePanel);
    auto* videoLayout = new QVBoxLayout(videoPanel);
    videoLayout->setContentsMargins(0, 0, 0, 0);
    videoLayout->setSpacing(6);

    auto* videoButtonRow = new QWidget(videoPanel);
    auto* videoButtonLayout = new QHBoxLayout(videoButtonRow);
    videoButtonLayout->setContentsMargins(0, 0, 0, 0);
    auto* playButton = new QPushButton(tr("Play"), videoButtonRow);
    auto* pauseButton = new QPushButton(tr("Pause"), videoButtonRow);
    auto* stopButton = new QPushButton(tr("Stop"), videoButtonRow);
    auto* stepButton = new QPushButton(tr("Step"), videoButtonRow);
    videoButtonLayout->addWidget(playButton);
    videoButtonLayout->addWidget(pauseButton);
    videoButtonLayout->addWidget(stopButton);
    videoButtonLayout->addWidget(stepButton);
    videoLayout->addWidget(videoButtonRow);

    loopVideoCheckBox_ = new QCheckBox(tr("Loop playback"), videoPanel);
    videoLayout->addWidget(loopVideoCheckBox_);

    videoMetricsLabel_ = new QLabel(tr("No video loaded"), videoPanel);
    videoMetricsLabel_->setWordWrap(true);
    videoLayout->addWidget(videoMetricsLabel_);

    proxyResolutionCombo_ = new QComboBox(videoPanel);
    proxyResolutionCombo_->addItems(QStringList{tr("360p"), tr("540p"), tr("720p")});
    proxyResolutionCombo_->setCurrentIndex(1);
    videoLayout->addWidget(proxyResolutionCombo_);

    auto* proxyButtonRow = new QWidget(videoPanel);
    auto* proxyButtonLayout = new QHBoxLayout(proxyButtonRow);
    proxyButtonLayout->setContentsMargins(0, 0, 0, 0);
    auto* generateProxyButton = new QPushButton(tr("Generate"), proxyButtonRow);
    auto* cancelProxyButton = new QPushButton(tr("Cancel"), proxyButtonRow);
    auto* deleteProxyButton = new QPushButton(tr("Delete"), proxyButtonRow);
    auto* relinkProxyButton = new QPushButton(tr("Relink"), proxyButtonRow);
    proxyButtonLayout->addWidget(generateProxyButton);
    proxyButtonLayout->addWidget(cancelProxyButton);
    proxyButtonLayout->addWidget(deleteProxyButton);
    proxyButtonLayout->addWidget(relinkProxyButton);
    videoLayout->addWidget(proxyButtonRow);

    auto* proxySourceRow = new QWidget(videoPanel);
    auto* proxySourceLayout = new QHBoxLayout(proxySourceRow);
    proxySourceLayout->setContentsMargins(0, 0, 0, 0);
    auto* useOriginalButton = new QPushButton(tr("Use Original"), proxySourceRow);
    auto* useProxyButton = new QPushButton(tr("Use Proxy"), proxySourceRow);
    proxySourceLayout->addWidget(useOriginalButton);
    proxySourceLayout->addWidget(useProxyButton);
    videoLayout->addWidget(proxySourceRow);

    proxyInfoLabel_ = new QLabel(tr("No proxy linked"), videoPanel);
    proxyInfoLabel_->setWordWrap(true);
    videoLayout->addWidget(proxyInfoLabel_);

    sideLayout->addWidget(videoPanel);

    auto* exportHeading = new QLabel(tr("Export"), sidePanel);
    exportHeading->setFont(headingFont);
    sideLayout->addWidget(exportHeading);

    auto* exportPanel = new QWidget(sidePanel);
    auto* exportLayout = new QFormLayout(exportPanel);
    exportLayout->setContentsMargins(0, 0, 0, 0);
    exportLayout->setSpacing(6);

    imageExportQualitySlider_ = new QSlider(Qt::Horizontal, exportPanel);
    imageExportQualitySlider_->setRange(1, 100);
    imageExportQualitySlider_->setValue(95);
    imageExportQualityValueLabel_ = new QLabel(exportPanel);
    auto* resetImageQualityButton = new QPushButton(tr("Reset"), exportPanel);
    addSliderRow(*exportLayout, tr("Image quality"), *imageExportQualitySlider_, *imageExportQualityValueLabel_,
                 *resetImageQualityButton);

    imageExportResizeCombo_ = new QComboBox(exportPanel);
    imageExportResizeCombo_->addItems(QStringList{tr("Original"), tr("50%"), tr("25%")});
    exportLayout->addRow(tr("Image size"), imageExportResizeCombo_);

    videoExportResolutionCombo_ = new QComboBox(exportPanel);
    videoExportResolutionCombo_->addItems(QStringList{tr("Original"), tr("720p"), tr("540p"), tr("360p")});
    exportLayout->addRow(tr("Video size"), videoExportResolutionCombo_);

    videoExportFrameRateCombo_ = new QComboBox(exportPanel);
    videoExportFrameRateCombo_->addItems(QStringList{tr("Source FPS"), tr("24 FPS"), tr("30 FPS"), tr("60 FPS")});
    exportLayout->addRow(tr("Frame rate"), videoExportFrameRateCombo_);

    videoExportCrfSlider_ = new QSlider(Qt::Horizontal, exportPanel);
    videoExportCrfSlider_->setRange(0, 51);
    videoExportCrfSlider_->setValue(23);
    videoExportCrfValueLabel_ = new QLabel(exportPanel);
    auto* resetCrfButton = new QPushButton(tr("Reset"), exportPanel);
    addSliderRow(*exportLayout, tr("H.264 CRF"), *videoExportCrfSlider_, *videoExportCrfValueLabel_, *resetCrfButton);

    videoExportBitrateSlider_ = new QSlider(Qt::Horizontal, exportPanel);
    videoExportBitrateSlider_->setRange(0, 50);
    videoExportBitrateSlider_->setValue(0);
    videoExportBitrateValueLabel_ = new QLabel(exportPanel);
    auto* resetBitrateButton = new QPushButton(tr("Reset"), exportPanel);
    addSliderRow(*exportLayout, tr("Bitrate"), *videoExportBitrateSlider_, *videoExportBitrateValueLabel_,
                 *resetBitrateButton);

    auto* exportButtonRow = new QWidget(exportPanel);
    auto* exportButtonLayout = new QHBoxLayout(exportButtonRow);
    exportButtonLayout->setContentsMargins(0, 0, 0, 0);
    auto* saveImageButton = new QPushButton(tr("Save Image"), exportButtonRow);
    auto* exportVideoButton = new QPushButton(tr("Export Video"), exportButtonRow);
    auto* cancelExportButton = new QPushButton(tr("Cancel"), exportButtonRow);
    exportButtonLayout->addWidget(saveImageButton);
    exportButtonLayout->addWidget(exportVideoButton);
    exportButtonLayout->addWidget(cancelExportButton);
    exportLayout->addRow(QString(), exportButtonRow);

    exportInfoLabel_ = new QLabel(tr("No export running"), exportPanel);
    exportInfoLabel_->setWordWrap(true);
    exportLayout->addRow(QString(), exportInfoLabel_);

    sideLayout->addWidget(exportPanel);

    auto* errorHeading = new QLabel(tr("Recent Error"), sidePanel);
    errorHeading->setFont(headingFont);
    sideLayout->addWidget(errorHeading);

    recentErrorLabel_ = new QLabel(tr("None"), sidePanel);
    recentErrorLabel_->setWordWrap(true);
    recentErrorLabel_->setStyleSheet(QStringLiteral("color: #b00020;"));
    sideLayout->addWidget(recentErrorLabel_);

    auto* adjustmentsHeading = new QLabel(tr("Adjustments"), sidePanel);
    adjustmentsHeading->setFont(headingFont);
    sideLayout->addWidget(adjustmentsHeading);

    auto* adjustmentPanel = new QWidget(sidePanel);
    auto* adjustmentLayout = new QFormLayout(adjustmentPanel);
    adjustmentLayout->setContentsMargins(0, 0, 0, 0);
    adjustmentLayout->setSpacing(8);

    processingBackendCombo_ = new QComboBox(adjustmentPanel);
    processingBackendCombo_->addItems(QStringList{
        tr("Scalar"),
        tr("Multithreaded"),
        tr("SSE4.1"),
        tr("AVX2"),
        tr("Automatic"),
    });
    processingBackendCombo_->setCurrentIndex(backendIndex(selectedProcessingBackend_));
    adjustmentLayout->addRow(tr("Backend"), processingBackendCombo_);

    exposureSlider_ = new QSlider(Qt::Horizontal, adjustmentPanel);
    exposureSlider_->setRange(-50, 50);
    exposureValueLabel_ = new QLabel(adjustmentPanel);
    auto* resetExposureButton = new QPushButton(tr("Reset"), adjustmentPanel);
    addSliderRow(*adjustmentLayout, tr("Exposure"), *exposureSlider_, *exposureValueLabel_, *resetExposureButton);

    contrastSlider_ = new QSlider(Qt::Horizontal, adjustmentPanel);
    contrastSlider_->setRange(0, 300);
    contrastValueLabel_ = new QLabel(adjustmentPanel);
    auto* resetContrastButton = new QPushButton(tr("Reset"), adjustmentPanel);
    addSliderRow(*adjustmentLayout, tr("Contrast"), *contrastSlider_, *contrastValueLabel_, *resetContrastButton);

    saturationSlider_ = new QSlider(Qt::Horizontal, adjustmentPanel);
    saturationSlider_->setRange(0, 300);
    saturationValueLabel_ = new QLabel(adjustmentPanel);
    auto* resetSaturationButton = new QPushButton(tr("Reset"), adjustmentPanel);
    addSliderRow(*adjustmentLayout, tr("Saturation"), *saturationSlider_, *saturationValueLabel_,
                 *resetSaturationButton);

    gammaSlider_ = new QSlider(Qt::Horizontal, adjustmentPanel);
    gammaSlider_->setRange(10, 500);
    gammaValueLabel_ = new QLabel(adjustmentPanel);
    auto* resetGammaButton = new QPushButton(tr("Reset"), adjustmentPanel);
    addSliderRow(*adjustmentLayout, tr("Gamma"), *gammaSlider_, *gammaValueLabel_, *resetGammaButton);

    grayscaleCheckBox_ = new QCheckBox(tr("Grayscale"), adjustmentPanel);
    adjustmentLayout->addRow(QString(), grayscaleCheckBox_);

    comparisonCheckBox_ = new QCheckBox(tr("Before/after"), adjustmentPanel);
    adjustmentLayout->addRow(QString(), comparisonCheckBox_);

    auto* resetAllButton = new QPushButton(tr("Reset All"), adjustmentPanel);
    adjustmentLayout->addRow(QString(), resetAllButton);

    sideLayout->addWidget(adjustmentPanel);

    auto* curvesHeading = new QLabel(tr("Curves"), sidePanel);
    curvesHeading->setFont(headingFont);
    sideLayout->addWidget(curvesHeading);

    auto* curvePanel = new QWidget(sidePanel);
    auto* curveLayout = new QVBoxLayout(curvePanel);
    curveLayout->setContentsMargins(0, 0, 0, 0);
    curveLayout->setSpacing(6);

    curveChannelCombo_ = new QComboBox(curvePanel);
    curveChannelCombo_->addItems(QStringList{tr("Master"), tr("Red"), tr("Green"), tr("Blue")});
    curveLayout->addWidget(curveChannelCombo_);

    curveEditor_ = new CurveEditorWidget(curvePanel);
    curveLayout->addWidget(curveEditor_);

    auto* curveButtonRow = new QWidget(curvePanel);
    auto* curveButtonLayout = new QHBoxLayout(curveButtonRow);
    curveButtonLayout->setContentsMargins(0, 0, 0, 0);
    auto* curveUndoButton = new QPushButton(tr("Undo"), curveButtonRow);
    auto* curveRedoButton = new QPushButton(tr("Redo"), curveButtonRow);
    auto* curveResetButton = new QPushButton(tr("Reset"), curveButtonRow);
    curveButtonLayout->addWidget(curveUndoButton);
    curveButtonLayout->addWidget(curveRedoButton);
    curveButtonLayout->addWidget(curveResetButton);
    curveLayout->addWidget(curveButtonRow);

    sideLayout->addWidget(curvePanel);

    auto* lutHeading = new QLabel(tr("LUT"), sidePanel);
    lutHeading->setFont(headingFont);
    sideLayout->addWidget(lutHeading);

    auto* lutPanel = new QWidget(sidePanel);
    auto* lutLayout = new QVBoxLayout(lutPanel);
    lutLayout->setContentsMargins(0, 0, 0, 0);
    lutLayout->setSpacing(6);
    lutCheckBox_ = new QCheckBox(tr("Enable LUT"), lutPanel);
    lutLayout->addWidget(lutCheckBox_);
    lutStrengthSlider_ = new QSlider(Qt::Horizontal, lutPanel);
    lutStrengthSlider_->setRange(0, 100);
    lutStrengthSlider_->setValue(100);
    lutLayout->addWidget(lutStrengthSlider_);
    lutInfoLabel_ = new QLabel(tr("No LUT loaded"), lutPanel);
    lutInfoLabel_->setWordWrap(true);
    lutLayout->addWidget(lutInfoLabel_);
    sideLayout->addWidget(lutPanel);

    auto* scopesHeading = new QLabel(tr("Scopes"), sidePanel);
    scopesHeading->setFont(headingFont);
    sideLayout->addWidget(scopesHeading);

    auto* scopeControls = new QWidget(sidePanel);
    auto* scopeControlsLayout = new QFormLayout(scopeControls);
    scopeControlsLayout->setContentsMargins(0, 0, 0, 0);
    scopeControlsLayout->setSpacing(6);

    scopeBinsCombo_ = new QComboBox(scopeControls);
    scopeBinsCombo_->addItems(QStringList{tr("256"), tr("512"), tr("1024")});
    scopeControlsLayout->addRow(tr("Bins"), scopeBinsCombo_);

    scopeScaleCombo_ = new QComboBox(scopeControls);
    scopeScaleCombo_->addItems(QStringList{tr("Linear"), tr("Log")});
    scopeControlsLayout->addRow(tr("Scale"), scopeScaleCombo_);

    scopeRefreshCombo_ = new QComboBox(scopeControls);
    scopeRefreshCombo_->addItems(
        QStringList{tr("Every frame"), tr("Every 2nd"), tr("Every 4th"), tr("10 FPS"), tr("5 FPS")});
    scopeControlsLayout->addRow(tr("Refresh"), scopeRefreshCombo_);

    scopeAnalysisCombo_ = new QComboBox(scopeControls);
    scopeAnalysisCombo_->addItems(QStringList{tr("640 x 360"), tr("320 x 180"), tr("160 x 90")});
    scopeControlsLayout->addRow(tr("Analysis"), scopeAnalysisCombo_);
    sideLayout->addWidget(scopeControls);

    scopePanel_ = new ScopePanelWidget(sidePanel);
    sideLayout->addWidget(scopePanel_);

    scopeInfoLabel_ = new QLabel(tr("No analysis"), sidePanel);
    scopeInfoLabel_->setWordWrap(true);
    sideLayout->addWidget(scopeInfoLabel_);

    auto* memoryHeading = new QLabel(tr("Memory"), sidePanel);
    memoryHeading->setFont(headingFont);
    sideLayout->addWidget(memoryHeading);

    memoryInfoLabel_ = new QLabel(tr("No frame buffers allocated"), sidePanel);
    memoryInfoLabel_->setWordWrap(true);
    sideLayout->addWidget(memoryInfoLabel_);
    sideLayout->addStretch(1);

    scrollArea->setWidget(sidePanel);
    rootLayout->addWidget(scrollArea);
    setCentralWidget(centralWidget);

    connect(exposureSlider_, &QSlider::valueChanged, this, [this](int value) {
        processingParameters_.exposureStops = static_cast<float>(value) / 10.0F;
        updateAdjustmentLabels();
        schedulePreviewRefresh();
    });
    connect(contrastSlider_, &QSlider::valueChanged, this, [this](int value) {
        processingParameters_.contrast = static_cast<float>(value) / 100.0F;
        updateAdjustmentLabels();
        schedulePreviewRefresh();
    });
    connect(saturationSlider_, &QSlider::valueChanged, this, [this](int value) {
        processingParameters_.saturation = static_cast<float>(value) / 100.0F;
        updateAdjustmentLabels();
        schedulePreviewRefresh();
    });
    connect(gammaSlider_, &QSlider::valueChanged, this, [this](int value) {
        processingParameters_.gamma = static_cast<float>(value) / 100.0F;
        updateAdjustmentLabels();
        schedulePreviewRefresh();
    });
    connect(grayscaleCheckBox_, &QCheckBox::toggled, this, [this](bool checked) {
        processingParameters_.grayscaleEnabled = checked;
        schedulePreviewRefresh();
    });
    connect(comparisonCheckBox_, &QCheckBox::toggled, this,
            [this](bool checked) { previewWidget_->setComparisonEnabled(checked); });
    connect(processingBackendCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) { setProcessingBackend(backendFromIndex(index)); });
    connect(playButton, &QPushButton::clicked, this, [this]() { playVideo(); });
    connect(pauseButton, &QPushButton::clicked, this, [this]() { pauseVideo(); });
    connect(stopButton, &QPushButton::clicked, this, [this]() { stopVideo(); });
    connect(stepButton, &QPushButton::clicked, this, [this]() { stepVideoFrame(); });
    connect(loopVideoCheckBox_, &QCheckBox::toggled, this, [this](bool checked) {
        if (videoSession_) {
            videoSession_->setLooping(checked);
        }
    });
    connect(generateProxyButton, &QPushButton::clicked, this, [this]() { generateProxy(); });
    connect(cancelProxyButton, &QPushButton::clicked, this, [this]() { cancelProxyGeneration(); });
    connect(deleteProxyButton, &QPushButton::clicked, this, [this]() { deleteCurrentProxy(); });
    connect(relinkProxyButton, &QPushButton::clicked, this, [this]() { relinkProxy(); });
    connect(useOriginalButton, &QPushButton::clicked, this, [this]() { useOriginalPreview(); });
    connect(useProxyButton, &QPushButton::clicked, this, [this]() { useProxyPreview(); });
    connect(saveImageButton, &QPushButton::clicked, this, [this]() { saveProcessedImage(); });
    connect(exportVideoButton, &QPushButton::clicked, this, [this]() { exportVideo(); });
    connect(cancelExportButton, &QPushButton::clicked, this, [this]() { cancelVideoExport(); });
    connect(imageExportQualitySlider_, &QSlider::valueChanged, this, [this](int) { updateExportInfo(); });
    connect(imageExportResizeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updateExportInfo(); });
    connect(videoExportResolutionCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updateExportInfo(); });
    connect(videoExportFrameRateCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updateExportInfo(); });
    connect(videoExportCrfSlider_, &QSlider::valueChanged, this, [this](int) { updateExportInfo(); });
    connect(videoExportBitrateSlider_, &QSlider::valueChanged, this, [this](int) { updateExportInfo(); });
    connect(resetImageQualityButton, &QPushButton::clicked, this,
            [this]() { imageExportQualitySlider_->setValue(95); });
    connect(resetCrfButton, &QPushButton::clicked, this, [this]() { videoExportCrfSlider_->setValue(23); });
    connect(resetBitrateButton, &QPushButton::clicked, this, [this]() { videoExportBitrateSlider_->setValue(0); });
    connect(resetExposureButton, &QPushButton::clicked, this, [this]() {
        processingParameters_.exposureStops = 0.0F;
        setControlsFromParameters();
        schedulePreviewRefresh();
    });
    connect(resetContrastButton, &QPushButton::clicked, this, [this]() {
        processingParameters_.contrast = 1.0F;
        processingParameters_.contrastPivot = 0.5F;
        setControlsFromParameters();
        schedulePreviewRefresh();
    });
    connect(resetSaturationButton, &QPushButton::clicked, this, [this]() {
        processingParameters_.saturation = 1.0F;
        setControlsFromParameters();
        schedulePreviewRefresh();
    });
    connect(resetGammaButton, &QPushButton::clicked, this, [this]() {
        processingParameters_.gamma = 1.0F;
        setControlsFromParameters();
        schedulePreviewRefresh();
    });
    connect(resetAllButton, &QPushButton::clicked, this, [this]() { resetAllAdjustments(); });
    connect(curveChannelCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) { curveEditor_->setChannel(static_cast<CurveChannel>(index)); });
    connect(curveUndoButton, &QPushButton::clicked, this, [this]() { curveEditor_->undo(); });
    connect(curveRedoButton, &QPushButton::clicked, this, [this]() { curveEditor_->redo(); });
    connect(curveResetButton, &QPushButton::clicked, this, [this]() { curveEditor_->resetCurrentCurve(); });
    curveEditor_->setChangeCallback([this](const colorcore::processing::ColorCurves& curves) {
        processingParameters_.curves = curves;
        processingParameters_.curvesEnabled = !curves.isIdentity();
        schedulePreviewRefresh();
    });
    connect(lutCheckBox_, &QCheckBox::toggled, this, [this](bool checked) {
        processingParameters_.lutEnabled = checked && processingParameters_.lut.has_value();
        schedulePreviewRefresh();
    });
    connect(lutStrengthSlider_, &QSlider::valueChanged, this, [this](int value) {
        processingParameters_.lutStrength = static_cast<float>(value) / 100.0F;
        schedulePreviewRefresh();
    });
    const auto scheduleScopeControlRefresh = [this](int) {
        if (originalFrame_) {
            scopeFrameCounter_ = 0U;
            lastScopeSubmit_ = std::chrono::steady_clock::time_point{};
            schedulePreviewRefresh();
        }
    };
    connect(scopeBinsCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, scheduleScopeControlRefresh);
    connect(scopeScaleCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, scheduleScopeControlRefresh);
    connect(scopeRefreshCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, scheduleScopeControlRefresh);
    connect(scopeAnalysisCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            scheduleScopeControlRefresh);

    setControlsFromParameters();
    updateProxyInfo();
    updateExportInfo();
}

void MainWindow::openImage() {
    const QString filePath = QFileDialog::getOpenFileName(this, tr("Open Image"), QString(),
                                                          tr("Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff)"));

    if (filePath.isEmpty()) {
        return;
    }

    loadImage(filePath);
}

void MainWindow::openVideo() {
    const QString filePath = QFileDialog::getOpenFileName(this, tr("Open Video"), QString(),
                                                          tr("Videos (*.mp4 *.mov *.mkv *.avi);;All files (*)"));

    if (filePath.isEmpty()) {
        return;
    }

    loadVideo(filePath);
}

void MainWindow::openLut() {
    const QString filePath = QFileDialog::getOpenFileName(this, tr("Open LUT"), QString(), tr("Cube LUT (*.cube)"));

    if (filePath.isEmpty()) {
        return;
    }

    const std::filesystem::path path = pathFromQString(filePath);
    auto result = colorcore::processing::parseCubeLutFile(path);
    if (!result) {
        showError(result.error());
        logger_.error("lut_open_failed", {{"path", path.string()},
                                          {"code", colorcore::core::toString(result.error().code())},
                                          {"message", result.error().message()}});
        return;
    }

    const std::string title = result.value().title().empty() ? path.filename().string() : result.value().title();
    const std::string sizeText = std::to_string(result.value().size());
    processingParameters_.lut = std::move(result).value();
    processingParameters_.lutEnabled = true;
    processingParameters_.lutStrength = static_cast<float>(lutStrengthSlider_->value()) / 100.0F;
    lutCheckBox_->setChecked(true);
    lutInfoLabel_->setText(tr("%1\nSize %2").arg(QString::fromStdString(title)).arg(QString::fromStdString(sizeText)));
    schedulePreviewRefresh();
}

void MainWindow::saveProcessedImage() {
    if (!originalFrame_) {
        statusBar()->showMessage(tr("Open an image before saving a processed image"));
        return;
    }

    QString selectedFilter;
    const QString filePath = QFileDialog::getSaveFileName(
        this, tr("Save Processed Image"), QString(),
        tr("PNG image (*.png);;JPEG image (*.jpg *.jpeg);;TIFF image (*.tif *.tiff);;OpenEXR image (*.exr)"),
        &selectedFilter);
    if (filePath.isEmpty()) {
        return;
    }

    std::filesystem::path path = pathFromQString(filePath);
    if (path.extension().empty()) {
        if (selectedFilter.contains(QStringLiteral("JPEG"))) {
            path += ".jpg";
        } else if (selectedFilter.contains(QStringLiteral("TIFF"))) {
            path += ".tiff";
        } else if (selectedFilter.contains(QStringLiteral("OpenEXR"))) {
            path += ".exr";
        } else {
            path += ".png";
        }
    }

    const auto format = colorcore::exporting::imageExportFormatFromPath(path);
    if (!format) {
        showError(colorcore::core::Error(colorcore::core::ErrorCode::UnsupportedFormatError,
                                         "Choose a PNG, JPEG, TIFF, or EXR output path.", path.string()));
        return;
    }

    bool allowOverwrite = false;
    std::error_code existsError;
    if (std::filesystem::exists(path, existsError)) {
        const auto answer = QMessageBox::question(this, tr("Overwrite Image"), tr("Replace the existing output file?"));
        if (answer != QMessageBox::Yes) {
            return;
        }
        allowOverwrite = true;
    }

    colorcore::processing::ProcessingWorkspace exportWorkspace;
    const auto processedResult =
        processingGraph_.process(originalFrame_->view(), processingParameters_, exportWorkspace);
    if (!processedResult) {
        showError(processedResult.error());
        logger_.error("image_export_processing_failed",
                      {{"code", colorcore::core::toString(processedResult.error().code())},
                       {"message", processedResult.error().message()}});
        return;
    }

    const int quality = imageExportQualitySlider_ != nullptr ? imageExportQualitySlider_->value() : 95;
    std::optional<colorcore::processing::FrameDimensions> resizeDimensions;
    if (imageExportResizeCombo_ != nullptr) {
        resizeDimensions =
            imageExportDimensionsFromIndex(imageExportResizeCombo_->currentIndex(), processedResult.value().dimensions);
    }
    const auto exportResult = colorcore::exporting::exportImage(
        processedResult.value(),
        colorcore::exporting::ImageExportSettings{path, *format, quality, allowOverwrite, resizeDimensions});
    if (!exportResult) {
        showError(exportResult.error());
        logger_.error("image_export_failed", {{"path", path.string()},
                                              {"code", colorcore::core::toString(exportResult.error().code())},
                                              {"message", exportResult.error().message()}});
        return;
    }

    clearError();
    updateExportInfo();
    statusBar()->showMessage(tr("Saved %1").arg(QString::fromStdString(path.filename().string())));
    logger_.info("image_export_completed",
                 {{"path", path.string()}, {"bytes", std::to_string(exportResult.value().outputSizeBytes)}});
}

void MainWindow::exportVideo() {
    if (proxySelection_.originalPath.empty()) {
        statusBar()->showMessage(tr("Open a video before exporting"));
        return;
    }
    if (videoExportJob_ && videoExportJob_->isRunning()) {
        statusBar()->showMessage(tr("Video export already running"));
        return;
    }

    QString filePath = QFileDialog::getSaveFileName(this, tr("Export Video"), QString(), tr("H.264 MP4 (*.mp4)"));
    if (filePath.isEmpty()) {
        return;
    }

    std::filesystem::path path = pathFromQString(filePath);
    if (path.extension().empty()) {
        path += ".mp4";
    }

    bool allowOverwrite = false;
    std::error_code existsError;
    if (std::filesystem::exists(path, existsError)) {
        const auto answer = QMessageBox::question(this, tr("Overwrite Video"), tr("Replace the existing output file?"));
        if (answer != QMessageBox::Yes) {
            return;
        }
        allowOverwrite = true;
    }

    const std::filesystem::path sourcePath = colorcore::media::exportSourcePath(proxySelection_);
    auto sourceInfoResult = colorcore::media::readVideoInfo(sourcePath);
    if (!sourceInfoResult) {
        showError(sourceInfoResult.error());
        logger_.error("video_export_source_info_failed",
                      {{"path", sourcePath.string()},
                       {"code", colorcore::core::toString(sourceInfoResult.error().code())},
                       {"message", sourceInfoResult.error().message()}});
        return;
    }

    colorcore::exporting::VideoExportSettings settings;
    settings.sourcePath = sourcePath;
    settings.outputPath = path;
    settings.processingParameters = processingParameters_;
    settings.allowOverwrite = allowOverwrite;
    settings.crf = videoExportCrfSlider_ != nullptr ? videoExportCrfSlider_->value() : 23;
    const int bitrateMbps = videoExportBitrateSlider_ != nullptr ? videoExportBitrateSlider_->value() : 0;
    settings.bitrateBitsPerSecond = bitrateMbps > 0 ? static_cast<std::int64_t>(bitrateMbps) * 1'000'000 : 0;
    if (videoExportResolutionCombo_ != nullptr) {
        settings.outputDimensions =
            exportDimensionsFromIndex(videoExportResolutionCombo_->currentIndex(), sourceInfoResult.value().dimensions);
    }
    if (videoExportFrameRateCombo_ != nullptr) {
        settings.frameRate = exportFrameRateFromIndex(videoExportFrameRateCombo_->currentIndex());
    }

    videoExportJob_ = std::make_unique<colorcore::exporting::VideoExportJob>(std::move(settings));
    if (exportProgressTimer_ != nullptr) {
        exportProgressTimer_->start();
    }
    updateExportInfo();
    statusBar()->showMessage(tr("Video export started"));
    logger_.info("video_export_started", {{"source", sourcePath.string()}, {"output", path.string()}});
}

void MainWindow::cancelVideoExport() {
    if (!videoExportJob_ || !videoExportJob_->isRunning()) {
        statusBar()->showMessage(tr("No video export is running"));
        return;
    }

    videoExportJob_->cancel();
    statusBar()->showMessage(tr("Cancelling video export"));
}

void MainWindow::showAbout() {
    QMessageBox::about(
        this, tr("About ColorCore"),
        tr("ColorCore\nCPU-first image and video color grading\nC++20, Qt 6 Widgets, OpenCV, FFmpeg, and GoogleTest"));
}

void MainWindow::showHardwareInformation() {
    const auto hardware = colorcore::diagnostics::collectHardwareInfo();
    const auto dependencies = colorcore::diagnostics::collectDependencyVersions();

    const QString message = tr("Operating system: %1\nCompiler: %2\nCPU: %3\nLogical cores: %4\nSSE4.1: %5\nAVX2: "
                               "%6\nQt: %7\nOpenCV: %8\nFFmpeg libavutil: %9")
                                .arg(QString::fromStdString(hardware.operatingSystem))
                                .arg(QString::fromStdString(hardware.compiler))
                                .arg(QString::fromStdString(hardware.cpuBrand))
                                .arg(hardware.logicalCoreCount)
                                .arg(boolText(hardware.cpuFeatures.supportsSSE41()))
                                .arg(boolText(hardware.cpuFeatures.supportsAVX2()))
                                .arg(QStringLiteral(QT_VERSION_STR))
                                .arg(QString::fromStdString(dependencies.opencv))
                                .arg(QString::fromStdString(dependencies.ffmpeg));

    QMessageBox::information(this, tr("Hardware Information"), message);
}

void MainWindow::showDiagnostics() {
    const auto hardware = colorcore::diagnostics::collectHardwareInfo();
    const QString videoState = videoSession_ != nullptr ? tr("loaded") : tr("not loaded");
    const QString proxyState = proxySelection_.proxy ? tr("linked") : tr("not linked");
    const QString exportState = videoExportJob_ != nullptr && videoExportJob_->isRunning() ? tr("running") : tr("idle");
    const QString sourceState =
        proxySelection_.originalPath.empty()
            ? tr("none")
            : QString::fromStdString(colorcore::media::exportSourcePath(proxySelection_).string());

    colorcore::media::VideoPlaybackConfig queueConfig;
    if (videoSession_) {
        queueConfig = videoSession_->config();
    }

    const QString message =
        tr("Selected backend: %1\nPreview workers: %2\nScope workers: %3\nVideo packet queue: %4\nVideo decoded queue: "
           "%5\nVideo preview queue: %6\nVideo state: %7\nProxy state: %8\nExport state: %9\nExport source: "
           "%10\nReusable image buffers: %11 MiB\nCPU cores: %12\nSSE4.1: %13\nAVX2: %14")
            .arg(backendSummary(selectedProcessingBackend_, hardware.cpuFeatures))
            .arg(previewThreadPool_.workerCount())
            .arg(scopeThreadPool_.workerCount())
            .arg(queueConfig.packetQueueCapacity)
            .arg(queueConfig.decodedFrameQueueCapacity)
            .arg(queueConfig.previewFrameQueueCapacity)
            .arg(videoState)
            .arg(proxyState)
            .arg(exportState)
            .arg(sourceState)
            .arg(static_cast<double>(processingWorkspace_.allocatedBytes()) / (1024.0 * 1024.0), 0, 'f', 2)
            .arg(hardware.logicalCoreCount)
            .arg(boolText(hardware.cpuFeatures.supportsSSE41()))
            .arg(boolText(hardware.cpuFeatures.supportsAVX2()));

    QMessageBox::information(this, tr("Diagnostics"), message);
}

void MainWindow::loadImage(const QString& filePath) {
    if (videoFrameTimer_ != nullptr) {
        videoFrameTimer_->stop();
    }
    if (videoSession_) {
        videoSession_->stop();
        videoSession_.reset();
        lastVideoTimestamp_ = std::chrono::microseconds{};
        if (videoMetricsLabel_ != nullptr) {
            videoMetricsLabel_->setText(tr("No video loaded"));
        }
    }
    if (proxyJob_) {
        proxyJob_->cancel();
        proxyJob_->wait();
        proxyJob_.reset();
    }
    if (proxyProgressTimer_ != nullptr) {
        proxyProgressTimer_->stop();
    }
    proxySelection_ = colorcore::media::ProxySelection{};
    updateProxyInfo();
    updateExportInfo();

    const std::filesystem::path path = pathFromQString(filePath);
    auto result = imageLoader_.load(path);
    if (!result) {
        showError(result.error());
        logger_.error("image_open_failed", {{"path", path.string()},
                                            {"code", colorcore::core::toString(result.error().code())},
                                            {"message", result.error().message()}});
        return;
    }

    const colorcore::media::LoadedImage& loadedImage = result.value();
    auto frameResult = colorcore::processing::loadedImageToFloatFrame(loadedImage);
    if (!frameResult) {
        showError(frameResult.error());
        logger_.error("image_processing_frame_failed", {{"path", path.string()},
                                                        {"code", colorcore::core::toString(frameResult.error().code())},
                                                        {"message", frameResult.error().message()}});
        return;
    }

    QImage viewImage = imageFromRgbaBytes(loadedImage.rgbaPixels(), loadedImage.dimensions().width,
                                          loadedImage.dimensions().height, loadedImage.bytesPerLine());

    if (viewImage.isNull()) {
        const colorcore::core::Error error(colorcore::core::ErrorCode::InvalidImageError,
                                           "Qt could not create a preview image from the decoded data.", path.string());
        showError(error);
        logger_.error("image_preview_failed", {{"path", path.string()}, {"message", error.message()}});
        return;
    }

    originalFrame_ = std::make_shared<colorcore::processing::Frame>(std::move(frameResult).value());
    processingWorkspace_.reset();
    originalPreviewImage_ = viewImage;
    processingParameters_ = colorcore::processing::ProcessingParameters{};
    ++latestScopeGeneration_;
    scopeFrameCounter_ = 0U;
    lastScopeSubmit_ = std::chrono::steady_clock::time_point{};
    scopePanel_->clearScopes();
    scopeInfoLabel_->setText(tr("No analysis"));
    setControlsFromParameters();
    curveEditor_->setCurves(processingParameters_.curves);
    lutInfoLabel_->setText(tr("No LUT loaded"));
    applyProcessing();
    updateImageInfo(loadedImage);
    updateMemoryInfo();
    updateExportInfo();
    clearError();
    statusBar()->showMessage(tr("Loaded %1").arg(QString::fromStdWString(path.filename().wstring())));

    const std::string widthText = std::to_string(loadedImage.dimensions().width);
    const std::string heightText = std::to_string(loadedImage.dimensions().height);
    logger_.info("image_opened", {{"path", path.string()}, {"width", widthText}, {"height", heightText}});
}

void MainWindow::loadVideo(const QString& filePath) {
    if (videoFrameTimer_ != nullptr) {
        videoFrameTimer_->stop();
    }
    if (videoSession_) {
        videoSession_->stop();
        videoSession_.reset();
    }
    if (proxyJob_) {
        proxyJob_->cancel();
        proxyJob_->wait();
        proxyJob_.reset();
    }
    if (proxyProgressTimer_ != nullptr) {
        proxyProgressTimer_->stop();
    }

    const std::filesystem::path path = pathFromQString(filePath);
    originalFrame_.reset();
    originalPreviewImage_ = QImage();
    processingWorkspace_.reset();
    previewWidget_->clearImage();
    previewWidget_->setFitToWindow(true);
    processingParameters_ = colorcore::processing::ProcessingParameters{};
    lastVideoTimestamp_ = std::chrono::microseconds{};
    ++latestScopeGeneration_;
    scopeFrameCounter_ = 0U;
    lastScopeSubmit_ = std::chrono::steady_clock::time_point{};
    scopePanel_->clearScopes();
    scopeInfoLabel_->setText(tr("No video scope sample yet"));
    setControlsFromParameters();
    curveEditor_->setCurves(processingParameters_.curves);
    lutInfoLabel_->setText(tr("No LUT loaded"));

    proxySelection_ = colorcore::media::ProxySelection{};
    proxySelection_.originalPath = path;
    updateProxyInfo();
    updateExportInfo();

    openVideoSession(path, true);
}

void MainWindow::openVideoSession(const std::filesystem::path& path, bool autoplay) {
    auto result = colorcore::media::VideoPlaybackSession::open(path);
    if (!result) {
        showError(result.error());
        logger_.error("video_open_failed", {{"path", path.string()},
                                            {"code", colorcore::core::toString(result.error().code())},
                                            {"message", result.error().message()}});
        return;
    }

    videoSession_ = std::move(result).value();
    videoSession_->setLooping(loopVideoCheckBox_->isChecked());
    installVideoFrameProcessor();
    updateVideoInfo(videoSession_->info());
    updateVideoMetrics();
    updateExportInfo();
    clearError();

    const auto& info = videoSession_->info();
    logger_.info("video_opened", {{"path", path.string()},
                                  {"width", std::to_string(info.dimensions.width)},
                                  {"height", std::to_string(info.dimensions.height)},
                                  {"codec", info.codecName}});

    statusBar()->showMessage(tr("Loaded video %1").arg(QString::fromStdString(path.filename().string())));
    if (autoplay) {
        playVideo();
    }
}

void MainWindow::schedulePreviewRefresh() {
    if (videoSession_) {
        updateAdjustmentLabels();
        installVideoFrameProcessor();
        const bool resumePlayback = !videoSession_->isPaused();
        if (const auto error = videoSession_->seek(lastVideoTimestamp_, resumePlayback)) {
            showError(*error);
            logger_.error("video_reprocess_seek_failed",
                          {{"code", colorcore::core::toString(error->code())}, {"message", error->message()}});
        }
        if (resumePlayback && videoFrameTimer_ != nullptr) {
            videoFrameTimer_->start();
        }
        return;
    }

    if (!originalFrame_) {
        updateAdjustmentLabels();
        return;
    }

    previewRefreshTimer_->start();
}

void MainWindow::applyProcessing() {
    if (!originalFrame_) {
        return;
    }

    std::optional<colorcore::processing::Frame> ownedProcessedFrame;
    colorcore::processing::FrameView processedView{};
    const auto requestedBackend = currentProcessingBackend();

    if (requestedBackend == colorcore::processing::ProcessingBackend::Scalar) {
        const auto processedResult =
            processingGraph_.process(originalFrame_->view(), processingParameters_, processingWorkspace_);
        if (!processedResult) {
            showError(processedResult.error());
            logger_.error("image_processing_failed",
                          {{"backend", backendText(requestedBackend).toStdString()},
                           {"code", colorcore::core::toString(processedResult.error().code())},
                           {"message", processedResult.error().message()}});
            return;
        }

        processedView = processedResult.value();
    } else if (requestedBackend == colorcore::processing::ProcessingBackend::MultithreadedScalar) {
        auto processedResult = colorcore::processing::processFrameMultithreaded(
            originalFrame_->view(), processingParameters_, previewThreadPool_,
            colorcore::threading::TileSize{128U, 64U});
        if (!processedResult) {
            showError(processedResult.error());
            logger_.error("image_processing_failed",
                          {{"backend", backendText(requestedBackend).toStdString()},
                           {"code", colorcore::core::toString(processedResult.error().code())},
                           {"message", processedResult.error().message()}});
            return;
        }

        ownedProcessedFrame = std::move(processedResult).value();
        processedView = ownedProcessedFrame->view();
    } else {
        auto processedResult = colorcore::processing::processFrameWithBackend(
            originalFrame_->view(), processingParameters_, requestedBackend,
            colorcore::diagnostics::detectCpuFeatures());
        if (!processedResult) {
            showError(processedResult.error());
            logger_.error("image_processing_failed",
                          {{"backend", backendText(requestedBackend).toStdString()},
                           {"code", colorcore::core::toString(processedResult.error().code())},
                           {"message", processedResult.error().message()}});
            return;
        }

        ownedProcessedFrame = std::move(processedResult).value();
        processedView = ownedProcessedFrame->view();
    }

    const auto scopeSettings = currentScopeSettings();
    if (shouldSubmitScopeRequest(scopeSettings)) {
        auto scopeFrame = std::make_shared<colorcore::processing::Frame>(processedView.dimensions);
        colorcore::processing::copyFrame(processedView, scopeFrame->mutableView());
        requestScopeAnalysis(std::move(scopeFrame), scopeSettings);
    }

    const auto rgbaResult = colorcore::processing::frameToRgba8(processedView);
    if (!rgbaResult) {
        showError(rgbaResult.error());
        logger_.error("image_preview_conversion_failed",
                      {{"code", colorcore::core::toString(rgbaResult.error().code())},
                       {"message", rgbaResult.error().message()}});
        return;
    }

    const auto dimensions = processedView.dimensions;
    const std::size_t bytesPerLine =
        static_cast<std::size_t>(dimensions.width) * colorcore::processing::rgbaChannelCount;
    QImage processedImage = imageFromRgbaBytes(rgbaResult.value(), dimensions.width, dimensions.height, bytesPerLine);
    if (processedImage.isNull()) {
        const colorcore::core::Error error(colorcore::core::ErrorCode::InvalidImageError,
                                           "Qt could not create a processed preview image.", {});
        showError(error);
        return;
    }

    previewWidget_->setImages(originalPreviewImage_, processedImage);
    previewWidget_->setComparisonEnabled(comparisonCheckBox_->isChecked());
    updateAdjustmentLabels();
    updateMemoryInfo();
    statusBar()->showMessage(tr("Preview updated"));
}

void MainWindow::installVideoFrameProcessor() {
    if (!videoSession_) {
        return;
    }

    const colorcore::processing::ProcessingParameters parameters = processingParameters_;
    const auto requestedBackend = currentProcessingBackend();
    const auto cpuFeatures = colorcore::diagnostics::detectCpuFeatures();
    auto* previewThreadPool = &previewThreadPool_;
    videoSession_->setFrameProcessor([parameters, requestedBackend, cpuFeatures,
                                      previewThreadPool](const colorcore::media::VideoFrame& input) {
        if (input.endOfStream) {
            return colorcore::core::Result<colorcore::media::VideoFrame>::success(input);
        }

        auto inputFrameResult = colorcore::processing::videoFrameToFloatFrame(input);
        if (!inputFrameResult) {
            return colorcore::core::Result<colorcore::media::VideoFrame>::failure(inputFrameResult.error());
        }

        colorcore::processing::Frame inputFrame = std::move(inputFrameResult).value();

        const auto processFrame = [&]() -> colorcore::core::Result<colorcore::processing::Frame> {
            if (requestedBackend == colorcore::processing::ProcessingBackend::MultithreadedScalar) {
                return colorcore::processing::processFrameMultithreaded(
                    inputFrame.view(), parameters, *previewThreadPool, colorcore::threading::TileSize{128U, 64U});
            }

            if (requestedBackend == colorcore::processing::ProcessingBackend::Scalar) {
                colorcore::processing::ProcessingGraph graph;
                return graph.process(inputFrame.view(), parameters);
            }

            return colorcore::processing::processFrameWithBackend(inputFrame.view(), parameters, requestedBackend,
                                                                  cpuFeatures);
        };

        const auto processedResult = processFrame();
        if (!processedResult) {
            return colorcore::core::Result<colorcore::media::VideoFrame>::failure(processedResult.error());
        }

        auto outputResult =
            colorcore::processing::frameToVideoFrame(processedResult.value().view(), input.timestamp, input.generation);
        if (!outputResult) {
            return colorcore::core::Result<colorcore::media::VideoFrame>::failure(outputResult.error());
        }

        return outputResult;
    });
}

void MainWindow::generateProxy() {
    if (proxySelection_.originalPath.empty()) {
        statusBar()->showMessage(tr("Open a video before generating a proxy"));
        return;
    }
    if (proxyJob_ && proxyJob_->isRunning()) {
        statusBar()->showMessage(tr("Proxy generation already running"));
        return;
    }

    const auto resolution =
        proxyResolutionFromIndex(proxyResolutionCombo_ != nullptr ? proxyResolutionCombo_->currentIndex() : 1);
    const std::filesystem::path directory = colorcore::media::defaultProxyDirectory(proxySelection_.originalPath);
    const std::filesystem::path outputPath =
        colorcore::media::proxyPathFor(proxySelection_.originalPath, resolution, directory);

    proxyJob_ = std::make_unique<colorcore::media::ProxyGenerationJob>(
        colorcore::media::ProxyGenerationSettings{proxySelection_.originalPath, outputPath, resolution});
    if (proxyProgressTimer_ != nullptr) {
        proxyProgressTimer_->start();
    }
    updateProxyInfo();
    statusBar()->showMessage(tr("Proxy generation started"));
    logger_.info("proxy_generation_started", {{"source", proxySelection_.originalPath.string()},
                                              {"output", outputPath.string()},
                                              {"resolution", colorcore::media::proxyResolutionLabel(resolution)}});
}

void MainWindow::cancelProxyGeneration() {
    if (!proxyJob_ || !proxyJob_->isRunning()) {
        statusBar()->showMessage(tr("No proxy generation is running"));
        return;
    }

    proxyJob_->cancel();
    statusBar()->showMessage(tr("Cancelling proxy generation"));
}

void MainWindow::deleteCurrentProxy() {
    if (proxyJob_ && proxyJob_->isRunning()) {
        proxyJob_->cancel();
        proxyJob_->wait();
        proxyJob_.reset();
    }
    if (proxyProgressTimer_ != nullptr) {
        proxyProgressTimer_->stop();
    }

    if (!proxySelection_.proxy) {
        statusBar()->showMessage(tr("No proxy is linked"));
        return;
    }

    const bool usingProxy = proxySelection_.previewSource == colorcore::media::PreviewMediaSource::Proxy;
    const auto error = colorcore::media::deleteProxy(*proxySelection_.proxy);
    if (error) {
        showError(*error);
        logger_.error("proxy_delete_failed",
                      {{"path", proxySelection_.proxy->proxyPath.string()}, {"message", error->message()}});
        return;
    }

    colorcore::media::clearProxy(proxySelection_);
    if (usingProxy) {
        reopenSelectedPreview(false);
    }
    updateProxyInfo();
    statusBar()->showMessage(tr("Proxy deleted"));
}

void MainWindow::relinkProxy() {
    if (proxySelection_.originalPath.empty()) {
        statusBar()->showMessage(tr("Open a video before relinking a proxy"));
        return;
    }

    const QString filePath = QFileDialog::getOpenFileName(this, tr("Relink Proxy"), QString(),
                                                          tr("Videos (*.mp4 *.mov *.mkv *.avi *.nut);;All files (*)"));
    if (filePath.isEmpty()) {
        return;
    }

    const std::filesystem::path path = pathFromQString(filePath);
    auto result = colorcore::media::relinkProxy(proxySelection_.originalPath, path);
    if (!result) {
        showError(result.error());
        logger_.error("proxy_relink_failed", {{"path", path.string()},
                                              {"code", colorcore::core::toString(result.error().code())},
                                              {"message", result.error().message()}});
        return;
    }

    colorcore::media::attachProxy(proxySelection_, std::move(result).value());
    updateProxyInfo();
    statusBar()->showMessage(tr("Proxy linked"));
}

void MainWindow::useOriginalPreview() {
    if (const auto error =
            colorcore::media::setPreviewSource(proxySelection_, colorcore::media::PreviewMediaSource::Original)) {
        showError(*error);
        return;
    }

    const bool resume = videoSession_ != nullptr && !videoSession_->isPaused();
    reopenSelectedPreview(resume);
    updateProxyInfo();
}

void MainWindow::useProxyPreview() {
    if (const auto error =
            colorcore::media::setPreviewSource(proxySelection_, colorcore::media::PreviewMediaSource::Proxy)) {
        showError(*error);
        return;
    }

    const bool resume = videoSession_ != nullptr && !videoSession_->isPaused();
    reopenSelectedPreview(resume);
    updateProxyInfo();
}

void MainWindow::pollProxyGeneration() {
    if (!proxyJob_) {
        if (proxyProgressTimer_ != nullptr) {
            proxyProgressTimer_->stop();
        }
        return;
    }

    updateProxyInfo();
    if (proxyJob_->isRunning()) {
        return;
    }

    proxyJob_->wait();
    const auto result = proxyJob_->result();
    proxyJob_.reset();
    if (proxyProgressTimer_ != nullptr) {
        proxyProgressTimer_->stop();
    }

    if (!result) {
        updateProxyInfo();
        return;
    }

    if (result->error) {
        if (result->error->code() == colorcore::core::ErrorCode::ProcessingCancelledError) {
            statusBar()->showMessage(tr("Proxy generation cancelled"));
        } else {
            showError(*result->error);
            logger_.error("proxy_generation_failed", {{"code", colorcore::core::toString(result->error->code())},
                                                      {"message", result->error->message()}});
        }
        updateProxyInfo();
        return;
    }

    if (result->metadata) {
        colorcore::media::attachProxy(proxySelection_, *result->metadata);
        static_cast<void>(
            colorcore::media::setPreviewSource(proxySelection_, colorcore::media::PreviewMediaSource::Proxy));
        reopenSelectedPreview(true);
        logger_.info("proxy_generation_completed", {{"proxy", result->metadata->proxyPath.string()},
                                                    {"frames", std::to_string(result->metadata->generatedFrameCount)}});
        statusBar()->showMessage(tr("Proxy ready"));
    }
    updateProxyInfo();
}

void MainWindow::pollVideoExport() {
    if (!videoExportJob_) {
        if (exportProgressTimer_ != nullptr) {
            exportProgressTimer_->stop();
        }
        return;
    }

    updateExportInfo();
    if (videoExportJob_->isRunning()) {
        return;
    }

    videoExportJob_->wait();
    const auto result = videoExportJob_->result();
    videoExportJob_.reset();
    if (exportProgressTimer_ != nullptr) {
        exportProgressTimer_->stop();
    }

    if (!result) {
        updateExportInfo();
        return;
    }

    if (result->error) {
        if (result->error->code() == colorcore::core::ErrorCode::ProcessingCancelledError) {
            statusBar()->showMessage(tr("Video export cancelled"));
        } else {
            showError(*result->error);
            logger_.error("video_export_failed", {{"code", colorcore::core::toString(result->error->code())},
                                                  {"message", result->error->message()}});
        }
        updateExportInfo();
        return;
    }

    if (result->exportedVideo) {
        const auto& exportedVideo = *result->exportedVideo;
        logger_.info("video_export_completed", {{"path", exportedVideo.outputPath.string()},
                                                {"frames", std::to_string(exportedVideo.processedFrameCount)},
                                                {"bytes", std::to_string(exportedVideo.outputSizeBytes)}});
        statusBar()->showMessage(
            tr("Exported %1").arg(QString::fromStdString(exportedVideo.outputPath.filename().string())));
    }
    updateExportInfo();
}

void MainWindow::reopenSelectedPreview(bool resumePlayback) {
    if (proxySelection_.originalPath.empty()) {
        return;
    }

    if (videoFrameTimer_ != nullptr) {
        videoFrameTimer_->stop();
    }
    if (videoSession_) {
        videoSession_->stop();
        videoSession_.reset();
    }

    const std::filesystem::path path = colorcore::media::previewSourcePath(proxySelection_);
    openVideoSession(path, false);
    if (!videoSession_) {
        return;
    }

    if (lastVideoTimestamp_.count() > 0 || resumePlayback) {
        if (const auto error = videoSession_->seek(lastVideoTimestamp_, resumePlayback)) {
            showError(*error);
            logger_.error("video_preview_source_seek_failed", {{"path", path.string()}, {"message", error->message()}});
            return;
        }
    }

    if (resumePlayback) {
        playVideo();
    } else {
        updateVideoMetrics();
    }
}

void MainWindow::playVideo() {
    if (!videoSession_) {
        return;
    }

    videoSession_->setLooping(loopVideoCheckBox_->isChecked());
    videoSession_->play();
    if (videoFrameTimer_ != nullptr) {
        videoFrameTimer_->start();
    }
    updateVideoMetrics();
    statusBar()->showMessage(tr("Video playing"));
}

void MainWindow::pauseVideo() {
    if (!videoSession_) {
        return;
    }

    videoSession_->pause();
    if (videoFrameTimer_ != nullptr) {
        videoFrameTimer_->stop();
    }
    updateVideoMetrics();
    statusBar()->showMessage(tr("Video paused"));
}

void MainWindow::stopVideo() {
    if (!videoSession_) {
        return;
    }

    if (videoFrameTimer_ != nullptr) {
        videoFrameTimer_->stop();
    }
    if (const auto error = videoSession_->seek(std::chrono::microseconds{}, false)) {
        showError(*error);
        logger_.error("video_stop_seek_failed",
                      {{"code", colorcore::core::toString(error->code())}, {"message", error->message()}});
        return;
    }
    lastVideoTimestamp_ = std::chrono::microseconds{};
    updateVideoMetrics();
    statusBar()->showMessage(tr("Video stopped"));
}

void MainWindow::stepVideoFrame() {
    if (!videoSession_ || videoFrameTimer_ == nullptr) {
        return;
    }

    videoSession_->play();
    videoFrameTimer_->start();
    const int delayMs = std::max(videoFrameTimer_->interval() * 2, 20);
    QTimer::singleShot(delayMs, this, [this]() {
        displayNextVideoFrame();
        pauseVideo();
    });
}

void MainWindow::displayNextVideoFrame() {
    if (!videoSession_) {
        return;
    }

    std::optional<colorcore::media::VideoFrame> selectedFrame;
    const std::uint64_t currentGeneration = videoSession_->metrics().generation;
    while (auto frame = videoSession_->tryPopPreviewFrame()) {
        if (!colorcore::media::isFrameFromGeneration(*frame, currentGeneration)) {
            continue;
        }

        selectedFrame = std::move(*frame);
        if (selectedFrame->endOfStream) {
            break;
        }
    }

    if (!selectedFrame) {
        updateVideoMetrics();
        return;
    }

    if (selectedFrame->endOfStream) {
        if (loopVideoCheckBox_->isChecked()) {
            if (const auto error = videoSession_->seek(std::chrono::microseconds{}, true)) {
                showError(*error);
                logger_.error("video_loop_seek_failed",
                              {{"code", colorcore::core::toString(error->code())}, {"message", error->message()}});
                return;
            }
            lastVideoTimestamp_ = std::chrono::microseconds{};
            videoSession_->play();
            if (videoFrameTimer_ != nullptr) {
                videoFrameTimer_->start();
            }
            updateVideoMetrics();
            return;
        }

        pauseVideo();
        statusBar()->showMessage(tr("End of video"));
        return;
    }

    const std::size_t bytesPerLine =
        static_cast<std::size_t>(selectedFrame->dimensions.width) * colorcore::processing::rgbaChannelCount;
    QImage frameImage = imageFromRgbaBytes(selectedFrame->rgbaPixels, selectedFrame->dimensions.width,
                                           selectedFrame->dimensions.height, bytesPerLine);
    if (frameImage.isNull()) {
        const colorcore::core::Error error(colorcore::core::ErrorCode::InvalidImageError,
                                           "Qt could not create a video preview image.", {});
        showError(error);
        return;
    }

    lastVideoTimestamp_ = colorcore::media::timestampToMicroseconds(selectedFrame->timestamp);
    previewWidget_->setImages(frameImage, frameImage);
    previewWidget_->setComparisonEnabled(false);

    const auto scopeSettings = currentScopeSettings();
    if (shouldSubmitScopeRequest(scopeSettings)) {
        requestVideoScopeAnalysis(std::make_shared<colorcore::media::VideoFrame>(std::move(*selectedFrame)),
                                  scopeSettings);
    }

    updateVideoMetrics();
}

void MainWindow::resetAllAdjustments() {
    processingParameters_ = colorcore::processing::ProcessingParameters{};
    setControlsFromParameters();
    curveEditor_->setCurves(processingParameters_.curves);
    lutInfoLabel_->setText(tr("No LUT loaded"));
    schedulePreviewRefresh();
}

void MainWindow::setProcessingBackend(colorcore::processing::ProcessingBackend backend) {
    if (selectedProcessingBackend_ == backend) {
        return;
    }

    selectedProcessingBackend_ = backend;

    if (processingBackendCombo_ != nullptr) {
        const QSignalBlocker blockBackend(processingBackendCombo_);
        processingBackendCombo_->setCurrentIndex(backendIndex(selectedProcessingBackend_));
    }

    if (scalarBackendAction_ != nullptr) {
        scalarBackendAction_->setChecked(selectedProcessingBackend_ ==
                                         colorcore::processing::ProcessingBackend::Scalar);
    }
    if (threadedBackendAction_ != nullptr) {
        threadedBackendAction_->setChecked(selectedProcessingBackend_ ==
                                           colorcore::processing::ProcessingBackend::MultithreadedScalar);
    }
    if (sseBackendAction_ != nullptr) {
        sseBackendAction_->setChecked(selectedProcessingBackend_ == colorcore::processing::ProcessingBackend::SSE41);
    }
    if (avxBackendAction_ != nullptr) {
        avxBackendAction_->setChecked(selectedProcessingBackend_ == colorcore::processing::ProcessingBackend::AVX2);
    }
    if (automaticBackendAction_ != nullptr) {
        automaticBackendAction_->setChecked(selectedProcessingBackend_ ==
                                            colorcore::processing::ProcessingBackend::Automatic);
    }

    logger_.info("processing_backend_selected", {{"backend", backendText(selectedProcessingBackend_).toStdString()}});
    schedulePreviewRefresh();
    statusBar()->showMessage(tr("Processing backend: %1").arg(backendText(selectedProcessingBackend_)));
}

void MainWindow::setControlsFromParameters() {
    const QSignalBlocker blockExposure(exposureSlider_);
    const QSignalBlocker blockContrast(contrastSlider_);
    const QSignalBlocker blockSaturation(saturationSlider_);
    const QSignalBlocker blockGamma(gammaSlider_);
    const QSignalBlocker blockGray(grayscaleCheckBox_);
    const QSignalBlocker blockLut(lutCheckBox_);
    const QSignalBlocker blockLutStrength(lutStrengthSlider_);

    exposureSlider_->setValue(static_cast<int>(std::lround(processingParameters_.exposureStops * 10.0F)));
    contrastSlider_->setValue(static_cast<int>(std::lround(processingParameters_.contrast * 100.0F)));
    saturationSlider_->setValue(static_cast<int>(std::lround(processingParameters_.saturation * 100.0F)));
    gammaSlider_->setValue(static_cast<int>(std::lround(processingParameters_.gamma * 100.0F)));
    grayscaleCheckBox_->setChecked(processingParameters_.grayscaleEnabled);
    lutCheckBox_->setChecked(processingParameters_.lutEnabled && processingParameters_.lut.has_value());
    lutStrengthSlider_->setValue(static_cast<int>(std::lround(processingParameters_.lutStrength * 100.0F)));
    updateAdjustmentLabels();
}

void MainWindow::showError(const colorcore::core::Error& error) {
    const QString message = formatError(error);
    recentErrorLabel_->setText(message);
    statusBar()->showMessage(toQString(error.message()));
    QMessageBox::warning(this, tr("ColorCore"), message);
}

void MainWindow::clearError() {
    recentErrorLabel_->setText(tr("None"));
}

void MainWindow::updateImageInfo(const colorcore::media::LoadedImage& image) {
    const auto dimensions = image.dimensions();
    const QString filename = QString::fromStdWString(image.sourcePath().filename().wstring());
    const double mebibytes = static_cast<double>(image.sizeBytes()) / (1024.0 * 1024.0);

    imageInfoLabel_->setText(tr("%1\n%2 x %3\n%4-bit source\n%5 channel(s)\n%6 MiB in preview buffer")
                                 .arg(filename)
                                 .arg(dimensions.width)
                                 .arg(dimensions.height)
                                 .arg(image.bitDepth())
                                 .arg(image.originalChannelCount())
                                 .arg(mebibytes, 0, 'f', 2));
}

void MainWindow::updateVideoInfo(const colorcore::media::VideoStreamInfo& info) {
    const QString filename = QString::fromStdString(info.sourcePath.filename().string());
    const double fps = colorcore::media::rationalToDouble(info.frameRate);
    const double bitrateMbits = static_cast<double>(info.bitrate) / 1'000'000.0;

    imageInfoLabel_->setText(tr("%1\n%2 x %3\n%4\n%5\n%6 fps\n%7 Mbit/s\n%8")
                                 .arg(filename)
                                 .arg(info.dimensions.width)
                                 .arg(info.dimensions.height)
                                 .arg(QString::fromStdString(info.codecName))
                                 .arg(QString::fromStdString(info.pixelFormatName))
                                 .arg(fps, 0, 'f', 3)
                                 .arg(bitrateMbits, 0, 'f', 2)
                                 .arg(formatDuration(info.duration)));

    if (videoFrameTimer_ != nullptr) {
        videoFrameTimer_->setInterval(playbackTimerIntervalMs(info.frameRate));
    }
}

void MainWindow::updateVideoMetrics() {
    if (!videoMetricsLabel_) {
        return;
    }

    if (!videoSession_) {
        videoMetricsLabel_->setText(tr("No video loaded"));
        return;
    }

    const auto metrics = videoSession_->metrics();
    const auto config = videoSession_->config();
    const double decodeMs = static_cast<double>(metrics.totalDecodeTime.count()) / 1'000.0;

    videoMetricsLabel_->setText(
        tr("Packets %1/%2\nDecoded %3/%4\nPreview %5/%6\nFrames %7\nDropped %8\nDecode %9 ms\nGeneration %10")
            .arg(metrics.packetQueueDepth)
            .arg(config.packetQueueCapacity)
            .arg(metrics.decodedQueueDepth)
            .arg(config.decodedFrameQueueCapacity)
            .arg(metrics.previewQueueDepth)
            .arg(config.previewFrameQueueCapacity)
            .arg(static_cast<qulonglong>(metrics.decodedFrameCount))
            .arg(static_cast<qulonglong>(metrics.droppedFrameCount))
            .arg(decodeMs, 0, 'f', 2)
            .arg(static_cast<qulonglong>(metrics.generation)));
}

void MainWindow::updateProxyInfo() {
    if (!proxyInfoLabel_) {
        return;
    }

    const bool hasVideo = !proxySelection_.originalPath.empty();
    if (generateProxyAction_ != nullptr) {
        generateProxyAction_->setEnabled(hasVideo && (!proxyJob_ || !proxyJob_->isRunning()));
    }
    if (cancelProxyAction_ != nullptr) {
        cancelProxyAction_->setEnabled(proxyJob_ != nullptr && proxyJob_->isRunning());
    }
    if (deleteProxyAction_ != nullptr) {
        deleteProxyAction_->setEnabled(proxySelection_.proxy.has_value());
    }
    if (relinkProxyAction_ != nullptr) {
        relinkProxyAction_->setEnabled(hasVideo);
    }
    if (useOriginalAction_ != nullptr) {
        useOriginalAction_->setEnabled(hasVideo);
    }
    if (useProxyAction_ != nullptr) {
        useProxyAction_->setEnabled(proxySelection_.proxy.has_value());
    }

    if (proxyJob_) {
        const auto progress = proxyJob_->progress();
        proxyInfoLabel_->setText(tr("Generating proxy\n%1 frames\n%2%")
                                     .arg(static_cast<qulonglong>(progress.processedFrames))
                                     .arg(progress.percent, 0, 'f', 1));
        return;
    }

    if (!hasVideo) {
        proxyInfoLabel_->setText(tr("No proxy linked"));
        return;
    }

    if (proxySelection_.proxy) {
        const auto& metadata = *proxySelection_.proxy;
        proxyInfoLabel_->setText(tr("Preview: %1\nProxy: %2\n%3 x %4\n%5\n%6 frames")
                                     .arg(previewSourceText(proxySelection_.previewSource))
                                     .arg(QString::fromStdString(metadata.proxyPath.filename().string()))
                                     .arg(metadata.proxyDimensions.width)
                                     .arg(metadata.proxyDimensions.height)
                                     .arg(formatBytes(metadata.proxySizeBytes))
                                     .arg(static_cast<qulonglong>(metadata.generatedFrameCount)));
        return;
    }

    auto infoResult = colorcore::media::readVideoInfo(proxySelection_.originalPath);
    if (!infoResult) {
        proxyInfoLabel_->setText(tr("No proxy linked"));
        return;
    }

    const auto recommendation = colorcore::media::recommendProxy(infoResult.value());
    proxyInfoLabel_->setText(tr("Preview: Original\n%1\n%2")
                                 .arg(recommendation.recommended ? tr("Proxy recommended") : tr("Proxy optional"))
                                 .arg(QString::fromStdString(recommendation.reason)));
}

void MainWindow::updateExportInfo() {
    const bool exportRunning = videoExportJob_ != nullptr && videoExportJob_->isRunning();
    const bool hasStillImage = originalFrame_ != nullptr;
    const bool hasVideo = !proxySelection_.originalPath.empty();

    if (saveImageAction_ != nullptr) {
        saveImageAction_->setEnabled(hasStillImage && !exportRunning);
    }
    if (exportVideoAction_ != nullptr) {
        exportVideoAction_->setEnabled(hasVideo && !exportRunning);
    }
    if (cancelExportAction_ != nullptr) {
        cancelExportAction_->setEnabled(exportRunning);
    }

    if (imageExportQualityValueLabel_ != nullptr && imageExportQualitySlider_ != nullptr) {
        imageExportQualityValueLabel_->setText(tr("%1").arg(imageExportQualitySlider_->value()));
    }
    if (videoExportCrfValueLabel_ != nullptr && videoExportCrfSlider_ != nullptr) {
        videoExportCrfValueLabel_->setText(tr("%1").arg(videoExportCrfSlider_->value()));
    }
    if (videoExportBitrateValueLabel_ != nullptr && videoExportBitrateSlider_ != nullptr) {
        const int bitrateMbps = videoExportBitrateSlider_->value();
        videoExportBitrateValueLabel_->setText(bitrateMbps == 0 ? tr("Auto") : tr("%1 Mbps").arg(bitrateMbps));
    }

    if (exportInfoLabel_ == nullptr) {
        return;
    }

    if (videoExportJob_) {
        const auto progress = videoExportJob_->progress();
        exportInfoLabel_->setText(tr("Video export\n%1 frames\n%2%\n%3 fps")
                                      .arg(static_cast<qulonglong>(progress.processedFrameCount))
                                      .arg(progress.percent, 0, 'f', 1)
                                      .arg(progress.exportFramesPerSecond, 0, 'f', 2));
        return;
    }

    const QString sourceText = hasVideo ? tr("Final video source: original media") : tr("No video loaded");
    exportInfoLabel_->setText(tr("No export running\n%1").arg(sourceText));
}

void MainWindow::updateAdjustmentLabels() {
    exposureValueLabel_->setText(tr("%1 stops").arg(processingParameters_.exposureStops, 0, 'f', 1));
    contrastValueLabel_->setText(tr("%1").arg(processingParameters_.contrast, 0, 'f', 2));
    saturationValueLabel_->setText(tr("%1").arg(processingParameters_.saturation, 0, 'f', 2));
    gammaValueLabel_->setText(tr("%1").arg(processingParameters_.gamma, 0, 'f', 2));
}

void MainWindow::updateMemoryInfo() {
    std::size_t originalBytes = 0;
    if (originalFrame_) {
        originalBytes = originalFrame_->sizeBytes();
    }

    const double originalMib = static_cast<double>(originalBytes) / (1024.0 * 1024.0);
    const double workspaceMib = static_cast<double>(processingWorkspace_.allocatedBytes()) / (1024.0 * 1024.0);
    memoryInfoLabel_->setText(tr("Original frame: %1 MiB\nReusable processing buffers: %2 MiB")
                                  .arg(originalMib, 0, 'f', 2)
                                  .arg(workspaceMib, 0, 'f', 2));
}

void MainWindow::requestScopeAnalysis(std::shared_ptr<const colorcore::processing::Frame> frame,
                                      colorcore::scopes::ScopeSettings settings) {
    if (!frame) {
        return;
    }

    const std::uint64_t generation = ++latestScopeGeneration_;
    {
        const std::lock_guard lock(scopeMutex_);
        pendingScopeRequest_ = ScopeRequest{std::move(frame), nullptr, settings, generation};
    }
    scopeCondition_.notify_one();
}

void MainWindow::requestVideoScopeAnalysis(std::shared_ptr<const colorcore::media::VideoFrame> frame,
                                           colorcore::scopes::ScopeSettings settings) {
    if (!frame || frame->endOfStream) {
        return;
    }

    const std::uint64_t generation = ++latestScopeGeneration_;
    {
        const std::lock_guard lock(scopeMutex_);
        pendingScopeRequest_ = ScopeRequest{nullptr, std::move(frame), settings, generation};
    }
    scopeCondition_.notify_one();
}

void MainWindow::scopeWorkerLoop(std::stop_token stopToken) {
    while (!stopToken.stop_requested()) {
        std::optional<ScopeRequest> request;
        {
            std::unique_lock lock(scopeMutex_);
            const bool hasRequest =
                scopeCondition_.wait(lock, stopToken, [this]() { return pendingScopeRequest_.has_value(); });

            if (!hasRequest || stopToken.stop_requested()) {
                break;
            }

            request = std::move(pendingScopeRequest_);
            pendingScopeRequest_.reset();
        }

        if (!request || (!request->frame && !request->videoFrame)) {
            continue;
        }

        try {
            std::optional<colorcore::processing::Frame> convertedVideoFrame;
            colorcore::processing::FrameView scopeFrameView{};
            if (request->frame) {
                scopeFrameView = request->frame->view();
            } else if (request->videoFrame) {
                auto frameResult = colorcore::processing::videoFrameToFloatFrame(*request->videoFrame);
                if (!frameResult) {
                    const colorcore::core::Error error = frameResult.error();
                    QMetaObject::invokeMethod(
                        this,
                        [this, generation = request->generation, error]() {
                            if (generation != latestScopeGeneration_) {
                                return;
                            }

                            scopeInfoLabel_->setText(formatError(error));
                            logger_.error(
                                "video_scope_conversion_failed",
                                {{"code", colorcore::core::toString(error.code())}, {"message", error.message()}});
                        },
                        Qt::QueuedConnection);
                    continue;
                }

                convertedVideoFrame = std::move(frameResult).value();
                scopeFrameView = convertedVideoFrame->view();
            }

            auto result = colorcore::scopes::analyzeScopesThreaded(scopeFrameView, request->settings, scopeThreadPool_,
                                                                   stopToken);

            if (stopToken.stop_requested()) {
                break;
            }

            if (!result) {
                const colorcore::core::Error error = result.error();
                QMetaObject::invokeMethod(
                    this,
                    [this, generation = request->generation, error]() {
                        if (generation != latestScopeGeneration_) {
                            return;
                        }

                        scopeInfoLabel_->setText(formatError(error));
                        logger_.error("scope_analysis_failed", {{"code", colorcore::core::toString(error.code())},
                                                                {"message", error.message()}});
                    },
                    Qt::QueuedConnection);
                continue;
            }

            QMetaObject::invokeMethod(
                this,
                [this, generation = request->generation, scopeResult = std::move(result).value()]() mutable {
                    if (generation != latestScopeGeneration_) {
                        return;
                    }

                    const double milliseconds = static_cast<double>(scopeResult.computeTime.count()) / 1000.0;
                    const auto samples = static_cast<qulonglong>(scopeResult.histogram.sampleCount());
                    scopePanel_->setScopeResult(scopeResult);
                    scopeInfoLabel_->setText(tr("%1 samples\n%2 ms\n%3 bins, %4")
                                                 .arg(samples)
                                                 .arg(milliseconds, 0, 'f', 2)
                                                 .arg(scopeResult.settings.histogramBins)
                                                 .arg(scopeScaleText(scopeResult.settings.scale)));
                },
                Qt::QueuedConnection);
        } catch (const std::exception& exception) {
            if (stopToken.stop_requested()) {
                break;
            }

            const colorcore::core::Error error(colorcore::core::ErrorCode::InvalidParameterError,
                                               "Scope analysis failed unexpectedly.", exception.what());
            QMetaObject::invokeMethod(
                this,
                [this, generation = request->generation, error]() {
                    if (generation != latestScopeGeneration_) {
                        return;
                    }

                    scopeInfoLabel_->setText(formatError(error));
                    logger_.error("scope_analysis_failed",
                                  {{"code", colorcore::core::toString(error.code())}, {"message", error.message()}});
                },
                Qt::QueuedConnection);
        }
    }
}

colorcore::scopes::ScopeSettings MainWindow::currentScopeSettings() const {
    colorcore::scopes::ScopeSettings settings{};

    switch (scopeBinsCombo_->currentIndex()) {
    case 1:
        settings.histogramBins = 512U;
        break;
    case 2:
        settings.histogramBins = 1024U;
        break;
    case 0:
    default:
        settings.histogramBins = 256U;
        break;
    }

    settings.scale = scopeScaleCombo_->currentIndex() == 1 ? colorcore::scopes::ScopeScale::Logarithmic
                                                           : colorcore::scopes::ScopeScale::Linear;

    switch (scopeRefreshCombo_->currentIndex()) {
    case 1:
        settings.refreshMode = colorcore::scopes::ScopeRefreshMode::EverySecondFrame;
        break;
    case 2:
        settings.refreshMode = colorcore::scopes::ScopeRefreshMode::EveryFourthFrame;
        break;
    case 3:
        settings.refreshMode = colorcore::scopes::ScopeRefreshMode::Fixed10Fps;
        break;
    case 4:
        settings.refreshMode = colorcore::scopes::ScopeRefreshMode::Fixed5Fps;
        break;
    case 0:
    default:
        settings.refreshMode = colorcore::scopes::ScopeRefreshMode::EveryFrame;
        break;
    }

    switch (scopeAnalysisCombo_->currentIndex()) {
    case 1:
        settings.maximumAnalysisWidth = 320U;
        settings.maximumAnalysisHeight = 180U;
        break;
    case 2:
        settings.maximumAnalysisWidth = 160U;
        settings.maximumAnalysisHeight = 90U;
        break;
    case 0:
    default:
        settings.maximumAnalysisWidth = 640U;
        settings.maximumAnalysisHeight = 360U;
        break;
    }

    return settings;
}

colorcore::processing::ProcessingBackend MainWindow::currentProcessingBackend() const noexcept {
    return selectedProcessingBackend_;
}

bool MainWindow::shouldSubmitScopeRequest(const colorcore::scopes::ScopeSettings& settings) {
    ++scopeFrameCounter_;

    switch (settings.refreshMode) {
    case colorcore::scopes::ScopeRefreshMode::EverySecondFrame:
        if ((scopeFrameCounter_ - 1U) % 2U != 0U) {
            return false;
        }
        break;
    case colorcore::scopes::ScopeRefreshMode::EveryFourthFrame:
        if ((scopeFrameCounter_ - 1U) % 4U != 0U) {
            return false;
        }
        break;
    case colorcore::scopes::ScopeRefreshMode::Fixed10Fps:
    case colorcore::scopes::ScopeRefreshMode::Fixed5Fps: {
        const auto interval = refreshInterval(settings.refreshMode);
        const auto now = std::chrono::steady_clock::now();
        if (lastScopeSubmit_.time_since_epoch().count() != 0 && now - lastScopeSubmit_ < interval) {
            return false;
        }
        lastScopeSubmit_ = now;
        break;
    }
    case colorcore::scopes::ScopeRefreshMode::EveryFrame:
        break;
    }

    if (settings.refreshMode == colorcore::scopes::ScopeRefreshMode::EveryFrame ||
        settings.refreshMode == colorcore::scopes::ScopeRefreshMode::EverySecondFrame ||
        settings.refreshMode == colorcore::scopes::ScopeRefreshMode::EveryFourthFrame) {
        lastScopeSubmit_ = std::chrono::steady_clock::now();
    }

    return true;
}
