#include "canvas_actions.h"
#include "ui/apparatus_library.h"
#include "ui/drawing.h"
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsScene>
#include <QImage>
#include <QJsonArray>
#include <QMetaObject>
#include <QPainterPath>
#include <QScopedValueRollback>
#include <QSet>
#include <QTemporaryFile>
#include <QUuid>
#include <QtMath>
#include <cmath>
#include <limits>

namespace chem {
namespace {
bool isKnownApparatusKind(const QString& kind) {
    if (findArtwork(kind))
        return true;
    static const QSet<QString> basics{
        QStringLiteral("arrow"), QStringLiteral("line"), QStringLiteral("label"),
        QStringLiteral("rectangle"), QStringLiteral("ellipse"),
    };
    if (basics.contains(kind))
        return true;
    for (const auto& def : apparatusDefinitions())
        if (def.id == kind)
            return true;
    return false;
}

bool applyItemProperties(DrawingView* view, DrawingItem* item, const QJsonObject& spec,
                         bool isCreate, QString* error) {
    if (!item) {
        if (error)
            *error = QStringLiteral("内部错误：空的图形对象");
        return false;
    }
    if (spec.contains(QStringLiteral("neckCount"))) {
        const int n = spec.value(QStringLiteral("neckCount")).toInt(-1);
        const auto avail = item->availableNeckCounts();
        if (!avail.contains(n) || !item->setNeckCount(n)) {
            if (error)
                *error = QStringLiteral("器材 %1 不支持口数 neckCount=%2").arg(item->kind).arg(n);
            return false;
        }
    }
    if (spec.contains(QStringLiteral("holeCount"))) {
        const int h = spec.value(QStringLiteral("holeCount")).toInt(-1);
        if (!item->setHoleCount(h)) {
            if (error)
                *error = QStringLiteral("器材 %1 不支持孔数 holeCount=%2").arg(item->kind).arg(h);
            return false;
        }
    }
    if (spec.contains(QStringLiteral("boreCount"))) {
        const int b = spec.value(QStringLiteral("boreCount")).toInt(-1);
        if (item->boreCount < 0 || !item->setBoreCount(b)) {
            if (error)
                *error = QStringLiteral("器材 %1 不支持塞孔数 boreCount=%2").arg(item->kind).arg(b);
            return false;
        }
    }
    if (spec.value(QStringLiteral("boreDiameters")).isObject()) {
        const auto diams = spec.value(QStringLiteral("boreDiameters")).toObject();
        for (auto it = diams.begin(); it != diams.end(); ++it) {
            if (!item->setBoreDiameter(it.key(), it.value().toDouble())) {
                if (error)
                    *error = QStringLiteral("无法设置孔 %1 直径").arg(it.key());
                return false;
            }
        }
    }
    if (spec.contains(QStringLiteral("flipX")) || spec.contains(QStringLiteral("flipY"))) {
        const bool fx = spec.contains(QStringLiteral("flipX"))
                            ? spec.value(QStringLiteral("flipX")).toBool()
                            : item->flipX;
        const bool fy = spec.contains(QStringLiteral("flipY"))
                            ? spec.value(QStringLiteral("flipY")).toBool()
                            : item->flipY;
        item->setFlipped(fx, fy);
    }
    if (spec.contains(QStringLiteral("steamEnabled")))
        item->setSteamEnabled(spec.value(QStringLiteral("steamEnabled")).toBool());

    if (spec.contains(QStringLiteral("liquidLevel")) || spec.contains(QStringLiteral("liquidColor")) ||
        spec.contains(QStringLiteral("liquidPhase2Color"))) {
        if (!item->supportsLiquid()) {
            if (error)
                *error = QStringLiteral("器材 %1 不支持动态液位设置").arg(item->kind);
            return false;
        }
        const double level = spec.contains(QStringLiteral("liquidLevel"))
                                 ? spec.value(QStringLiteral("liquidLevel")).toDouble()
                                 : (item->liquidLevel >= 0 ? item->liquidLevel : 0.5);
        QColor c1 = item->liquidColor.isValid() ? item->liquidColor : QColor(QStringLiteral("#DCF0F7"));
        if (spec.contains(QStringLiteral("liquidColor"))) {
            const QString s = spec.value(QStringLiteral("liquidColor")).toString();
            c1 = s.isEmpty() ? QColor(QStringLiteral("#DCF0F7")) : QColor(s);
            if (!c1.isValid()) {
                if (error)
                    *error = QStringLiteral("无效的颜色值 liquidColor: %1").arg(s);
                return false;
            }
        }
        QColor c2 = item->liquidPhase2Color;
        if (spec.contains(QStringLiteral("liquidPhase2Color"))) {
            const QString s = spec.value(QStringLiteral("liquidPhase2Color")).toString();
            if (s.isEmpty()) {
                c2 = QColor();
            } else {
                c2 = QColor(s);
                if (!c2.isValid()) {
                    if (error)
                        *error = QStringLiteral("无效的颜色值 liquidPhase2Color: %1").arg(s);
                    return false;
                }
            }
        }
        item->setLiquid(level, c1, c2);
    }

    if (spec.value(QStringLiteral("textOverrides")).isObject()) {
        const auto ov = spec.value(QStringLiteral("textOverrides")).toObject();
        for (auto it = ov.begin(); it != ov.end(); ++it)
            item->setTextOverride(it.key(), it.value().toString());
    }
    if (spec.contains(QStringLiteral("label"))) {
        const QString lbl = spec.value(QStringLiteral("label")).toString();
        if (item->kind == QLatin1String("label"))
            item->setTextContent(lbl);
        else
            item->label = lbl;
    }
    if (spec.contains(QStringLiteral("ink"))) {
        const QString s = spec.value(QStringLiteral("ink")).toString();
        const QColor color(s);
        if (!color.isValid()) {
            if (error)
                *error = QStringLiteral("无效的颜色值 ink: %1").arg(s);
            return false;
        }
        item->setInkColor(color);
    }
    if (spec.contains(QStringLiteral("probeAttenuation"))) {
        const int att = spec.value(QStringLiteral("probeAttenuation")).toInt(10);
        item->probeAttenuation = qBound(1, att, 1000);
        item->update();
    }
    if (spec.contains(QStringLiteral("scale"))) {
        const double sc = spec.value(QStringLiteral("scale")).toDouble(1.0);
        if (!std::isfinite(sc) || sc <= 0) {
            if (error)
                *error = QStringLiteral("无效缩放倍数 scale");
            return false;
        }
        item->setScale(qBound(minimumApparatusScale, sc, maximumApparatusScale));
    }
    if (spec.contains(QStringLiteral("rotation"))) {
        const double rot = spec.value(QStringLiteral("rotation")).toDouble(0.0);
        if (!std::isfinite(rot)) {
            if (error)
                *error = QStringLiteral("无效旋转角度 rotation");
            return false;
        }
        item->setRotation(rot);
    }
    double sx = spec.contains(QStringLiteral("stretchX")) ? spec.value(QStringLiteral("stretchX")).toDouble(item->stretchX) : item->stretchX;
    double sy = spec.contains(QStringLiteral("stretchY")) ? spec.value(QStringLiteral("stretchY")).toDouble(item->stretchY) : item->stretchY;
    if (spec.contains(QStringLiteral("w")) && item->size.width() > 1e-6 && item->scale() > 1e-6) {
        const double targetW = spec.value(QStringLiteral("w")).toDouble();
        if (std::isfinite(targetW) && targetW > 0)
            sx = targetW / (item->size.width() * item->scale());
    }
    if (spec.contains(QStringLiteral("h")) && item->size.height() > 1e-6 && item->scale() > 1e-6) {
        const double targetH = spec.value(QStringLiteral("h")).toDouble();
        if (std::isfinite(targetH) && targetH > 0)
            sy = targetH / (item->size.height() * item->scale());
    }
    if (sx != item->stretchX || sy != item->stretchY)
        item->setStretch(qBound(0.05, sx, 20.0), qBound(0.05, sy, 20.0));

    if (!isCreate) {
        double nx = spec.contains(QStringLiteral("x")) ? spec.value(QStringLiteral("x")).toDouble(item->pos().x()) : item->pos().x();
        double ny = spec.contains(QStringLiteral("y")) ? spec.value(QStringLiteral("y")).toDouble(item->pos().y()) : item->pos().y();
        if (spec.contains(QStringLiteral("dx")))
            nx += spec.value(QStringLiteral("dx")).toDouble();
        if (spec.contains(QStringLiteral("dy")))
            ny += spec.value(QStringLiteral("dy")).toDouble();
        if (!std::isfinite(nx) || !std::isfinite(ny)) {
            if (error)
                *error = QStringLiteral("无效坐标 x/y");
            return false;
        }
        item->setPos(nx, ny);
    }
    if (spec.contains(QStringLiteral("z")))
        item->setZValue(spec.value(QStringLiteral("z")).toDouble(item->zValue()));

    if (view && view->scene() && !isCreate) {
        if (spec.contains(QStringLiteral("neckCount")) || spec.contains(QStringLiteral("holeCount")) ||
            spec.contains(QStringLiteral("boreCount"))) {
            // Remove any connections referencing ports removed by variant switch.
            const auto currentState = view->inspectScene(true, false);
            for (const auto& cVal : currentState.value(QStringLiteral("connections")).toArray()) {
                const auto co = cVal.toObject();
                const QString fid = co.value(QStringLiteral("from")).toString();
                const QString fp = co.value(QStringLiteral("fromPort")).toString();
                const QString tid = co.value(QStringLiteral("to")).toString();
                const QString tp = co.value(QStringLiteral("toPort")).toString();
                if ((fid == item->id && !item->ports.contains(fp)) ||
                    (tid == item->id && !item->ports.contains(tp))) {
                    view->disconnectMatching(co.value(QStringLiteral("id")).toString());
                }
            }
        }
        view->updateConnections(item);
    }
    item->update();
    return true;
}

DrawingView::ConnectionMode parseConnectionMode(const QString& mode) {
    if (mode.compare(QLatin1String("hose"), Qt::CaseInsensitive) == 0)
        return DrawingView::ConnectionMode::Hose;
    if (mode.compare(QLatin1String("assembly"), Qt::CaseInsensitive) == 0)
        return DrawingView::ConnectionMode::Assembly;
    return DrawingView::ConnectionMode::Automatic;
}
} // namespace

QJsonObject inspectApparatusKind(const QString& kind) {
    if (!isKnownApparatusKind(kind)) {
        return {
            {"found", false},
            {"error", QStringLiteral("未知器材标识: %1").arg(kind)},
        };
    }
    const auto* art = findArtwork(kind);
    ApparatusDefinition def;
    for (const auto& d : apparatusDefinitions()) {
        if (d.id == kind) {
            def = d;
            break;
        }
    }
    DrawingItem item(kind);
    QJsonObject portsJson;
    for (auto it = item.ports.cbegin(); it != item.ports.cend(); ++it) {
        const QString& p = it.key();
        const QPointF n = it.value();
        const QPointF dir = item.portDirections.value(p, {0, -1});
        portsJson[p] = QJsonObject{
            {"normalized", QJsonArray{n.x(), n.y()}},
            {"local", QJsonArray{n.x() * item.size.width(), n.y() * item.size.height()}},
            {"direction", QJsonArray{dir.x(), dir.y()}},
            {"type", item.portTypes.value(p)},
            {"diameter", item.portDiameter(p)},
            {"depth", item.portDepth(p)},
            {"hasSegment", item.portSegments.contains(p)},
            {"flexible", item.isFlexiblePort(p)},
        };
    }
    QJsonArray neckCounts;
    for (const int n : item.availableNeckCounts()) neckCounts.append(n);
    QJsonArray holeCounts;
    for (const int h : item.availableHoleCounts()) holeCounts.append(h);
    QJsonArray textFields;
    QJsonObject defaultTextValues;
    for (const auto& f : item.availableTextFields()) {
        textFields.append(f);
        defaultTextValues[f] = item.textFieldValue(f);
    }
    const QPointF pivot = art ? art->pivot : QPointF(0.5, 0.5);
    return {
        {"found", true},
        {"id", kind},
        {"name", art ? art->name : (!def.name.isEmpty() ? def.name : kind)},
        {"domain", art ? art->domain : def.domain},
        {"category", art ? art->category : def.category},
        {"search", art ? art->search : def.search},
        {"catalogVisible", art ? art->catalogVisible : def.catalogVisible},
        {"size", QJsonObject{{"w", item.size.width()}, {"h", item.size.height()}}},
        {"pivot", QJsonArray{pivot.x(), pivot.y()}},
        {"ports", portsJson},
        {"availableNeckCounts", neckCounts},
        {"availableHoleCounts", holeCounts},
        {"supportsBore", item.boreCount >= 0},
        {"defaultBoreCount", item.boreCount},
        {"supportsLiquid", item.supportsLiquid()},
        {"supportsSteam", item.supportsSteam()},
        {"availableTextFields", textFields},
        {"defaultTextValues", defaultTextValues},
    };
}

QJsonObject applyCanvasOperations(DrawingView* view, const QJsonObject& params, QString* error) {
    if (!view || !view->scene()) {
        if (error)
            *error = QStringLiteral("画布视图不可用");
        return {};
    }
    const QJsonArray ops = params.value(QStringLiteral("operations")).toArray();
    const bool atomic = params.value(QStringLiteral("atomic")).toBool(true);
    const bool clearFirst = params.value(QStringLiteral("clearFirst")).toBool(false);
    const bool fitView = params.value(QStringLiteral("fitView")).toBool(false);

    QString lastSignalError;
    const QMetaObject::Connection errConn =
        QObject::connect(view, &DrawingView::operationFailed, view,
                         [&lastSignalError](const QString& msg) { lastSignalError = msg; });

    const QJsonArray before = view->state();
    const bool prevSuppress = view->suppressCommits();
    const QVariant prevPrecise = view->scene()->property("precise");
    view->setSuppressCommits(true);
    view->scene()->setProperty("precise", true);

    auto cleanupGuard = [&]() {
        view->scene()->setProperty("precise", prevPrecise);
        view->setSuppressCommits(prevSuppress);
        QObject::disconnect(errConn);
    };

    if (clearFirst)
        view->restore(QJsonArray{});

    QJsonArray createdIds;
    QJsonArray warnings;
    int appliedCount = 0;

    for (int i = 0; i < ops.size(); ++i) {
        const QJsonObject op = ops.at(i).toObject();
        const QString type = op.value(QStringLiteral("op")).toString().trimmed();
        lastSignalError.clear();
        QString opError;
        bool ok = true;

        if (type == QLatin1String("add_apparatus")) {
            const QString kind = op.value(QStringLiteral("kind")).toString().trimmed();
            if (!isKnownApparatusKind(kind)) {
                ok = false;
                opError = QStringLiteral("未知器材 kind: %1").arg(kind);
            } else {
                const QString requestedId = op.value(QStringLiteral("id")).toString().trimmed();
                if (!requestedId.isEmpty() && view->findItem(requestedId)) {
                    ok = false;
                    opError = QStringLiteral("ID 已存在: %1").arg(requestedId);
                } else {
                    const double x = op.value(QStringLiteral("x")).toDouble(0.0);
                    const double y = op.value(QStringLiteral("y")).toDouble(0.0);
                    if (!std::isfinite(x) || !std::isfinite(y)) {
                        ok = false;
                        opError = QStringLiteral("无效坐标 x/y");
                    } else {
                        auto* item = new DrawingItem(kind);
                        if (!requestedId.isEmpty())
                            item->id = requestedId;
                        view->scene()->clearSelection();
                        view->scene()->addItem(item);
                        item->setPos(x, y);
                        if (!applyItemProperties(view, item, op, true, &opError)) {
                            ok = false;
                        } else {
                            createdIds.append(item->id);
                        }
                        view->scene()->clearSelection();
                    }
                }
            }
        } else if (type == QLatin1String("add_text")) {
            const QString text = op.value(QStringLiteral("text")).toString();
            const double x = op.value(QStringLiteral("x")).toDouble(0.0);
            const double y = op.value(QStringLiteral("y")).toDouble(0.0);
            const QString requestedId = op.value(QStringLiteral("id")).toString().trimmed();
            if (!requestedId.isEmpty() && view->findItem(requestedId)) {
                ok = false;
                opError = QStringLiteral("ID 已存在: %1").arg(requestedId);
            } else if (!view->addText(text, QPointF(x, y))) {
                ok = false;
                opError = lastSignalError.isEmpty() ? QStringLiteral("插入文字失败") : lastSignalError;
            } else {
                DrawingItem* created = nullptr;
                for (auto* sel : view->scene()->selectedItems())
                    if (auto* d = dynamic_cast<DrawingItem*>(sel))
                        created = d;
                if (created) {
                    if (!requestedId.isEmpty())
                        created->id = requestedId;
                    if (!applyItemProperties(view, created, op, true, &opError))
                        ok = false;
                    else
                        createdIds.append(created->id);
                }
                view->scene()->clearSelection();
            }
        } else if (type == QLatin1String("add_image")) {
            const QString path = op.value(QStringLiteral("path")).toString();
            const double x = op.value(QStringLiteral("x")).toDouble(0.0);
            const double y = op.value(QStringLiteral("y")).toDouble(0.0);
            const QString requestedId = op.value(QStringLiteral("id")).toString().trimmed();
            if (!requestedId.isEmpty() && view->findItem(requestedId)) {
                ok = false;
                opError = QStringLiteral("ID 已存在: %1").arg(requestedId);
            } else if (!QFileInfo::exists(path)) {
                ok = false;
                opError = QStringLiteral("图片文件不存在: %1").arg(path);
            } else if (!view->addImage(path, QPointF(x, y))) {
                ok = false;
                opError = lastSignalError.isEmpty() ? QStringLiteral("插入图片失败") : lastSignalError;
            } else {
                DrawingItem* created = nullptr;
                for (auto* sel : view->scene()->selectedItems())
                    if (auto* d = dynamic_cast<DrawingItem*>(sel))
                        created = d;
                if (created) {
                    if (!requestedId.isEmpty())
                        created->id = requestedId;
                    if (!applyItemProperties(view, created, op, true, &opError))
                        ok = false;
                    else
                        createdIds.append(created->id);
                }
                view->scene()->clearSelection();
            }
        } else if (type == QLatin1String("update_item")) {
            const QString id = op.value(QStringLiteral("id")).toString();
            auto* item = view->findItem(id);
            if (!item) {
                ok = false;
                opError = QStringLiteral("未找到器材: %1").arg(id);
            } else {
                ok = applyItemProperties(view, item, op, false, &opError);
            }
        } else if (type == QLatin1String("move_flexible_port")) {
            const QString id = op.value(QStringLiteral("id")).toString();
            const QString port = op.value(QStringLiteral("port")).toString();
            auto* item = view->findItem(id);
            if (!item || !item->isFlexiblePort(port)) {
                ok = false;
                opError = QStringLiteral("未找到柔性端点 %1.%2").arg(id, port);
            } else {
                const QPointF pos(op.value(QStringLiteral("x")).toDouble(),
                                  op.value(QStringLiteral("y")).toDouble());
                const QPointF dir(op.value(QStringLiteral("dirX")).toDouble(0.0),
                                  op.value(QStringLiteral("dirY")).toDouble(0.0));
                if (!std::isfinite(pos.x()) || !std::isfinite(pos.y())) {
                    ok = false;
                    opError = QStringLiteral("无效端点坐标");
                } else {
                    item->moveFlexiblePort(port, pos, dir);
                    view->updateConnections(item);
                }
            }
        } else if (type == QLatin1String("set_custom_port")) {
            const QString id = op.value(QStringLiteral("id")).toString();
            const QString port = op.value(QStringLiteral("port")).toString();
            auto* item = view->findItem(id);
            if (!item || port.isEmpty()) {
                ok = false;
                opError = QStringLiteral("未找到器材 %1 或接口名无效").arg(id);
            } else {
                const QPointF pt(op.value(QStringLiteral("x")).toDouble(0.5),
                                 op.value(QStringLiteral("y")).toDouble(0.5));
                const QPointF dir(op.value(QStringLiteral("dirX")).toDouble(0.0),
                                  op.value(QStringLiteral("dirY")).toDouble(-1.0));
                view->setPort(id, port, pt, dir);
            }
        } else if (type == QLatin1String("connect")) {
            const QString from = op.value(QStringLiteral("from")).toString();
            const QString fromPort = op.value(QStringLiteral("fromPort")).toString();
            const QString to = op.value(QStringLiteral("to")).toString();
            const QString toPort = op.value(QStringLiteral("toPort")).toString();
            const QString moveHint = op.value(QStringLiteral("move")).toString();
            const auto cmode = parseConnectionMode(op.value(QStringLiteral("mode")).toString());
            view->scene()->clearSelection();
            if (moveHint == QLatin1String("from")) {
                if (auto* s = view->findItem(from))
                    s->setSelected(true);
            } else if (moveHint == QLatin1String("to")) {
                if (auto* d = view->findItem(to))
                    d->setSelected(true);
            }
            if (!view->connectItems(from, fromPort, to, toPort, cmode)) {
                ok = false;
                opError = lastSignalError.isEmpty()
                              ? QStringLiteral("连接失败: %1.%2 -> %3.%4").arg(from, fromPort, to, toPort)
                              : lastSignalError;
            } else if (op.contains(QStringLiteral("insertionDepth"))) {
                const double depth = op.value(QStringLiteral("insertionDepth")).toDouble(-1.0);
                if (depth >= 0.0) {
                    auto applyDepth = [&](const QString& candidateId) -> bool {
                        auto* cand = view->findItem(candidateId);
                        if (!cand)
                            return false;
                        view->scene()->clearSelection();
                        cand->setSelected(true);
                        if (view->selectionInsertionDepth() < 0.0)
                            return false;
                        lastSignalError.clear();
                        view->setSelectionInsertionDepth(depth);
                        return lastSignalError.isEmpty();
                    };
                    if (!applyDepth(from) && !applyDepth(to) && !lastSignalError.isEmpty()) {
                        ok = false;
                        opError = lastSignalError;
                    }
                }
            }
            view->scene()->clearSelection();
        } else if (type == QLatin1String("disconnect")) {
            view->disconnectMatching(op.value(QStringLiteral("connectionId")).toString(),
                                     op.value(QStringLiteral("from")).toString(),
                                     op.value(QStringLiteral("fromPort")).toString(),
                                     op.value(QStringLiteral("to")).toString(),
                                     op.value(QStringLiteral("toPort")).toString(),
                                     op.value(QStringLiteral("itemId")).toString());
        } else if (type == QLatin1String("delete_items")) {
            const QJsonArray ids = op.value(QStringLiteral("ids")).toArray();
            view->scene()->clearSelection();
            for (const auto& idVal : ids) {
                const QString id = idVal.toString();
                if (auto* item = view->findItem(id)) {
                    view->disconnectMatching(QString(), QString(), QString(), QString(), QString(), id);
                    delete item;
                }
            }
            view->updateConnections();
        } else if (type == QLatin1String("align")) {
            const QJsonArray ids = op.value(QStringLiteral("ids")).toArray();
            const QString alignment = op.value(QStringLiteral("alignment")).toString().toLower();
            view->scene()->clearSelection();
            for (const auto& idVal : ids)
                if (auto* item = view->findItem(idVal.toString()))
                    item->setSelected(true);
            Qt::Alignment flag = Qt::AlignHCenter;
            if (alignment == QLatin1String("left")) flag = Qt::AlignLeft;
            else if (alignment == QLatin1String("right")) flag = Qt::AlignRight;
            else if (alignment == QLatin1String("top")) flag = Qt::AlignTop;
            else if (alignment == QLatin1String("bottom")) flag = Qt::AlignBottom;
            else if (alignment == QLatin1String("vcenter")) flag = Qt::AlignVCenter;
            else if (alignment == QLatin1String("hcenter")) flag = Qt::AlignHCenter;
            else {
                ok = false;
                opError = QStringLiteral("未知对齐方式: %1").arg(alignment);
            }
            if (ok) {
                view->alignItems(flag);
                view->updateConnections();
            }
            view->scene()->clearSelection();
        } else if (type == QLatin1String("distribute")) {
            const QJsonArray ids = op.value(QStringLiteral("ids")).toArray();
            const bool horizontal = op.value(QStringLiteral("axis")).toString(QStringLiteral("horizontal")) !=
                                    QLatin1String("vertical");
            view->scene()->clearSelection();
            for (const auto& idVal : ids)
                if (auto* item = view->findItem(idVal.toString()))
                    item->setSelected(true);
            view->distributeSelection(horizontal);
            view->updateConnections();
            view->scene()->clearSelection();
        } else if (type == QLatin1String("arrange")) {
            const QJsonArray ids = op.value(QStringLiteral("ids")).toArray();
            const bool front = op.value(QStringLiteral("order")).toString(QStringLiteral("front")) !=
                               QLatin1String("back");
            view->scene()->clearSelection();
            for (const auto& idVal : ids)
                if (auto* item = view->findItem(idVal.toString()))
                    item->setSelected(true);
            view->arrangeSelection(front);
            view->scene()->clearSelection();
        } else if (type == QLatin1String("auto_connect")) {
            const QString fromId = op.value(QStringLiteral("from")).toString();
            const QString toId = op.value(QStringLiteral("to")).toString();
            const DrawingView::ConnectionMode cmode = parseConnectionMode(op.value(QStringLiteral("mode")).toString());
            auto* a = view->findItem(fromId);
            auto* b = view->findItem(toId);
            if (!a || !b || a == b) {
                ok = false;
                opError = QStringLiteral("auto_connect 需要两个不同的有效器材 ID");
            } else {
                const QJsonObject check = view->checkConnection(fromId, {}, toId, {}, cmode);
                const QJsonArray pairs = check.value(QStringLiteral("compatiblePairs")).toArray();
                if (pairs.isEmpty()) {
                    ok = false;
                    opError = check.value(QStringLiteral("reason")).toString(QStringLiteral("没有可用的兼容空闲端口"));
                } else {
                    QJsonObject best;
                    double bestScore = std::numeric_limits<double>::max();
                    for (const auto& pv : pairs) {
                        const QJsonObject p = pv.toObject();
                        const QString fp = p.value(QStringLiteral("fromPort")).toString();
                        const QString tp = p.value(QStringLiteral("toPort")).toString();
                        const QString mode = p.value(QStringLiteral("mode")).toString();
                        const bool isRigid = (mode == QLatin1String("joint") || mode == QLatin1String("insertion") ||
                                              mode == QLatin1String("support") || mode == QLatin1String("contact"));
                        const double dist = QLineF(a->portPosition(fp), b->portPosition(tp)).length();
                        const double score = dist + ((cmode != DrawingView::ConnectionMode::Hose && !isRigid) ? 10000.0 : 0.0);
                        if (score < bestScore) {
                            bestScore = score;
                            best = p;
                        }
                    }
                    const QString fp = best.value(QStringLiteral("fromPort")).toString();
                    const QString tp = best.value(QStringLiteral("toPort")).toString();
                    if (!view->connectItems(fromId, fp, toId, tp, cmode)) {
                        ok = false;
                        opError = lastSignalError.isEmpty() ? QStringLiteral("自动连接失败") : lastSignalError;
                    }
                }
            }
        } else if (type == QLatin1String("duplicate")) {
            const QJsonArray ids = op.value(QStringLiteral("ids")).toArray();
            const double dx = op.value(QStringLiteral("dx")).toDouble(20.0);
            const double dy = op.value(QStringLiteral("dy")).toDouble(20.0);
            view->scene()->clearSelection();
            QMap<QString, QString> idMap;
            QVector<DrawingItem*> clones;
            for (const auto& idVal : ids) {
                auto* src = view->findItem(idVal.toString());
                if (!src) continue;
                auto* copy = DrawingItem::fromJson(src->json());
                copy->id = QUuid::createUuid().toString(QUuid::WithoutBraces);
                idMap[src->id] = copy->id;
                view->scene()->addItem(copy);
                copy->moveBy(dx, dy);
                clones.append(copy);
                createdIds.append(copy->id);
            }
            if (clones.isEmpty()) {
                ok = false;
                opError = QStringLiteral("duplicate 未找到可复制的器材 ID");
            } else {
                const QJsonArray currentState = view->state();
                for (const auto& val : currentState) {
                    const QJsonObject lo = val.toObject();
                    if (lo.value(QStringLiteral("kind")).toString() != QLatin1String("connection"))
                        continue;
                    const QString nf = idMap.value(lo.value(QStringLiteral("from")).toString());
                    const QString nt = idMap.value(lo.value(QStringLiteral("to")).toString());
                    if (!nf.isEmpty() && !nt.isEmpty()) {
                        view->connectItems(nf, lo.value(QStringLiteral("fromPort")).toString(),
                                           nt, lo.value(QStringLiteral("toPort")).toString(),
                                           parseConnectionMode(lo.value(QStringLiteral("mode")).toString()));
                    }
                }
            }
        } else if (type == QLatin1String("set_z_relative")) {
            auto* item = view->findItem(op.value(QStringLiteral("id")).toString());
            auto* ref = view->findItem(op.value(QStringLiteral("relativeTo")).toString());
            if (!item || !ref) {
                ok = false;
                opError = QStringLiteral("set_z_relative 未找到指定器材");
            } else {
                const bool above = op.value(QStringLiteral("position")).toString(QStringLiteral("above")) !=
                                   QLatin1String("below");
                item->setZValue(ref->zValue() + (above ? 0.5 : -0.5));
            }
        } else if (type == QLatin1String("fit_view")) {
            view->fitCanvas();
        } else {
            ok = false;
            opError = QStringLiteral("不支持的操作类型 op: %1").arg(type);
        }

        if (!ok) {
            const QString formatted = QStringLiteral("operations[%1] (%2): %3").arg(i).arg(type, opError);
            if (atomic) {
                view->restore(before);
                cleanupGuard();
                if (error)
                    *error = formatted;
                return {};
            }
            warnings.append(formatted);
        } else {
            ++appliedCount;
        }
    }

    view->scene()->clearSelection();
    view->updateConnections();
    if (fitView)
        view->fitCanvas();

    view->scene()->setProperty("precise", prevPrecise);
    view->setSuppressCommits(false);
    view->commitSnapshot(before, QStringLiteral("MCP 编辑画布"));
    view->setSuppressCommits(prevSuppress);
    QObject::disconnect(errConn);

    const QJsonObject summary = view->inspectScene(false, false);
    return {
        {"appliedCount", appliedCount},
        {"createdIds", createdIds},
        {"warnings", warnings},
        {"bounds", summary.value(QStringLiteral("bounds"))},
        {"itemCount", summary.value(QStringLiteral("itemCount"))},
        {"connectionCount", summary.value(QStringLiteral("connectionCount"))},
    };
}

QJsonObject autoConnectCanvasItems(DrawingView* view, const QJsonObject& params, QString* error) {
    if (!view || !view->scene()) {
        if (error) *error = QStringLiteral("画布视图不可用");
        return {};
    }
    QJsonArray pairs = params.value(QStringLiteral("pairs")).toArray();
    if (pairs.isEmpty()) {
        const QString fromId = params.value(QStringLiteral("from")).toString();
        const QString toId = params.value(QStringLiteral("to")).toString();
        if (fromId.isEmpty() || toId.isEmpty()) {
            if (error) *error = QStringLiteral("请提供 from/to 或 pairs 列表");
            return {};
        }
        pairs.append(QJsonObject{
            {"from", fromId},
            {"to", toId},
            {"mode", params.value(QStringLiteral("mode")).toString(QStringLiteral("automatic"))},
        });
    }
    QJsonArray ops;
    for (const auto& pv : pairs) {
        QJsonObject op = pv.toObject();
        op[QStringLiteral("op")] = QStringLiteral("auto_connect");
        ops.append(op);
    }
    QJsonObject batch{
        {"operations", ops},
        {"atomic", params.value(QStringLiteral("atomic")).toBool(true)},
        {"fitView", params.value(QStringLiteral("fitView")).toBool(false)},
    };
    return applyCanvasOperations(view, batch, error);
}

QJsonObject validateCanvas(DrawingView* view) {
    if (!view || !view->scene())
        return {{"valid", false}, {"issueCount", 1}, {"issues", QJsonArray{}}};
    const QJsonObject inspected = view->inspectScene(true, false);
    const QJsonArray items = inspected.value(QStringLiteral("items")).toArray();
    const QJsonArray connections = inspected.value(QStringLiteral("connections")).toArray();

    // Build connected component map so rigid assemblies aren't flagged as collisions.
    QMap<QString, QString> parent;
    for (const auto& iv : items) {
        const QString id = iv.toObject().value(QStringLiteral("id")).toString();
        parent[id] = id;
    }
    auto findRoot = [&parent](QString x) {
        while (parent.value(x) != x) {
            x = parent.value(x);
        }
        return x;
    };
    for (const auto& cv : connections) {
        const QJsonObject c = cv.toObject();
        const QString mode = c.value(QStringLiteral("mode")).toString();
        if (mode == QLatin1String("joint") || mode == QLatin1String("insertion") ||
            mode == QLatin1String("support") || mode == QLatin1String("contact")) {
            const QString ra = findRoot(c.value(QStringLiteral("from")).toString());
            const QString rb = findRoot(c.value(QStringLiteral("to")).toString());
            if (!ra.isEmpty() && !rb.isEmpty() && ra != rb)
                parent[ra] = rb;
        }
    }

    QJsonArray issues;
    QVector<DrawingItem*> shapes;
    for (auto* obj : view->scene()->items()) {
        if (auto* d = dynamic_cast<DrawingItem*>(obj))
            shapes.append(d);
    }

    // 1. Check unconnected fluid/joint ports (info-level warnings)
    for (const auto& iv : items) {
        const QJsonObject itObj = iv.toObject();
        const QString id = itObj.value(QStringLiteral("id")).toString();
        const QString kind = itObj.value(QStringLiteral("kind")).toString();
        const double scale = itObj.value(QStringLiteral("scale")).toDouble(1.0);
        if (scale < 0.25 || scale > 4.0) {
            issues.append(QJsonObject{
                {"severity", QStringLiteral("warning")},
                {"code", QStringLiteral("extreme_scale")},
                {"itemId", id},
                {"message", QStringLiteral("器材 %1 (%2) 缩放比例偏离常规 (%3)").arg(id, kind).arg(scale)},
            });
        }
        const QJsonObject ports = itObj.value(QStringLiteral("ports")).toObject();
        for (auto pit = ports.begin(); pit != ports.end(); ++pit) {
            const QJsonObject po = pit.value().toObject();
            const QString pt = po.value(QStringLiteral("type")).toString();
            const bool occ = po.value(QStringLiteral("occupied")).toBool(false);
            if (!occ && (pt == QLatin1String("glass-female") || pt == QLatin1String("glass-male") ||
                         pt == QLatin1String("coolant") || pt == QLatin1String("hose"))) {
                issues.append(QJsonObject{
                    {"severity", QStringLiteral("info")},
                    {"code", QStringLiteral("unconnected_port")},
                    {"itemId", id},
                    {"port", pit.key()},
                    {"portType", pt},
                    {"message", QStringLiteral("器材 %1 的 %2 接口 (%3) 尚未连接").arg(id, pit.key(), pt)},
                });
            }
        }
    }

    // 2. Check significant unintended overlap between shapes in DIFFERENT assemblies (respecting hollow shape())
    for (int i = 0; i < shapes.size(); ++i) {
        for (int j = i + 1; j < shapes.size(); ++j) {
            auto* a = shapes[i];
            auto* b = shapes[j];
            if (findRoot(a->id) == findRoot(b->id))
                continue;
            const QPainterPath pa = a->mapToScene(a->shape());
            const QPainterPath pb = b->mapToScene(b->shape());
            const QPainterPath inter = pa.intersected(pb);
            if (inter.isEmpty())
                continue;
            const QRectF ir = inter.boundingRect();
            const QRectF ra = pa.boundingRect();
            const QRectF rb = pb.boundingRect();
            const double minArea = qMin(ra.width() * ra.height(), rb.width() * rb.height());
            const double ratio = minArea > 1.0 ? (ir.width() * ir.height()) / minArea : 0.0;
            if (ratio > 0.30) {
                issues.append(QJsonObject{
                    {"severity", QStringLiteral("warning")},
                    {"code", QStringLiteral("overlap")},
                    {"items", QJsonArray{a->id, b->id}},
                    {"overlapRatio", ratio},
                    {"message", QStringLiteral("器材 %1 与 %2 存在明显重叠（%3%）").arg(a->id, b->id).arg(ratio * 100.0, 0, 'f', 0)},
                });
            }
        }
    }

    int warningCount = 0;
    for (const auto& is : issues)
        if (is.toObject().value(QStringLiteral("severity")).toString() == QLatin1String("warning"))
            ++warningCount;

    return {
        {"valid", warningCount == 0},
        {"itemCount", items.size()},
        {"connectionCount", connections.size()},
        {"issueCount", issues.size()},
        {"warningCount", warningCount},
        {"issues", issues},
    };
}

QJsonObject exportCanvas(DrawingView* view, const QJsonObject& params, const QString& rendererName,
                         QString* error, QByteArray* outPngBytes) {
    if (!view || !view->scene()) {
        if (error)
            *error = QStringLiteral("画布视图不可用");
        return {};
    }
    const QString pngPath = params.value(QStringLiteral("pngPath")).toString().trimmed();
    const QString svgPath = params.value(QStringLiteral("svgPath")).toString().trimmed();
    const QString pdfPath = params.value(QStringLiteral("pdfPath")).toString().trimmed();
    int scale = qBound(1, params.value(QStringLiteral("scale")).toInt(2), 8);
    const bool includeBase64Png = params.value(QStringLiteral("includeBase64Png")).toBool(false);

    if (pngPath.isEmpty() && svgPath.isEmpty() && pdfPath.isEmpty() && !includeBase64Png) {
        if (error)
            *error = QStringLiteral("请至少指定 pngPath、svgPath、pdfPath 或 includeBase64Png=true");
        return {};
    }

    QJsonObject result{
        {"renderer", rendererName},
        {"scale", scale},
    };

    if (!svgPath.isEmpty()) {
        QDir().mkpath(QFileInfo(svgPath).absolutePath());
        if (!view->exportSvg(svgPath)) {
            if (error)
                *error = QStringLiteral("导出 SVG 失败: %1").arg(svgPath);
            return {};
        }
        result[QStringLiteral("svgPath")] = QFileInfo(svgPath).absoluteFilePath();
        result[QStringLiteral("svgBytes")] = QFileInfo(svgPath).size();
    }

    if (!pdfPath.isEmpty()) {
        QDir().mkpath(QFileInfo(pdfPath).absolutePath());
        if (!view->exportPdf(pdfPath)) {
            if (error)
                *error = QStringLiteral("导出 PDF 失败: %1").arg(pdfPath);
            return {};
        }
        result[QStringLiteral("pdfPath")] = QFileInfo(pdfPath).absoluteFilePath();
        result[QStringLiteral("pdfBytes")] = QFileInfo(pdfPath).size();
    }

    if (!pngPath.isEmpty()) {
        QDir().mkpath(QFileInfo(pngPath).absolutePath());
        if (!view->exportPng(pngPath, scale)) {
            if (error)
                *error = QStringLiteral("导出 PNG 失败: %1").arg(pngPath);
            return {};
        }
        const QImage exported(pngPath);
        result[QStringLiteral("pngPath")] = QFileInfo(pngPath).absoluteFilePath();
        result[QStringLiteral("pngBytes")] = QFileInfo(pngPath).size();
        if (!exported.isNull()) {
            result[QStringLiteral("width")] = exported.width();
            result[QStringLiteral("height")] = exported.height();
        }
    }

    if (includeBase64Png) {
        QByteArray pngData;
        if (!pngPath.isEmpty() && QFileInfo(pngPath).size() <= 4 * 1024 * 1024) {
            QFile f(pngPath);
            if (f.open(QIODevice::ReadOnly))
                pngData = f.readAll();
        }
        if (pngData.isEmpty()) {
            int previewScale = scale;
            while (previewScale >= 1) {
                QTemporaryFile tmp(QDir::tempPath() + QStringLiteral("/chem_mcp_preview_XXXXXX.png"));
                if (!tmp.open()) {
                    if (error)
                        *error = QStringLiteral("无法创建临时 PNG 预览文件");
                    return {};
                }
                const QString tmpPath = tmp.fileName();
                tmp.close();
                if (!view->exportPng(tmpPath, previewScale)) {
                    --previewScale;
                    continue;
                }
                QFile f(tmpPath);
                if (f.open(QIODevice::ReadOnly))
                    pngData = f.readAll();
                const QImage img = QImage::fromData(pngData, "PNG");
                if (!result.contains(QStringLiteral("width")) && !img.isNull()) {
                    result[QStringLiteral("width")] = img.width();
                    result[QStringLiteral("height")] = img.height();
                }
                if (pngData.size() <= 4 * 1024 * 1024 || previewScale == 1)
                    break;
                pngData.clear();
                --previewScale;
            }
        }
        if (pngData.isEmpty()) {
            if (error)
                *error = QStringLiteral("生成 base64 PNG 预览失败");
            return {};
        }
        if (outPngBytes)
            *outPngBytes = pngData;
    }

    return result;
}
} // namespace chem
