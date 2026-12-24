#include "core/zip_archive.h"
#include "ui/apparatus_library.h"
#include "ui/apparatus_search.h"
#include "ui/drawing.h"
#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QDir>
#include <QGraphicsScene>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

using namespace chem;

class CustomApparatusTests : public QObject {
    Q_OBJECT
  private:
    std::unique_ptr<QTemporaryDir> libDir;

  private slots:
    void init() {
        libDir = std::make_unique<QTemporaryDir>();
        QVERIFY(libDir->isValid());
        qputenv("CHEM_USER_LIBRARY_DIR", libDir->path().toUtf8());
        reloadApparatusLibrary();
    }

    void cleanup() {
        setActiveSkinPack({});
        qunsetenv("CHEM_USER_LIBRARY_DIR");
        libDir.reset();
    }

    void zipRoundTripAndTraversalProtection() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString zipPath = tmp.filePath(QStringLiteral("bundle.chempack"));
        QMap<QString, QByteArray> input{
            {QStringLiteral("manifest.json"), QByteArray("{\"format\":\"chem-studio-pack\",\"id\":\"test\"}")},
            {QStringLiteral("sub/item.svg"), QByteArray("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"40\"/>")},
        };
        QString err;
        QVERIFY2(writeZipArchive(zipPath, input, &err), qPrintable(err));

        QMap<QString, QByteArray> out;
        QVERIFY2(readZipArchive(zipPath, &out, &err), qPrintable(err));
        QCOMPARE(out.size(), 2);
        QCOMPARE(out.value(QStringLiteral("manifest.json")), input.value(QStringLiteral("manifest.json")));
        QCOMPARE(out.value(QStringLiteral("sub/item.svg")), input.value(QStringLiteral("sub/item.svg")));

        QVERIFY(!isSafeZipEntryPath(QStringLiteral("../escape.svg")));
        QVERIFY(!isSafeZipEntryPath(QStringLiteral("a/../../b.svg")));
        QVERIFY(!isSafeZipEntryPath(QStringLiteral("/abs.svg")));
        QVERIFY(!isSafeZipEntryPath(QStringLiteral("C:/win.svg")));
        QVERIFY(!isSafeZipEntryPath(QStringLiteral("a\\b.svg")));

        QMap<QString, QByteArray> bad{{QStringLiteral("../evil.txt"), "x"}};
        QVERIFY(!writeZipArchive(tmp.filePath(QStringLiteral("bad.zip")), bad, &err));
    }

    void rasterBackgroundRemovalAndTrim() {
        QImage img(100, 100, QImage::Format_ARGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        p.setPen(QPen(QColor("#333333"), 4));
        p.setBrush(QColor("#ffffff")); // Interior white MUST survive flood fill
        p.drawRect(30, 30, 40, 40);
        p.end();

        const QImage clean = preprocessImportedRaster(img, true, true, 240);
        QVERIFY(!clean.isNull());
        QVERIFY(clean.width() < 60 && clean.height() < 60);
        QCOMPARE(qAlpha(clean.pixel(0, 0)), 0);
        // Center interior white pixel remains opaque!
        QCOMPARE(qAlpha(clean.pixel(clean.width() / 2, clean.height() / 2)), 255);
    }

    void customChemAppImportSearchSnapAndRemove() {
        const QString svg = QStringLiteral(
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"120\" viewBox=\"0 0 100 120\">"
            "<rect x=\"20\" y=\"10\" width=\"60\" height=\"100\" fill=\"#dcf0f7\" stroke=\"#333333\" stroke-width=\"3\"/>"
            "</svg>");
        QJsonObject spec{
            {"format", QStringLiteral("chem-studio-apparatus")},
            {"schemaVersion", 1},
            {"id", QStringLiteral("user:custom-reactor")},
            {"name", QStringLiteral("定制反应器")},
            {"domain", QStringLiteral("reaction")},
            {"category", QStringLiteral("自定义器材")},
            {"search", QStringLiteral("custom reactor 定制")},
            {"width", 100},
            {"height", 120},
            {"svg", svg},
            {"ports", QJsonArray{
                QJsonObject{{"id", "mouth"}, {"x", 50}, {"y", 10}, {"dx", 0}, {"dy", -1}, {"type", "mouth"}, {"diameter", 40}},
                QJsonObject{{"id", "base"}, {"x", 50}, {"y", 110}, {"dx", 0}, {"dy", 1}, {"type", "base"}},
                QJsonObject{{"id", "grip-site"}, {"x", 50}, {"y", 50}, {"dx", 1}, {"dy", 0}, {"type", "grip-site"}, {"segment", QJsonArray{50, 20, 50, 90}}},
            }},
        };
        QString savedId, err;
        QVERIFY2(saveCustomApparatus(spec, &savedId, nullptr, &err), qPrintable(err));
        QCOMPARE(savedId, QStringLiteral("user:custom-reactor"));
        QVERIFY(findArtwork(savedId) != nullptr);
        QVERIFY(findArtwork(savedId)->isCustom);

        // Searchable immediately after reload
        ApparatusSearchIndex idx(apparatusSearchEntries());
        const auto res = idx.search(QStringLiteral("定制反应器"));
        QVERIFY(!res.hits.isEmpty());
        QCOMPARE(res.hits.first().id, savedId);

        // Connects on canvas to built-in clamp
        DrawingView view;
        view.addApparatus(savedId, {200, 200});
        auto* reactor = dynamic_cast<DrawingItem*>(view.scene()->selectedItems().front());
        QVERIFY(reactor);
        view.addApparatus(QStringLiteral("studio:clamp"), {50, 220});
        auto* clamp = dynamic_cast<DrawingItem*>(view.scene()->selectedItems().front());
        QVERIFY(view.connectItems(clamp->id, "grip", reactor->id, "grip-site", DrawingView::ConnectionMode::Assembly));

        // Export spec round-trip
        const QJsonObject exported = exportApparatusSpec(savedId, &err);
        QCOMPARE(exported.value(QStringLiteral("format")).toString(), QStringLiteral("chem-studio-apparatus"));
        QCOMPARE(exported.value(QStringLiteral("id")).toString(), savedId);

        // Remove cleanly
        QVERIFY2(removeCustomApparatusOrPack(savedId, &err), qPrintable(err));
        QVERIFY(findArtwork(savedId) == nullptr);
    }

    void skinPackOneClickSwitchPreservesPortsAndLiquid() {
        // Build a synthetic Flow/Banana 3 raster skin PNG with white studio backdrop
        QImage skinImg(160, 184, QImage::Format_ARGB32);
        skinImg.fill(Qt::white);
        QPainter p(&skinImg);
        p.setPen(QPen(QColor("#1e293b"), 4));
        p.setBrush(QColor("#93c5fd"));
        p.drawEllipse(QPointF(80, 112), 66, 66);
        p.end();
        QByteArray pngBytes;
        QBuffer buf(&pngBytes);
        buf.open(QIODevice::WriteOnly);
        skinImg.save(&buf, "PNG");

        const QJsonObject manifest{
            {"format", QStringLiteral("chem-studio-pack")},
            {"schemaVersion", 1},
            {"id", QStringLiteral("banana3-demo")},
            {"name", QStringLiteral("Banana 3 演示皮肤")},
            {"version", QStringLiteral("1.0.0")},
            {"packType", QStringLiteral("skin")},
            {"assets", QJsonArray{
                QJsonObject{
                    {"id", QStringLiteral("rbf-skin")},
                    {"skinOf", QStringLiteral("studio:round-bottom-flask")},
                    {"image", QStringLiteral("rbf.png")},
                    {"removeLightBackground", true},
                    {"trimTransparent", false},
                },
            }},
        };

        QTemporaryDir tmp;
        const QString packPath = tmp.filePath(QStringLiteral("banana3-demo.chempack"));
        QMap<QString, QByteArray> entries{
            {QStringLiteral("manifest.json"), QJsonDocument(manifest).toJson()},
            {QStringLiteral("rbf.png"), pngBytes},
        };
        QString err;
        QVERIFY2(writeZipArchive(packPath, entries, &err), qPrintable(err));
        QStringList ids;
        QString packId;
        QVERIFY2(importCustomApparatusFile(packPath, &ids, &packId, &err), qPrintable(err));
        QCOMPARE(packId, QStringLiteral("banana3-demo"));

        // Place vector round-bottom flask with liquid
        DrawingView view;
        view.addApparatus(QStringLiteral("studio:round-bottom-flask"), {200, 200});
        auto* flask = dynamic_cast<DrawingItem*>(view.scene()->selectedItems().front());
        QVERIFY(flask);
        flask->setLiquid(0.5, QColor("#dcf0f7"));
        const auto vectorPorts = flask->ports;
        QVERIFY(!findArtwork(QStringLiteral("studio:round-bottom-flask"))->isRaster);

        // Activate skin pack -> refreshes artwork while preserving ports & liquid!
        QVERIFY(setActiveSkinPack(packId));
        QVERIFY(findArtwork(QStringLiteral("studio:round-bottom-flask"))->isRaster);
        view.refreshArtworkSkins();
        QCOMPARE(flask->ports, vectorPorts);
        QCOMPARE(flask->liquidLevel, 0.5);
        QVERIFY(flask->artwork.contains("data:image/png;base64,"));

        // Switch back to vector SVG
        QVERIFY(setActiveSkinPack({}));
        QVERIFY(!findArtwork(QStringLiteral("studio:round-bottom-flask"))->isRaster);
        view.refreshArtworkSkins();
        QVERIFY(!flask->artwork.contains("data:image/png;base64,"));
        QCOMPARE(flask->ports, vectorPorts);
    }

    void clipboardCopyCutPasteAndHollowClickThrough() {
        DrawingView view;
        view.resize(1000, 700);
        view.addApparatus(QStringLiteral("studio:retort-stand"), {100, 100});
        auto* stand = dynamic_cast<DrawingItem*>(view.scene()->selectedItems().front());
        view.addApparatus(QStringLiteral("studio:clamp"), {200, 180});
        auto* clamp = dynamic_cast<DrawingItem*>(view.scene()->selectedItems().front());
        QVERIFY(view.connectItems(stand->id, "rail", clamp->id, "clamp", DrawingView::ConnectionMode::Assembly));

        // Hollow click-through check on heating-mantle & retort-stand
        DrawingItem mantle(QStringLiteral("studio:heating-mantle"));
        QVERIFY(!mantle.shape().contains(QPointF(92, 42)));  // hollow well cavity
        QVERIFY(mantle.shape().contains(QPointF(92, 118)));  // solid control panel
        QVERIFY(!stand->shape().contains(QPointF(80, 100))); // empty space right of vertical rod
        QVERIFY(stand->shape().contains(QPointF(28, 100)));  // vertical rod itself

        // Copy connected 2-piece assembly -> writes structured MIME + PNG image for Word/PPT
        view.scene()->clearSelection();
        stand->setSelected(true);
        clamp->setSelected(true);
        QVERIFY(view.copySelection());
        const QMimeData* mime = QApplication::clipboard()->mimeData();
        QVERIFY(mime && mime->hasFormat(QStringLiteral("application/x-chem-studio-items")));
        QVERIFY(mime->hasImage());

        // Paste clones both items + internal connection with WithoutBraces UUIDs
        QVERIFY(view.pasteClipboard());
        QCOMPARE(view.inspectScene(false, false).value(QStringLiteral("itemCount")).toInt(), 4);
        QCOMPARE(view.inspectScene(false, false).value(QStringLiteral("connectionCount")).toInt(), 2);
        for (auto* obj : view.scene()->selectedItems()) {
            if (auto* d = dynamic_cast<DrawingItem*>(obj))
                QVERIFY(!d->id.contains('{') && !d->id.contains('}'));
        }

        // Cut removes pasted pair, Paste restores it
        QVERIFY(view.cutSelection());
        QCOMPARE(view.inspectScene(false, false).value(QStringLiteral("itemCount")).toInt(), 2);
        QVERIFY(view.pasteClipboard());
        QCOMPARE(view.inspectScene(false, false).value(QStringLiteral("itemCount")).toInt(), 4);

        // Plain text paste inserts text annotation
        QApplication::clipboard()->setText(QStringLiteral("Ctrl+V 文本标注"));
        QVERIFY(view.pasteClipboard());
        QCOMPARE(view.inspectScene(false, false).value(QStringLiteral("itemCount")).toInt(), 5);
    }
};

QTEST_MAIN(CustomApparatusTests)
#include "custom_apparatus_tests.moc"
