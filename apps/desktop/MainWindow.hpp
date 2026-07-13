#pragma once

#include "colorcore/diagnostics/Logger.hpp"
#include "colorcore/export/ExportManager.hpp"
#include "colorcore/media/ImageLoader.hpp"
#include "colorcore/media/ProxyManager.hpp"
#include "colorcore/media/VideoPlaybackSession.hpp"
#include "colorcore/processing/Frame.hpp"
#include "colorcore/processing/ProcessingBackend.hpp"
#include "colorcore/processing/ProcessingGraph.hpp"
#include "colorcore/processing/ProcessingParameters.hpp"
#include "colorcore/processing/ProcessingWorkspace.hpp"
#include "colorcore/scopes/ScopeTypes.hpp"
#include "colorcore/threading/ThreadPool.hpp"

#include <QImage>
#include <QMainWindow>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

class QLabel;
class QAction;
class QCheckBox;
class QComboBox;
class CurveEditorWidget;
class PreviewWidget;
class ScopePanelWidget;
class QString;
class QSlider;
class QTimer;

class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(colorcore::diagnostics::Logger& logger, QWidget* parent = nullptr);
    ~MainWindow() override;

private:
    struct ScopeRequest final {
        std::shared_ptr<const colorcore::processing::Frame> frame;
        std::shared_ptr<const colorcore::media::VideoFrame> videoFrame;
        colorcore::scopes::ScopeSettings settings;
        std::uint64_t generation = 0;
    };

    void createActions();
    void createLayout();
    void openImage();
    void openVideo();
    void openLut();
    void saveProcessedImage();
    void exportVideo();
    void cancelVideoExport();
    void showAbout();
    void showHardwareInformation();
    void showDiagnostics();
    void loadImage(const QString& filePath);
    void loadVideo(const QString& filePath);
    void openVideoSession(const std::filesystem::path& path, bool autoplay);
    void schedulePreviewRefresh();
    void applyProcessing();
    void installVideoFrameProcessor();
    void generateProxy();
    void cancelProxyGeneration();
    void deleteCurrentProxy();
    void relinkProxy();
    void useOriginalPreview();
    void useProxyPreview();
    void pollProxyGeneration();
    void pollVideoExport();
    void reopenSelectedPreview(bool resumePlayback);
    void playVideo();
    void pauseVideo();
    void stopVideo();
    void stepVideoFrame();
    void displayNextVideoFrame();
    void resetAllAdjustments();
    void setProcessingBackend(colorcore::processing::ProcessingBackend backend);
    void setControlsFromParameters();
    void showError(const colorcore::core::Error& error);
    void clearError();
    void updateImageInfo(const colorcore::media::LoadedImage& image);
    void updateVideoInfo(const colorcore::media::VideoStreamInfo& info);
    void updateVideoMetrics();
    void updateProxyInfo();
    void updateExportInfo();
    void updateAdjustmentLabels();
    void updateMemoryInfo();
    void requestScopeAnalysis(std::shared_ptr<const colorcore::processing::Frame> frame,
                              colorcore::scopes::ScopeSettings settings);
    void requestVideoScopeAnalysis(std::shared_ptr<const colorcore::media::VideoFrame> frame,
                                   colorcore::scopes::ScopeSettings settings);
    void scopeWorkerLoop(std::stop_token stopToken);
    [[nodiscard]] colorcore::scopes::ScopeSettings currentScopeSettings() const;
    [[nodiscard]] colorcore::processing::ProcessingBackend currentProcessingBackend() const noexcept;
    [[nodiscard]] bool shouldSubmitScopeRequest(const colorcore::scopes::ScopeSettings& settings);

    // Non-owning pointers; widgets are owned by Qt's parent hierarchy.
    PreviewWidget* previewWidget_ = nullptr;
    QLabel* imageInfoLabel_ = nullptr;
    QLabel* recentErrorLabel_ = nullptr;
    QLabel* exposureValueLabel_ = nullptr;
    QLabel* contrastValueLabel_ = nullptr;
    QLabel* saturationValueLabel_ = nullptr;
    QLabel* gammaValueLabel_ = nullptr;
    QLabel* memoryInfoLabel_ = nullptr;
    QLabel* lutInfoLabel_ = nullptr;
    QLabel* scopeInfoLabel_ = nullptr;
    QLabel* videoMetricsLabel_ = nullptr;
    QLabel* proxyInfoLabel_ = nullptr;
    QLabel* exportInfoLabel_ = nullptr;
    QLabel* imageExportQualityValueLabel_ = nullptr;
    QLabel* videoExportCrfValueLabel_ = nullptr;
    QLabel* videoExportBitrateValueLabel_ = nullptr;
    QAction* playVideoAction_ = nullptr;
    QAction* pauseVideoAction_ = nullptr;
    QAction* stopVideoAction_ = nullptr;
    QAction* stepVideoAction_ = nullptr;
    QAction* generateProxyAction_ = nullptr;
    QAction* cancelProxyAction_ = nullptr;
    QAction* deleteProxyAction_ = nullptr;
    QAction* relinkProxyAction_ = nullptr;
    QAction* useOriginalAction_ = nullptr;
    QAction* useProxyAction_ = nullptr;
    QAction* saveImageAction_ = nullptr;
    QAction* exportVideoAction_ = nullptr;
    QAction* cancelExportAction_ = nullptr;
    QAction* scalarBackendAction_ = nullptr;
    QAction* threadedBackendAction_ = nullptr;
    QAction* sseBackendAction_ = nullptr;
    QAction* avxBackendAction_ = nullptr;
    QAction* automaticBackendAction_ = nullptr;
    QCheckBox* loopVideoCheckBox_ = nullptr;
    QComboBox* processingBackendCombo_ = nullptr;
    QComboBox* proxyResolutionCombo_ = nullptr;
    QComboBox* imageExportResizeCombo_ = nullptr;
    QComboBox* videoExportResolutionCombo_ = nullptr;
    QComboBox* videoExportFrameRateCombo_ = nullptr;
    QCheckBox* lutCheckBox_ = nullptr;
    QSlider* lutStrengthSlider_ = nullptr;
    CurveEditorWidget* curveEditor_ = nullptr;
    QComboBox* curveChannelCombo_ = nullptr;
    ScopePanelWidget* scopePanel_ = nullptr;
    QComboBox* scopeBinsCombo_ = nullptr;
    QComboBox* scopeScaleCombo_ = nullptr;
    QComboBox* scopeRefreshCombo_ = nullptr;
    QComboBox* scopeAnalysisCombo_ = nullptr;
    QSlider* exposureSlider_ = nullptr;
    QSlider* contrastSlider_ = nullptr;
    QSlider* saturationSlider_ = nullptr;
    QSlider* gammaSlider_ = nullptr;
    QSlider* imageExportQualitySlider_ = nullptr;
    QSlider* videoExportCrfSlider_ = nullptr;
    QSlider* videoExportBitrateSlider_ = nullptr;
    QCheckBox* grayscaleCheckBox_ = nullptr;
    QCheckBox* comparisonCheckBox_ = nullptr;
    QTimer* previewRefreshTimer_ = nullptr;
    QTimer* videoFrameTimer_ = nullptr;
    QTimer* proxyProgressTimer_ = nullptr;
    QTimer* exportProgressTimer_ = nullptr;

    colorcore::diagnostics::Logger& logger_;
    colorcore::media::ImageLoader imageLoader_;
    colorcore::processing::ProcessingGraph processingGraph_;
    colorcore::processing::ProcessingParameters processingParameters_;
    colorcore::processing::ProcessingWorkspace processingWorkspace_;
    colorcore::processing::ProcessingBackend selectedProcessingBackend_ =
        colorcore::processing::ProcessingBackend::Automatic;
    colorcore::threading::ThreadPool previewThreadPool_;
    std::unique_ptr<colorcore::media::VideoPlaybackSession> videoSession_;
    std::unique_ptr<colorcore::media::ProxyGenerationJob> proxyJob_;
    std::unique_ptr<colorcore::exporting::VideoExportJob> videoExportJob_;
    colorcore::media::ProxySelection proxySelection_;
    std::chrono::microseconds lastVideoTimestamp_{};
    std::shared_ptr<const colorcore::processing::Frame> originalFrame_;
    QImage originalPreviewImage_;
    std::mutex scopeMutex_;
    std::condition_variable_any scopeCondition_;
    std::optional<ScopeRequest> pendingScopeRequest_;
    colorcore::threading::ThreadPool scopeThreadPool_;
    std::jthread scopeThread_;
    std::uint64_t latestScopeGeneration_ = 0;
    std::uint64_t scopeFrameCounter_ = 0;
    std::chrono::steady_clock::time_point lastScopeSubmit_{};
};
