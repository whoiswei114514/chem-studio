#include "live_bridge.h"
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QTimer>
#include <exception>

namespace chem {
namespace {
constexpr qsizetype maxBridgeBufferBytes = 16 * 1024 * 1024;

struct BridgeConnState : QObject {
    QByteArray buffer;
    bool handled = false;
    explicit BridgeConnState(QObject* parent) : QObject(parent) {}
};
}

QString defaultLiveBridgeName() {
    const QString overridePipe = qEnvironmentVariable("CHEM_MCP_PIPE").trimmed();
    if (!overridePipe.isEmpty())
        return overridePipe;
    QString user = qEnvironmentVariable("USERNAME");
    if (user.isEmpty())
        user = qEnvironmentVariable("USER");
    user.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")), QStringLiteral("_"));
    if (user.isEmpty())
        user = QStringLiteral("user");
    return QStringLiteral("chem-studio-live-v1-") + user;
}

LiveBridgeServer::LiveBridgeServer(Handler handler, QObject* parent)
    : QObject(parent), requestHandler(std::move(handler)) {
    connect(&server, &QLocalServer::newConnection, this, &LiveBridgeServer::acceptPendingConnections);
}

LiveBridgeServer::~LiveBridgeServer() {
    stop();
}

bool LiveBridgeServer::start(const QString& pipeName) {
    if (pipeName.isEmpty())
        return false;
    stop();
    QLocalSocket probe;
    probe.connectToServer(pipeName);
    if (probe.waitForConnected(150)) {
        probe.disconnectFromServer();
        return false;
    }
    QLocalServer::removeServer(pipeName);
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(pipeName))
        return false;
    activePipeName = pipeName;
    return true;
}

void LiveBridgeServer::stop() {
    if (server.isListening())
        server.close();
    activePipeName.clear();
}

void LiveBridgeServer::acceptPendingConnections() {
    while (server.hasPendingConnections()) {
        QLocalSocket* client = server.nextPendingConnection();
        if (!client)
            continue;
        auto* state = new BridgeConnState(client);
        auto processRequest = [this, client, state](bool eof) {
            if (state->handled)
                return;
            const int nl = state->buffer.indexOf('\n');
            if (nl < 0 && !eof)
                return;
            const QByteArray payload = (nl >= 0 ? state->buffer.left(nl) : state->buffer).trimmed();
            if (payload.isEmpty()) {
                if (eof) {
                    state->handled = true;
                    client->disconnectFromServer();
                }
                return;
            }
            state->handled = true;

            QJsonObject response;
            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
            if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
                response = {
                    {"ok", false},
                    {"error", QStringLiteral("无效请求 JSON: %1").arg(parseError.errorString())},
                };
            } else {
                const QJsonObject req = doc.object();
                const QString method = req.value(QStringLiteral("method")).toString();
                const QJsonObject params = req.value(QStringLiteral("params")).toObject();
                QString err;
                QJsonObject res;
                try {
                    if (requestHandler)
                        res = requestHandler(method, params, &err);
                    else
                        err = QStringLiteral("IPC 服务未配置处理器");
                } catch (const std::exception& ex) {
                    err = QString::fromUtf8(ex.what());
                }
                if (!err.isEmpty()) {
                    response = {
                        {"ok", false},
                        {"error", err},
                    };
                } else {
                    response = {
                        {"ok", true},
                        {"result", res},
                    };
                }
            }
            QByteArray wire = QJsonDocument(response).toJson(QJsonDocument::Compact);
            wire.append('\n');
            client->write(wire);
            client->flush();
            QTimer::singleShot(5000, client, &QLocalSocket::disconnectFromServer);
        };

        connect(client, &QLocalSocket::readyRead, this, [client, state, processRequest] {
            if (state->handled)
                return;
            state->buffer.append(client->readAll());
            if (state->buffer.size() > maxBridgeBufferBytes) {
                state->handled = true;
                const QJsonObject response{{"ok", false}, {"error", QStringLiteral("请求体积超过 16 MiB 限制")}};
                QByteArray wire = QJsonDocument(response).toJson(QJsonDocument::Compact);
                wire.append('\n');
                client->write(wire);
                client->flush();
                QTimer::singleShot(5000, client, &QLocalSocket::disconnectFromServer);
                return;
            }
            processRequest(false);
        });
        connect(client, &QLocalSocket::readChannelFinished, this, [processRequest] {
            processRequest(true);
        });
        connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
    }
}

bool LiveBridgeClient::call(const QString& method, const QJsonObject& params, QJsonObject* result,
                            QString* error, bool* connected, const QString& pipeName, int timeoutMs) {
    if (connected)
        *connected = false;
    QLocalSocket socket;
    socket.connectToServer(pipeName);
    if (!socket.waitForConnected(250))
        return false;
    if (connected)
        *connected = true;

    const QJsonObject request{
        {"method", method},
        {"params", params},
    };
    QByteArray wire = QJsonDocument(request).toJson(QJsonDocument::Compact);
    wire.append('\n');
    if (socket.write(wire) != wire.size() || !socket.waitForBytesWritten(5000)) {
        if (error)
            *error = QStringLiteral("发送 IPC 请求失败: %1").arg(socket.errorString());
        return false;
    }

    QByteArray responseBuf;
    QElapsedTimer timer;
    timer.start();
    while (responseBuf.indexOf('\n') < 0) {
        const int remaining = timeoutMs - int(timer.elapsed());
        if (remaining <= 0) {
            if (error)
                *error = QStringLiteral("等待 Chem Studio 窗口响应超时");
            return false;
        }
        if (!socket.waitForReadyRead(qMin(remaining, 1000))) {
            if (socket.state() == QLocalSocket::UnconnectedState) {
                responseBuf.append(socket.readAll());
                break;
            }
            continue;
        }
        responseBuf.append(socket.readAll());
        if (responseBuf.size() > 32 * 1024 * 1024) {
            if (error)
                *error = QStringLiteral("IPC 响应过大");
            return false;
        }
    }
    socket.disconnectFromServer();

    const int nl = responseBuf.indexOf('\n');
    const QByteArray payload = (nl >= 0 ? responseBuf.left(nl) : responseBuf).trimmed();
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("解析 Chem Studio 响应失败: %1").arg(parseError.errorString());
        return false;
    }
    const QJsonObject obj = doc.object();
    if (!obj.value(QStringLiteral("ok")).toBool(false)) {
        if (error)
            *error = obj.value(QStringLiteral("error")).toString(QStringLiteral("Chem Studio 操作失败"));
        return false;
    }
    if (result)
        *result = obj.value(QStringLiteral("result")).toObject();
    return true;
}
} // namespace chem
