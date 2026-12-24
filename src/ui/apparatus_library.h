#pragma once
#include <QByteArray>
#include <QImage>
#include <QJsonObject>
#include <QLineF>
#include <QMap>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

namespace chem {
struct ApparatusGeometry {
    QSizeF size;
    QByteArray svg;
    QPointF pivot{0.5, 0.5};
    QMap<QString, QPointF> ports, directions;
    QMap<QString, double> diameters;
    QMap<QString, QString> types;
    QMap<QString, QLineF> segments;
    QMap<QString, QLineF> edges;
    QMap<QString, double> depths;
    QMap<QString, QPointF> targets;
    int neckCount = 0;
    int boreCount = -1;
    int holeCount = 0;
    struct LiquidCavity {
        QString path;
        double yTop = 0;
        double yBottom = 0;
    };
    LiquidCavity liquidCavity;
};

struct ApparatusArtwork : ApparatusGeometry {
    QString id, name, category, search, domain;
    bool catalogVisible = true;
    QString packId;
    QString skinOf;
    bool isCustom = false;
    bool isRaster = false;
    QString sourcePath;
    QVector<ApparatusGeometry> variants;
};

struct ApparatusPackInfo {
    QString id;
    QString name;
    QString version;
    QString description;
    QString author;
    QString license;
    QString packType; // "apparatus" | "skin" | "mixed"
    QString path;
    int itemCount = 0;
    int skinCount = 0;
    bool isBuiltIn = false;
};

const QVector<ApparatusArtwork>& apparatusArtwork();
const ApparatusArtwork* findArtwork(const QString& id);

QString userApparatusLibraryDir();
void reloadApparatusLibrary();
QVector<ApparatusPackInfo> installedApparatusPacks();
QString activeSkinPack();
bool setActiveSkinPack(const QString& packId);

QImage preprocessImportedRaster(const QImage& raw, bool removeLightBackground, bool trimTransparent,
                                int bgThreshold = 240);
QByteArray wrapRasterAsSvg(const QImage& image, double logicalW, double logicalH);

bool parseChemAppJson(const QJsonObject& obj, const QMap<QString, QByteArray>& bundleFiles,
                      ApparatusArtwork* out, QString* error = nullptr);
bool saveCustomApparatus(const QJsonObject& chemappSpec, QString* savedId = nullptr,
                         QString* savedPath = nullptr, QString* error = nullptr);
bool importCustomApparatusFile(const QString& path, QStringList* importedIds = nullptr,
                               QString* importedPackId = nullptr, QString* error = nullptr);
bool removeCustomApparatusOrPack(const QString& idOrPackId, QString* error = nullptr);
QJsonObject exportApparatusSpec(const QString& id, QString* error = nullptr);
} // namespace chem
