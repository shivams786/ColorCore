#pragma once

#include <QImage>
#include <QPoint>
#include <QWidget>

class QMouseEvent;
class QPaintEvent;
class QPainter;
class QRect;
class QWheelEvent;

class PreviewWidget final : public QWidget {
public:
    explicit PreviewWidget(QWidget* parent = nullptr);

    void setImage(QImage image);
    void setImages(QImage originalImage, QImage processedImage);
    void clearImage();
    void setComparisonEnabled(bool enabled);
    void setFitToWindow(bool enabled);
    void zoomIn();
    void zoomOut();
    void resetZoom();

    [[nodiscard]] bool hasImage() const noexcept;
    [[nodiscard]] double zoomFactor() const noexcept;
    [[nodiscard]] QSize sizeHint() const override;

protected:
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void drawImageCentered(QPainter& painter, const QImage& image, const QRect& targetRect) const;
    [[nodiscard]] QPoint boundedPanOffset(QSize drawSize, QSize targetSize) const;
    [[nodiscard]] QSize scaledImageSize() const;
    void applyZoom(double multiplier);
    void resetPan();

    QImage originalImage_;
    QImage image_;
    bool comparisonEnabled_ = false;
    bool fitToWindow_ = true;
    bool panning_ = false;
    double zoomFactor_ = 1.0;
    QPoint panOffset_;
    QPoint lastPanPosition_;
};
