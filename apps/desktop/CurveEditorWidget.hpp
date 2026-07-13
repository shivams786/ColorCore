#pragma once

#include "colorcore/processing/CurveHistory.hpp"

#include <QWidget>

#include <functional>
#include <optional>

class QMouseEvent;
class QPaintEvent;

enum class CurveChannel {
    Master,
    Red,
    Green,
    Blue
};

class CurveEditorWidget final : public QWidget {
public:
    explicit CurveEditorWidget(QWidget* parent = nullptr);

    void setCurves(colorcore::processing::ColorCurves curves);
    [[nodiscard]] const colorcore::processing::ColorCurves& curves() const noexcept;
    void setChannel(CurveChannel channel);
    void setChangeCallback(std::function<void(const colorcore::processing::ColorCurves&)> callback);
    void resetCurrentCurve();
    void resetAllCurves();
    void undo();
    void redo();

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;

private:
    [[nodiscard]] colorcore::processing::Curve& activeCurve() noexcept;
    [[nodiscard]] const colorcore::processing::Curve& activeCurve() const noexcept;
    [[nodiscard]] QPointF pointToWidget(colorcore::processing::CurvePoint point) const;
    [[nodiscard]] colorcore::processing::CurvePoint widgetToPoint(QPointF point) const;
    [[nodiscard]] std::optional<std::size_t> pointNear(QPointF point) const;
    void commitAndNotify();
    void notify();

    colorcore::processing::ColorCurves curves_;
    colorcore::processing::CurveHistory history_;
    CurveChannel channel_ = CurveChannel::Master;
    std::function<void(const colorcore::processing::ColorCurves&)> onChanged_;
    std::optional<std::size_t> selectedPoint_;
};
