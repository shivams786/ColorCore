#include "ScopePanelWidget.hpp"

#include <QColor>
#include <QImage>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRectF>
#include <QSizePolicy>
#include <QString>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace {

constexpr qreal panelSpacing = 8.0;
constexpr qreal labelHeight = 16.0;
constexpr int minimumWidgetHeight = 300;

[[nodiscard]] float clampUnit(float value) noexcept
{
    if (!std::isfinite(value)) {
        return 0.0F;
    }

    return std::clamp(value, 0.0F, 1.0F);
}

[[nodiscard]] float scaledCount(std::uint64_t value, std::uint64_t maximum, colorcore::scopes::ScopeScale scale)
{
    if (maximum == 0U) {
        return 0.0F;
    }

    if (scale == colorcore::scopes::ScopeScale::Logarithmic) {
        return static_cast<float>(std::log1p(static_cast<double>(value)) / std::log1p(static_cast<double>(maximum)));
    }

    return static_cast<float>(static_cast<double>(value) / static_cast<double>(maximum));
}

[[nodiscard]] std::uint64_t maxHistogramCount(const colorcore::scopes::Histogram& histogram)
{
    std::uint64_t maximum = 0U;
    for (const auto* channel : { &histogram.luminance, &histogram.red, &histogram.green, &histogram.blue }) {
        const auto channelMaximum = std::max_element(channel->begin(), channel->end());
        if (channelMaximum != channel->end()) {
            maximum = std::max(maximum, *channelMaximum);
        }
    }
    return maximum;
}

[[nodiscard]] QColor rasterColor(float intensity, std::uint32_t x, std::uint32_t width, bool rgbParade)
{
    const int value = static_cast<int>(std::lround(clampUnit(intensity) * 255.0F));
    if (!rgbParade) {
        return QColor(value, value, value);
    }

    const auto section = static_cast<std::uint32_t>(
        std::min<std::uint64_t>(2U, (static_cast<std::uint64_t>(x) * 3U) / std::max<std::uint32_t>(1U, width)));
    if (section == 0U) {
        return QColor(value, 0, 0);
    }
    if (section == 1U) {
        return QColor(0, value, 0);
    }
    return QColor(0, 0, value);
}

[[nodiscard]] QImage rasterToImage(const colorcore::scopes::ScopeRaster& raster, bool rgbParade)
{
    QImage image(
        static_cast<int>(raster.width),
        static_cast<int>(raster.height),
        QImage::Format_RGB32);
    image.fill(QColor(8, 8, 8));

    for (std::uint32_t y = 0; y < raster.height; ++y) {
        for (std::uint32_t x = 0; x < raster.width; ++x) {
            image.setPixelColor(
                static_cast<int>(x),
                static_cast<int>(y),
                rasterColor(raster.valueAt(x, y), x, raster.width, rgbParade));
        }
    }

    return image;
}

void drawPanelLabel(QPainter& painter, const QRectF& rect, const QString& label)
{
    painter.setPen(QColor(220, 220, 220));
    painter.drawText(rect.adjusted(4.0, 0.0, -4.0, 0.0), Qt::AlignLeft | Qt::AlignVCenter, label);
}

} // namespace

ScopePanelWidget::ScopePanelWidget(QWidget* parent)
    : QWidget(parent)
{
    setMinimumHeight(minimumWidgetHeight);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void ScopePanelWidget::setScopeResult(colorcore::scopes::ScopeResult result)
{
    result_ = std::move(result);
    update();
}

void ScopePanelWidget::clearScopes()
{
    result_.reset();
    update();
}

void ScopePanelWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillRect(rect(), QColor(14, 14, 14));

    const QRectF content = QRectF(rect()).adjusted(0.0, 0.0, -1.0, -1.0);
    if (!result_) {
        drawEmpty(painter, content);
        return;
    }

    const qreal panelHeight = (content.height() - (2.0 * panelSpacing)) / 3.0;
    QRectF histogramRect(content.left(), content.top(), content.width(), panelHeight);
    QRectF waveformRect(content.left(), histogramRect.bottom() + panelSpacing, content.width(), panelHeight);
    QRectF paradeRect(content.left(), waveformRect.bottom() + panelSpacing, content.width(), panelHeight);

    drawHistogram(painter, histogramRect, result_->histogram);
    drawRaster(painter, waveformRect, result_->waveform, false);
    drawRaster(painter, paradeRect, result_->rgbParade, true);
}

void ScopePanelWidget::drawEmpty(QPainter& painter, const QRectF& rect) const
{
    painter.setPen(QColor(160, 160, 160));
    painter.drawText(rect, Qt::AlignCenter, tr("No scopes"));
}

void ScopePanelWidget::drawHistogram(
    QPainter& painter,
    const QRectF& rect,
    const colorcore::scopes::Histogram& histogram) const
{
    painter.fillRect(rect, QColor(8, 8, 8));
    painter.setPen(QColor(54, 54, 54));
    painter.drawRect(rect);

    QRectF plotRect = rect.adjusted(4.0, labelHeight, -4.0, -4.0);
    drawPanelLabel(painter, QRectF(rect.left(), rect.top(), rect.width(), labelHeight), tr("Histogram"));

    const std::uint64_t maximum = maxHistogramCount(histogram);
    if (maximum == 0U || histogram.luminance.empty()) {
        return;
    }

    const auto drawChannel = [&](const std::vector<std::uint64_t>& bins, const QColor& color) {
        QPainterPath path;
        const qreal width = std::max<qreal>(1.0, plotRect.width());
        const qreal height = std::max<qreal>(1.0, plotRect.height());
        for (std::size_t index = 0; index < bins.size(); ++index) {
            const qreal x = plotRect.left()
                + ((static_cast<qreal>(index) / static_cast<qreal>(std::max<std::size_t>(std::size_t { 1U }, bins.size() - 1U))) * width);
            const float scaled = scaledCount(bins[index], maximum, result_->settings.scale);
            const qreal y = plotRect.bottom() - (static_cast<qreal>(scaled) * height);
            if (index == 0U) {
                path.moveTo(x, y);
            } else {
                path.lineTo(x, y);
            }
        }
        painter.setPen(QPen(color, 1.0));
        painter.drawPath(path);
    };

    drawChannel(histogram.red, QColor(230, 88, 88, 210));
    drawChannel(histogram.green, QColor(92, 205, 112, 210));
    drawChannel(histogram.blue, QColor(88, 140, 230, 210));
    drawChannel(histogram.luminance, QColor(240, 240, 240, 230));
}

void ScopePanelWidget::drawRaster(
    QPainter& painter,
    const QRectF& rect,
    const colorcore::scopes::ScopeRaster& raster,
    bool rgbParade) const
{
    painter.fillRect(rect, QColor(8, 8, 8));
    painter.setPen(QColor(54, 54, 54));
    painter.drawRect(rect);

    const QRectF imageRect = rect.adjusted(4.0, labelHeight, -4.0, -4.0);
    drawPanelLabel(
        painter,
        QRectF(rect.left(), rect.top(), rect.width(), labelHeight),
        rgbParade ? tr("RGB Parade") : tr("Waveform"));

    if (raster.width == 0U || raster.height == 0U || raster.intensity.empty()) {
        return;
    }

    const QImage image = rasterToImage(raster, rgbParade);
    painter.drawImage(imageRect, image);
}
