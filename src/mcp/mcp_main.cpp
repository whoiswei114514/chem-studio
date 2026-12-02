#include "mcp_server.h"
#include "core/chemistry.h"
#include "live_bridge.h"
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLibraryInfo>
#include <QLocale>
#include <QMetaObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <io.h>
#include <mutex>
#include <string>
#include <thread>

namespace {
int g_mcpOutFd = -1;
std::mutex g_writeMutex;

void qtStderrHandler(QtMsgType, const QMessageLogContext&, const QString& msg) {
    const QByteArray bytes = msg.toUtf8();
    std::fprintf(stderr, "%s\n", bytes.constData());
    std::fflush(stderr);
}

bool writeAllFd(int fd, const char* data, qsizetype len) {
    qsizetype written = 0;
    while (written < len) {
        const unsigned int chunk = static_cast<unsigned int>(qMin<qsizetype>(len - written, 65536));
        const int n = ::_write(fd, data + written, chunk);
        if (n <= 0)
            return false;
        written += n;
    }
    return true;
}

void sendWireMessage(const QJsonObject& obj, bool useContentLength) {
    const QByteArray body = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    std::lock_guard<std::mutex> lock(g_writeMutex);
    if (useContentLength) {
        const QByteArray header =
            QStringLiteral("Content-Length: %1\r\n\r\n").arg(body.size()).toLatin1();
        writeAllFd(g_mcpOutFd, header.constData(), header.size());
        writeAllFd(g_mcpOutFd, body.constData(), body.size());
    } else {
        QByteArray line = body;
        line.append('\n');
        writeAllFd(g_mcpOutFd, line.constData(), line.size());
    }
}

bool hasOffscreenPlugin() {
    wchar_t exeBuf[MAX_PATH] = {};
    const DWORD len = ::GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        const QString exeDir = QFileInfo(QString::fromWCharArray(exeBuf, int(len))).absolutePath();
        if (QFileInfo::exists(exeDir + QStringLiteral("/platforms/qoffscreen.dll")))
            return true;
    }
    const QString pluginEnv = qEnvironmentVariable("QT_PLUGIN_PATH");
    if (!pluginEnv.isEmpty()) {
        for (const QString& dir : pluginEnv.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
            if (QFileInfo::exists(QDir(dir).filePath(QStringLiteral("platforms/qoffscreen.dll"))))
                return true;
        }
    }
    const QString qtPlugins = QLibraryInfo::path(QLibraryInfo::PluginsPath);
    return !qtPlugins.isEmpty() &&
           QFileInfo::exists(QDir(qtPlugins).filePath(QStringLiteral("platforms/qoffscreen.dll")));
}

void printCliHelp() {
    std::fprintf(stderr,
                 "Chem Studio MCP Server %s\n"
                 "Usage: chem-studio-mcp.exe [--headless] [--pipe <name>] [--version] [--help]\n",
                 CHEM_VERSION);
}
} // namespace

int main(int argc, char** argv) {
    ::_setmode(::_fileno(stdin), _O_BINARY);
    g_mcpOutFd = ::_dup(::_fileno(stdout));
    if (g_mcpOutFd >= 0) {
        ::_setmode(g_mcpOutFd, _O_BINARY);
        ::_dup2(::_fileno(stderr), ::_fileno(stdout));
    } else {
        g_mcpOutFd = ::_fileno(stdout);
    }
    ::qInstallMessageHandler(qtStderrHandler);

    bool forceHeadless = false;
    QString customPipe;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            printCliHelp();
            return 0;
        }
        if (std::strcmp(argv[i], "--version") == 0 || std::strcmp(argv[i], "-v") == 0) {
            std::fprintf(stderr, "%s\n", CHEM_VERSION);
            return 0;
        }
        if (std::strcmp(argv[i], "--headless") == 0) {
            forceHeadless = true;
        } else if (std::strcmp(argv[i], "--pipe") == 0 && i + 1 < argc) {
            customPipe = QString::fromLocal8Bit(argv[++i]);
        }
    }

    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && hasOffscreenPlugin())
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QApplication app(argc, argv);
    app.setApplicationName("ChemStudio");
    app.setOrganizationName("ChemStudio");
    app.setApplicationVersion(CHEM_VERSION);
    app.setStyle("Fusion");
    QFont appFont("Microsoft YaHei UI", 10);
    if (QGuiApplication::platformName() == QLatin1String("offscreen")) {
        appFont.setHintingPreference(QFont::PreferNoHinting);
        appFont.setStyleStrategy(QFont::PreferAntialias);
    }
    app.setFont(appFont);

    const QDir bundle(QCoreApplication::applicationDirPath());
    if (bundle.exists("openbabel/data")) {
        const auto data = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        if (qEnvironmentVariableIsEmpty("CHEM_DATA_DIR"))
            qputenv("CHEM_DATA_DIR", QDir(data).filePath("work").toUtf8());
        if (qEnvironmentVariableIsEmpty("BABEL_DATADIR"))
            qputenv("BABEL_DATADIR", bundle.filePath("openbabel/data").toUtf8());
        if (qEnvironmentVariableIsEmpty("BABEL_LIBDIR"))
            qputenv("BABEL_LIBDIR", bundle.filePath("openbabel/plugins").toUtf8());
    }

    try {
        chem::initializeChemistry();
    } catch (const std::exception& err) {
        std::fprintf(stderr, "Chem Studio MCP init failed: %s\n", err.what());
        return 1;
    }
    QLocale::setDefault(QLocale(QLocale::Chinese, QLocale::China));

    chem::McpServer server(forceHeadless, customPipe);

    std::thread readerThread([&app, &server]() {
        QByteArray buffer;
        bool useContentLength = false;
        const QRegularExpression contentLengthRe(
            QStringLiteral("(?:^|\\r?\\n)Content-Length:\\s*(\\d+)"),
            QRegularExpression::CaseInsensitiveOption);

        auto dispatchPayload = [&server, &useContentLength](const QByteArray& raw) {
            const QByteArray trimmed = raw.trimmed();
            if (trimmed.isEmpty())
                return;
            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(trimmed, &parseError);
            if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
                sendWireMessage({
                    {"jsonrpc", QStringLiteral("2.0")},
                    {"id", QJsonValue::Null},
                    {"error", QJsonObject{
                        {"code", -32700},
                        {"message", QStringLiteral("Parse error: %1").arg(parseError.errorString())},
                    }},
                }, useContentLength);
                return;
            }
            const QJsonObject req = doc.object();
            QJsonObject resp;
            bool hasResp = false;
            QMetaObject::invokeMethod(
                &server,
                [&server, &req, &resp, &hasResp]() {
                    resp = server.handleJsonRpc(req, &hasResp);
                },
                Qt::BlockingQueuedConnection);
            if (hasResp)
                sendWireMessage(resp, useContentLength);
        };

        auto drainBuffer = [&](bool eof) {
            while (!buffer.isEmpty()) {
                // Skip leading whitespace / blank lines between frames.
                int skip = 0;
                while (skip < buffer.size() &&
                       (buffer[skip] == '\r' || buffer[skip] == '\n' ||
                        buffer[skip] == ' ' || buffer[skip] == '\t')) {
                    ++skip;
                }
                if (skip > 0)
                    buffer.remove(0, skip);
                if (buffer.isEmpty())
                    break;

                if (buffer.left(15).toLower().startsWith("content-length:")) {
                    int sepLen = 4;
                    int hdrEnd = buffer.indexOf("\r\n\r\n");
                    if (hdrEnd < 0) {
                        hdrEnd = buffer.indexOf("\n\n");
                        sepLen = 2;
                    }
                    if (hdrEnd < 0)
                        break;
                    const QString hdrText = QString::fromLatin1(buffer.left(hdrEnd));
                    const auto m = contentLengthRe.match(hdrText);
                    if (!m.hasMatch()) {
                        buffer.remove(0, hdrEnd + sepLen);
                        continue;
                    }
                    bool okLen = false;
                    const qsizetype bodyLen = m.captured(1).toLongLong(&okLen);
                    if (!okLen || bodyLen < 0 || bodyLen > 32 * 1024 * 1024) {
                        buffer.remove(0, hdrEnd + sepLen);
                        continue;
                    }
                    const qsizetype frameEnd = hdrEnd + sepLen + bodyLen;
                    if (buffer.size() < frameEnd)
                        break;
                    const QByteArray payload = buffer.mid(hdrEnd + sepLen, bodyLen);
                    buffer.remove(0, frameEnd);
                    useContentLength = true;
                    dispatchPayload(payload);
                    continue;
                }

                const int nl = buffer.indexOf('\n');
                if (nl >= 0) {
                    const QByteArray line = buffer.left(nl);
                    buffer.remove(0, nl + 1);
                    useContentLength = false;
                    dispatchPayload(line);
                    continue;
                }
                if (eof) {
                    const QByteArray tail = buffer;
                    buffer.clear();
                    useContentLength = false;
                    dispatchPayload(tail);
                }
                break;
            }
        };

        char chunk[65536];
        const int stdinFd = ::_fileno(stdin);
        while (true) {
            const int n = ::_read(stdinFd, chunk, sizeof(chunk));
            if (n > 0) {
                buffer.append(chunk, n);
                drainBuffer(false);
            } else {
                drainBuffer(true);
                break;
            }
        }
        QMetaObject::invokeMethod(&app, &QCoreApplication::quit, Qt::QueuedConnection);
    });

    const int rc = app.exec();
    readerThread.join();
    if (g_mcpOutFd != ::_fileno(stdout) && g_mcpOutFd >= 0)
        ::_close(g_mcpOutFd);
    return rc;
}
