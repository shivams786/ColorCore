#pragma once

#include "colorcore/scopes/ScopeTypes.hpp"

#include <QWidget>

#include <optional>

class QPaintEvent;
class QPainter;
class QRectF;

class ScopePanelWidget final : public QWidget {
public:
    explicit ScopePanelWidget(QWidget* parent = nullptr);

    void setScopeResult(colorcore::scopes::ScopeResult result);
    void clearScopes();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void drawEmpty(QPainter& painter, const QRectF& rect) const;
    void drawHistogram(QPainter& painter, const QRectF& rect, const colorcore::scopes::Histogram& histogram) const;
    void drawRaster(
        QPainter& painter,
        const QRectF& rect,
        const colorcore::scopes::ScopeRaster& raster,
        bool rgbParade) const;

    std::optional<colorcore::scopes::ScopeResult> result_;
};
