#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QString>

namespace chem {
class DrawingView;

QJsonObject inspectApparatusKind(const QString& kind);

QJsonObject applyCanvasOperations(DrawingView* view, const QJsonObject& params, QString* error = nullptr);

QJsonObject autoConnectCanvasItems(DrawingView* view, const QJsonObject& params, QString* error = nullptr);

QJsonObject validateCanvas(DrawingView* view);

QJsonObject exportCanvas(DrawingView* view, const QJsonObject& params, const QString& rendererName,
                         QString* error = nullptr, QByteArray* outPngBytes = nullptr);
} // namespace chem
