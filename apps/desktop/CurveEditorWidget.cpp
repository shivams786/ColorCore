#include "CurveEditorWidget.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QPointF>
#include <QRectF>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace {

constexpr int margin = 10;
constexpr double pointHitRadius = 9.0;

[[nodiscard]] QColor channelColor(CurveChannel channel)
{
    switch (channel) {
    case CurveChannel::Master:
        return QColor(230, 230, 230);
    case CurveChannel::Red:
        return QColor(220, 80, 80);
    case CurveChannel::Green:
        return QColor(80, 190, 110);
    case CurveChannel::Blue:
        return QColor(90, 130, 230);
    }

    return QColor(230, 230, 230);
}

} // namespace

CurveEditorWidget::CurveEditorWidget(QWidget* parent)
    : QWidget(parent)
    , history_(curves_)
{
    setMinimumSize(180, 150);
    setMouseTracking(true);
}

void CurveEditorWidget::setCurves(colorcore::processing::ColorCurves curves)
{
    curves_ = std::move(curves);
    history_ = colorcore::processing::CurveHistory(curves_);
    selectedPoint_.reset();
    update();
}

const colorcore::processing::ColorCurves& CurveEditorWidget::curves() const noexcept
{
    return curves_;
}

void CurveEditorWidget::setChannel(CurveChannel channel)
{
    channel_ = channel;
    selectedPoint_.reset();
    update();
}

void CurveEditorWidget::setChangeCallback(std::function<void(const colorcore::processing::ColorCurves&)> callback)
{
    onChanged_ = std::move(callback);
}

void CurveEditorWidget::resetCurrentCurve()
{
    activeCurve().reset();
    commitAndNotify();
}

void CurveEditorWidget::resetAllCurves()
{
    curves_.reset();
    commitAndNotify();
}

void CurveEditorWidget::undo()
{
    curves_ = history_.undo();
    notify();
    update();
}

void CurveEditorWidget::redo()
{
    curves_ = history_.redo();
    notify();
    update();
}

QSize CurveEditorWidget::sizeHint() const
{
    return QSize(240, 180);
}

void CurveEditorWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.fillRect(rect(), QColor(28, 28, 28));
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF plot = rect().adjusted(margin, margin, -margin, -margin);
    painter.setPen(QColor(70, 70, 70));
    painter.drawRect(plot);
    painter.drawLine(
        QPointF(plot.left(), plot.center().y()),
        QPointF(plot.right(), plot.center().y()));
    painter.drawLine(
        QPointF(plot.center().x(), plot.top()),
        QPointF(plot.center().x(), plot.bottom()));

    QPainterPath path;
    bool first = true;
    for (int index = 0; index <= 128; ++index) {
        const float x = static_cast<float>(index) / 128.0F;
        const QPointF point = pointToWidget(colorcore::processing::CurvePoint { x, activeCurve().evaluate(x) });
        if (first) {
            path.moveTo(point);
            first = false;
        } else {
            path.lineTo(point);
        }
    }

    painter.setPen(QPen(channelColor(channel_), 2.0));
    painter.drawPath(path);

    painter.setBrush(QColor(245, 245, 245));
    painter.setPen(QColor(20, 20, 20));
    for (const auto point : activeCurve().points()) {
        painter.drawEllipse(pointToWidget(point), 4.5, 4.5);
    }
}

void CurveEditorWidget::mousePressEvent(QMouseEvent* event)
{
    selectedPoint_ = pointNear(event->position());
    event->accept();
}

void CurveEditorWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!selectedPoint_) {
        return;
    }

    const auto point = widgetToPoint(event->position());
    if (!activeCurve().movePoint(*selectedPoint_, point)) {
        notify();
        update();
    }
    event->accept();
}

void CurveEditorWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (selectedPoint_) {
        history_.commit(curves_);
        selectedPoint_.reset();
    }
    event->accept();
}

void CurveEditorWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    const auto point = widgetToPoint(event->position());
    if (!activeCurve().addPoint(point)) {
        commitAndNotify();
    }
    event->accept();
}

colorcore::processing::Curve& CurveEditorWidget::activeCurve() noexcept
{
    switch (channel_) {
    case CurveChannel::Master:
        return curves_.master;
    case CurveChannel::Red:
        return curves_.red;
    case CurveChannel::Green:
        return curves_.green;
    case CurveChannel::Blue:
        return curves_.blue;
    }

    return curves_.master;
}

const colorcore::processing::Curve& CurveEditorWidget::activeCurve() const noexcept
{
    switch (channel_) {
    case CurveChannel::Master:
        return curves_.master;
    case CurveChannel::Red:
        return curves_.red;
    case CurveChannel::Green:
        return curves_.green;
    case CurveChannel::Blue:
        return curves_.blue;
    }

    return curves_.master;
}

QPointF CurveEditorWidget::pointToWidget(colorcore::processing::CurvePoint point) const
{
    const QRectF plot = rect().adjusted(margin, margin, -margin, -margin);
    return QPointF(
        plot.left() + (static_cast<double>(point.x) * plot.width()),
        plot.bottom() - (static_cast<double>(point.y) * plot.height()));
}

colorcore::processing::CurvePoint CurveEditorWidget::widgetToPoint(QPointF point) const
{
    const QRectF plot = rect().adjusted(margin, margin, -margin, -margin);
    const double x = (point.x() - plot.left()) / plot.width();
    const double y = (plot.bottom() - point.y()) / plot.height();
    return colorcore::processing::CurvePoint {
        static_cast<float>(std::clamp(x, 0.0, 1.0)),
        static_cast<float>(std::clamp(y, 0.0, 1.0))
    };
}

std::optional<std::size_t> CurveEditorWidget::pointNear(QPointF point) const
{
    const auto& points = activeCurve().points();
    for (std::size_t index = 0; index < points.size(); ++index) {
        const QPointF widgetPoint = pointToWidget(points[index]);
        const double dx = widgetPoint.x() - point.x();
        const double dy = widgetPoint.y() - point.y();
        if (std::sqrt((dx * dx) + (dy * dy)) <= pointHitRadius) {
            return index;
        }
    }

    return std::nullopt;
}

void CurveEditorWidget::commitAndNotify()
{
    history_.commit(curves_);
    notify();
    update();
}

void CurveEditorWidget::notify()
{
    if (onChanged_) {
        onChanged_(curves_);
    }
}
