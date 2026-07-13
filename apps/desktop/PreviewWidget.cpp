#include "PreviewWidget.hpp"

#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QRect>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {

constexpr double minimumZoom = 0.1;
constexpr double maximumZoom = 8.0;
constexpr double zoomStep = 1.25;

[[nodiscard]] int scaledDimension(int value, double zoomFactor) {
    const double scaled = static_cast<double>(value) * zoomFactor;
    const double bounded = std::clamp(scaled, 1.0, static_cast<double>(std::numeric_limits<int>::max()));
    return static_cast<int>(std::lround(bounded));
}

} // namespace

PreviewWidget::PreviewWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(320, 240);
    setAutoFillBackground(false);
}

void PreviewWidget::setImage(QImage image) {
    originalImage_ = image;
    image_ = std::move(image);
    fitToWindow_ = true;
    zoomFactor_ = 1.0;
    resetPan();
    update();
}

void PreviewWidget::setImages(QImage originalImage, QImage processedImage) {
    originalImage_ = std::move(originalImage);
    image_ = std::move(processedImage);
    update();
}

void PreviewWidget::clearImage() {
    originalImage_ = QImage();
    image_ = QImage();
    resetPan();
    update();
}

void PreviewWidget::setComparisonEnabled(bool enabled) {
    comparisonEnabled_ = enabled;
    update();
}

void PreviewWidget::setFitToWindow(bool enabled) {
    fitToWindow_ = enabled;
    if (fitToWindow_) {
        resetPan();
    }
    update();
}

void PreviewWidget::zoomIn() {
    applyZoom(zoomStep);
}

void PreviewWidget::zoomOut() {
    applyZoom(1.0 / zoomStep);
}

void PreviewWidget::resetZoom() {
    zoomFactor_ = 1.0;
    fitToWindow_ = false;
    resetPan();
    update();
}

bool PreviewWidget::hasImage() const noexcept {
    return !image_.isNull();
}

double PreviewWidget::zoomFactor() const noexcept {
    return zoomFactor_;
}

QSize PreviewWidget::sizeHint() const {
    return QSize(960, 540);
}

void PreviewWidget::mouseMoveEvent(QMouseEvent* event) {
    if (!panning_) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    const QPoint currentPosition = event->position().toPoint();
    panOffset_ += currentPosition - lastPanPosition_;
    lastPanPosition_ = currentPosition;
    update();
    event->accept();
}

void PreviewWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || image_.isNull() || fitToWindow_) {
        QWidget::mousePressEvent(event);
        return;
    }

    panning_ = true;
    lastPanPosition_ = event->position().toPoint();
    setCursor(Qt::ClosedHandCursor);
    event->accept();
}

void PreviewWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || !panning_) {
        QWidget::mouseReleaseEvent(event);
        return;
    }

    panning_ = false;
    unsetCursor();
    event->accept();
}

void PreviewWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);

    QPainter painter(this);
    painter.fillRect(rect(), QColor(20, 20, 20));

    if (image_.isNull()) {
        painter.setPen(QColor(190, 190, 190));
        painter.drawText(rect(), Qt::AlignCenter, tr("Open a PNG, JPEG, BMP, or TIFF image"));
        return;
    }

    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    if (comparisonEnabled_ && !originalImage_.isNull()) {
        const QRect leftRect(0, 0, width() / 2, height());
        const QRect rightRect(width() / 2, 0, width() - (width() / 2), height());
        painter.fillRect(leftRect.adjusted(0, 0, -1, 0), QColor(16, 16, 16));
        painter.fillRect(rightRect, QColor(24, 24, 24));
        drawImageCentered(painter, originalImage_, leftRect.adjusted(8, 8, -8, -8));
        drawImageCentered(painter, image_, rightRect.adjusted(8, 8, -8, -8));
        painter.setPen(QColor(70, 70, 70));
        painter.drawLine(width() / 2, 0, width() / 2, height());
        return;
    }

    drawImageCentered(painter, image_, rect());
}

void PreviewWidget::wheelEvent(QWheelEvent* event) {
    if (event->angleDelta().y() > 0) {
        zoomIn();
    } else {
        zoomOut();
    }
    event->accept();
}

void PreviewWidget::drawImageCentered(QPainter& painter, const QImage& image, const QRect& targetRect) const {
    if (image.isNull() || targetRect.isEmpty()) {
        return;
    }

    QSize drawSize;
    if (fitToWindow_) {
        drawSize = image.size().scaled(targetRect.size(), Qt::KeepAspectRatio);
    } else {
        drawSize = QSize(scaledDimension(image.width(), zoomFactor_), scaledDimension(image.height(), zoomFactor_));
    }

    const QPoint topLeft{targetRect.left() + ((targetRect.width() - drawSize.width()) / 2),
                         targetRect.top() + ((targetRect.height() - drawSize.height()) / 2)};

    const QPoint offset = fitToWindow_ ? QPoint{} : boundedPanOffset(drawSize, targetRect.size());
    painter.drawImage(QRect(topLeft + offset, drawSize), image);
}

QPoint PreviewWidget::boundedPanOffset(QSize drawSize, QSize targetSize) const {
    const int horizontalLimit = std::max(0, (drawSize.width() - targetSize.width()) / 2);
    const int verticalLimit = std::max(0, (drawSize.height() - targetSize.height()) / 2);

    return QPoint(std::clamp(panOffset_.x(), -horizontalLimit, horizontalLimit),
                  std::clamp(panOffset_.y(), -verticalLimit, verticalLimit));
}

QSize PreviewWidget::scaledImageSize() const {
    if (image_.isNull()) {
        return QSize();
    }

    if (fitToWindow_) {
        return image_.size().scaled(size(), Qt::KeepAspectRatio);
    }

    return QSize(scaledDimension(image_.width(), zoomFactor_), scaledDimension(image_.height(), zoomFactor_));
}

void PreviewWidget::applyZoom(double multiplier) {
    if (image_.isNull()) {
        return;
    }

    fitToWindow_ = false;
    zoomFactor_ = std::clamp(zoomFactor_ * multiplier, minimumZoom, maximumZoom);
    update();
}

void PreviewWidget::resetPan() {
    panning_ = false;
    panOffset_ = QPoint();
    lastPanPosition_ = QPoint();
    unsetCursor();
}
