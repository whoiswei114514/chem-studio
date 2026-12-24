#pragma once
#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <memory>

namespace chem {
class ApparatusSearchIndex;
class DrawingView;

class McpServer : public QObject {
    Q_OBJECT
  public:
    explicit McpServer(bool forceHeadless = false, QString pipeName = {}, QObject* parent = nullptr);
    ~McpServer() override;

    QJsonObject handleJsonRpc(const QJsonObject& request, bool* hasResponse);

  private:
    bool forceHeadless = false;
    QString bridgePipeName;
    std::unique_ptr<DrawingView> ownedDrawing;
    std::unique_ptr<ApparatusSearchIndex> ownedSearchIndex;
    QJsonObject headlessProject;
    QString headlessProjectPath;
    QString negotiatedProtocolVersion = QStringLiteral("2025-03-26");

    DrawingView* headlessDrawing();
    ApparatusSearchIndex* searchIndex();
    void resetHeadlessWorkspace(const QString& title = {});
    bool tryLiveCall(const QString& method, const QJsonObject& params, QJsonObject* result,
                     QString* error, bool* connected);

    QJsonArray toolDefinitions() const;
    QJsonArray resourceDefinitions() const;
    QJsonArray resourceTemplateDefinitions() const;
    QJsonArray promptDefinitions() const;
    QJsonObject getPrompt(const QString& name, const QJsonObject& args, QString* error) const;
    QJsonObject dispatchTool(const QString& name, const QJsonObject& args, QString* error,
                             QByteArray* outPngBytes);
    QJsonObject readResource(const QString& uri, QString* error, QByteArray* outBlob = nullptr,
                             QString* outMime = nullptr);
};
} // namespace chem
