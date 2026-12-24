#include "mcp/canvas_actions.h"
#include "mcp/live_bridge.h"
#include "ui/drawing.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

using namespace chem;

namespace {
class McpProcessHarness {
  public:
    QProcess proc;
    QByteArray stdoutBuf;
    QByteArray stderrBuf;
    int nextId = 1;

    bool start(const QStringList& extraArgs = {}, const QString& pipeName = {}) {
        const QString exe = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("chem-studio-mcp.exe"));
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        if (!pipeName.isEmpty())
            env.insert(QStringLiteral("CHEM_MCP_PIPE"), pipeName);
        proc.setProcessEnvironment(env);
        QObject::connect(&proc, &QProcess::readyReadStandardOutput, &proc, [this] {
            stdoutBuf.append(proc.readAllStandardOutput());
        });
        QObject::connect(&proc, &QProcess::readyReadStandardError, &proc, [this] {
            stderrBuf.append(proc.readAllStandardError());
        });
        proc.start(exe, extraArgs);
        return proc.waitForStarted(10000);
    }

    ~McpProcessHarness() {
        stop();
    }

    void stop() {
        if (proc.state() == QProcess::NotRunning)
            return;
        proc.closeWriteChannel();
        if (!proc.waitForFinished(5000)) {
            proc.kill();
            proc.waitForFinished(2000);
        }
    }

    void sendLine(const QJsonObject& obj) {
        QByteArray wire = QJsonDocument(obj).toJson(QJsonDocument::Compact);
        wire.append('\n');
        proc.write(wire);
    }

    void sendContentLength(const QJsonObject& obj) {
        const QByteArray body = QJsonDocument(obj).toJson(QJsonDocument::Compact);
        const QByteArray hdr = QStringLiteral("Content-Length: %1\r\n\r\n").arg(body.size()).toLatin1();
        proc.write(hdr);
        proc.write(body);
    }

    QJsonObject readLineResponse(int timeoutMs = 30000) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeoutMs) {
            const int nl = stdoutBuf.indexOf('\n');
            if (nl >= 0) {
                const QByteArray line = stdoutBuf.left(nl).trimmed();
                stdoutBuf.remove(0, nl + 1);
                if (line.isEmpty())
                    continue;
                QJsonParseError err;
                const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
                if (err.error != QJsonParseError::NoError || !doc.isObject()) {
                    qWarning() << "Malformed stdout line:" << line << err.errorString();
                    return {};
                }
                return doc.object();
            }
            if (proc.state() == QProcess::NotRunning && proc.bytesAvailable() == 0 && stdoutBuf.indexOf('\n') < 0)
                break;
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QTest::qWait(5);
        }
        return {};
    }

    QJsonObject readContentLengthResponse(int timeoutMs = 30000) {
        const QRegularExpression re(QStringLiteral("Content-Length:\\s*(\\d+)"),
                                    QRegularExpression::CaseInsensitiveOption);
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeoutMs) {
            int hdrEnd = stdoutBuf.indexOf("\r\n\r\n");
            if (hdrEnd >= 0) {
                const QString hdr = QString::fromLatin1(stdoutBuf.left(hdrEnd));
                const auto m = re.match(hdr);
                if (m.hasMatch()) {
                    const int len = m.captured(1).toInt();
                    const int total = hdrEnd + 4 + len;
                    if (stdoutBuf.size() >= total) {
                        const QByteArray body = stdoutBuf.mid(hdrEnd + 4, len);
                        stdoutBuf.remove(0, total);
                        const QJsonDocument doc = QJsonDocument::fromJson(body);
                        return doc.object();
                    }
                }
            }
            if (proc.state() == QProcess::NotRunning && proc.bytesAvailable() == 0)
                break;
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QTest::qWait(5);
        }
        return {};
    }

    QJsonObject request(const QString& method, const QJsonObject& params = {}, int timeoutMs = 30000) {
        const int id = nextId++;
        sendLine({
            {"jsonrpc", QStringLiteral("2.0")},
            {"id", id},
            {"method", method},
            {"params", params},
        });
        const QJsonObject resp = readLineResponse(timeoutMs);
        if (resp.value(QStringLiteral("id")).toInt(-1) != id)
            return {};
        return resp;
    }

    QJsonObject callTool(const QString& name, const QJsonObject& arguments = {},
                         bool* isError = nullptr, QJsonArray* rawContent = nullptr, int timeoutMs = 60000) {
        const QJsonObject resp = request(QStringLiteral("tools/call"), {
            {"name", name},
            {"arguments", arguments},
        }, timeoutMs);
        const QJsonObject result = resp.value(QStringLiteral("result")).toObject();
        const bool err = result.value(QStringLiteral("isError")).toBool(false);
        if (isError)
            *isError = err;
        const QJsonArray content = result.value(QStringLiteral("content")).toArray();
        if (rawContent)
            *rawContent = content;
        if (content.isEmpty() || err)
            return {{"text", content.isEmpty() ? QString() : content.first().toObject().value(QStringLiteral("text")).toString()}};
        const QString jsonText = content.first().toObject().value(QStringLiteral("text")).toString();
        return QJsonDocument::fromJson(jsonText.toUtf8()).object();
    }
};
} // namespace

class McpTests : public QObject {
    Q_OBJECT

  private slots:
    void headlessProtocolAndWorkbench();
    void contentLengthFraming();
    void liveBridgeAndHeadlessFallback();
    void v2AutoConnectValidateMoleculeAndCustomPacks();
};

void McpTests::headlessProtocolAndWorkbench() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString isolatedPipe =
        QStringLiteral("chem-mcp-test-isolated-%1").arg(QCoreApplication::applicationPid());
    McpProcessHarness mcp;
    QVERIFY(mcp.start({QStringLiteral("--headless")}, isolatedPipe));

    const QJsonObject initResp = mcp.request(QStringLiteral("initialize"), {
        {"protocolVersion", QStringLiteral("2025-03-26")},
        {"clientInfo", QJsonObject{{"name", QStringLiteral("chem_mcp_tests")}, {"version", QStringLiteral("1.0")}}},
    });
    const QJsonObject initRes = initResp.value(QStringLiteral("result")).toObject();
    QCOMPARE(initRes.value(QStringLiteral("protocolVersion")).toString(), QStringLiteral("2025-03-26"));
    QCOMPARE(initRes.value(QStringLiteral("serverInfo")).toObject().value(QStringLiteral("name")).toString(),
             QStringLiteral("chem-studio"));

    mcp.sendLine({
        {"jsonrpc", QStringLiteral("2.0")},
        {"method", QStringLiteral("notifications/initialized")},
    });

    const QJsonObject pingResp = mcp.request(QStringLiteral("ping"));
    QVERIFY(pingResp.contains(QStringLiteral("result")));

    const QJsonObject toolsResp = mcp.request(QStringLiteral("tools/list"));
    const QJsonArray tools = toolsResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("tools")).toArray();
    QCOMPARE(tools.size(), 26);
    for (const auto& tv : tools)
        QVERIFY(tv.toObject().contains(QStringLiteral("annotations")));

    const QJsonObject promptsResp = mcp.request(QStringLiteral("prompts/list"));
    const QJsonArray prompts = promptsResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("prompts")).toArray();
    QCOMPARE(prompts.size(), 5);
    const QJsonObject promptGet = mcp.request(QStringLiteral("prompts/get"), {
        {"name", QStringLiteral("assemble_reflux")},
    });
    QVERIFY(!promptGet.value(QStringLiteral("result")).toObject().value(QStringLiteral("messages")).toArray().isEmpty());

    const QJsonObject tplResp = mcp.request(QStringLiteral("resources/templates/list"));
    QCOMPARE(tplResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("resourceTemplates")).toArray().size(), 3);

    const QJsonObject resListResp = mcp.request(QStringLiteral("resources/list"));
    const QJsonArray resources = resListResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("resources")).toArray();
    QCOMPARE(resources.size(), 3);

    const QJsonObject dynArt = mcp.request(QStringLiteral("resources/read"), {
        {"uri", QStringLiteral("chem://apparatus/studio:round-bottom-flask")},
    });
    QVERIFY(dynArt.value(QStringLiteral("result")).toObject().value(QStringLiteral("contents")).toArray().first().toObject()
                .value(QStringLiteral("text")).toString().contains(QStringLiteral("grip-site")));

    const QJsonObject catRes = mcp.request(QStringLiteral("resources/read"), {
        {"uri", QStringLiteral("chem://catalog/summary")},
    });
    const QString catText = catRes.value(QStringLiteral("result")).toObject()
                                .value(QStringLiteral("contents")).toArray().first().toObject()
                                .value(QStringLiteral("text")).toString();
    const QJsonObject catJson = QJsonDocument::fromJson(catText.toUtf8()).object();
    QCOMPARE(catJson.value(QStringLiteral("packs")).toObject().value(QStringLiteral("studio")).toInt(), 233);
    QCOMPARE(catJson.value(QStringLiteral("packs")).toObject().value(QStringLiteral("biochemistry")).toInt(), 50);
    QCOMPARE(catJson.value(QStringLiteral("packs")).toObject().value(QStringLiteral("physics")).toInt(), 71);

    bool isErr = false;
    const QJsonObject health = mcp.callTool(QStringLiteral("chem_health"), {}, &isErr);
    QVERIFY(!isErr);
    QCOMPARE(health.value(QStringLiteral("mode")).toString(), QStringLiteral("headless"));
    QCOMPARE(health.value(QStringLiteral("liveConnected")).toBool(), false);

    // Apparatus catalog & semantic/keyword search
    const QJsonObject searchRes = mcp.callTool(QStringLiteral("apparatus_search"), {
        {"query", QStringLiteral("圆底烧瓶")},
        {"limit", 10},
    }, &isErr);
    QVERIFY(!isErr);
    QVERIFY(searchRes.value(QStringLiteral("totalMatched")).toInt() > 0);
    QVERIFY(!searchRes.value(QStringLiteral("items")).toArray().isEmpty());

    const QJsonObject catalogRes = mcp.callTool(QStringLiteral("apparatus_list_catalog"), {
        {"domain", QStringLiteral("reaction")},
        {"limit", 50},
    }, &isErr);
    QVERIFY(!isErr);
    QVERIFY(catalogRes.value(QStringLiteral("total")).toInt() > 0);

    const QJsonObject inspectRbf = mcp.callTool(QStringLiteral("apparatus_inspect"), {
        {"kind", QStringLiteral("studio:round-bottom-flask")},
    }, &isErr);
    QVERIFY(!isErr);
    QVERIFY(inspectRbf.value(QStringLiteral("found")).toBool());
    QVERIFY(inspectRbf.value(QStringLiteral("supportsLiquid")).toBool());
    QVERIFY(inspectRbf.value(QStringLiteral("availableNeckCounts")).toArray().contains(3));

    // Chemistry tools
    const QJsonObject rxnRes = mcp.callTool(QStringLiteral("chemistry_balance_reaction"), {
        {"equation", QStringLiteral("Cu + HNO3 -> Cu(NO3)2 + NO + H2O")},
        {"knownFormula", QStringLiteral("Cu")},
        {"knownMassGrams", 63.546},
    }, &isErr);
    QVERIFY(!isErr);
    QCOMPARE(rxnRes.value(QStringLiteral("conserves")).toBool(), true);
    QCOMPARE(rxnRes.value(QStringLiteral("left")).toArray().first().toObject().value(QStringLiteral("coefficient")).toInt(), 3);
    QVERIFY(rxnRes.value(QStringLiteral("right")).toArray().at(1).toObject().value(QStringLiteral("moles")).toDouble() > 0.6);

    bool invalidRxnErr = false;
    mcp.callTool(QStringLiteral("chemistry_balance_reaction"), {
        {"equation", QStringLiteral("Fe -> Au")},
    }, &invalidRxnErr);
    QVERIFY(invalidRxnErr);

    const QJsonObject formulaRes = mcp.callTool(QStringLiteral("chemistry_analyze_formula"), {
        {"formula", QStringLiteral("H2SO4")},
    }, &isErr);
    QVERIFY(!isErr);
    QVERIFY(std::abs(formulaRes.value(QStringLiteral("molarMass")).toDouble() - 98.079) < 0.1);

    const QJsonObject elemRes = mcp.callTool(QStringLiteral("chemistry_element_info"), {
        {"symbol", QStringLiteral("Cu")},
    }, &isErr);
    QVERIFY(!isErr);
    QCOMPARE(elemRes.value(QStringLiteral("atomicNumber")).toInt(), 29);

    const QJsonObject molRes = mcp.callTool(QStringLiteral("molecule_from_smiles"), {
        {"smiles", QStringLiteral("CCO")},
    }, &isErr);
    QVERIFY(!isErr);
    QCOMPARE(molRes.value(QStringLiteral("formula")).toString(), QStringLiteral("C2H6O"));
    QVERIFY(molRes.value(QStringLiteral("svg")).toString().contains(QStringLiteral("<svg")));

    const QJsonObject molFromMol = mcp.callTool(QStringLiteral("molecule_from_molfile"), {
        {"molfile", molRes.value(QStringLiteral("molfile")).toString()},
    }, &isErr);
    QVERIFY(!isErr);
    QCOMPARE(molFromMol.value(QStringLiteral("formula")).toString(), QStringLiteral("C2H6O"));

    // Canvas composition + P1 properties + port connection + atomic rollback + project save/open + export
    const QJsonObject newRes = mcp.callTool(QStringLiteral("chem_project_new"), {{"title", QStringLiteral("蒸馏测试")}}, &isErr);
    QVERIFY2(!isErr, qPrintable(newRes.value(QStringLiteral("text")).toString()));

    const QJsonObject opsRes = mcp.callTool(QStringLiteral("drawing_apply_operations"), {
        {"operations", QJsonArray{
            QJsonObject{
                {"op", QStringLiteral("add_apparatus")},
                {"id", QStringLiteral("flask_1")},
                {"kind", QStringLiteral("studio:round-bottom-flask")},
                {"x", 180}, {"y", 340},
                {"neckCount", 2},
                {"liquidLevel", 0.55},
                {"liquidColor", QStringLiteral("#BFE5F5")},
                {"liquidPhase2Color", QStringLiteral("#FCE38A")},
                {"label", QStringLiteral("反应瓶")},
            },
            QJsonObject{
                {"op", QStringLiteral("add_apparatus")},
                {"id", QStringLiteral("condenser_1")},
                {"kind", QStringLiteral("studio:liebig-condenser")},
                {"x", 420}, {"y", 120},
                {"flipX", true},
            },
            QJsonObject{
                {"op", QStringLiteral("connect")},
                {"from", QStringLiteral("flask_1")},
                {"fromPort", QStringLiteral("mouth")},
                {"to", QStringLiteral("condenser_1")},
                {"toPort", QStringLiteral("outlet")},
                {"mode", QStringLiteral("automatic")},
            },
            QJsonObject{
                {"op", QStringLiteral("update_item")},
                {"id", QStringLiteral("flask_1")},
                {"neckCount", 3},
            },
            QJsonObject{
                {"op", QStringLiteral("add_text")},
                {"id", QStringLiteral("title_1")},
                {"text", QStringLiteral("MCP 合成装置")},
                {"x", 220}, {"y", 80},
            },
        }},
    }, &isErr);
    QVERIFY2(!isErr, qPrintable(opsRes.value(QStringLiteral("text")).toString()));
    QCOMPARE(opsRes.value(QStringLiteral("itemCount")).toInt(), 3);
    QCOMPARE(opsRes.value(QStringLiteral("connectionCount")).toInt(), 1);

    const QJsonObject checkConn = mcp.callTool(QStringLiteral("drawing_check_connection"), {
        {"from", QStringLiteral("flask_1")},
        {"to", QStringLiteral("condenser_1")},
    }, &isErr);
    QVERIFY2(!isErr, qPrintable(checkConn.value(QStringLiteral("text")).toString()));

    // Verify atomic rollback leaves previous 3 items + 1 connection untouched.
    bool rollbackErr = false;
    mcp.callTool(QStringLiteral("drawing_apply_operations"), {
        {"atomic", true},
        {"operations", QJsonArray{
            QJsonObject{{"op", QStringLiteral("add_apparatus")}, {"id", QStringLiteral("temp_beaker")},
                        {"kind", QStringLiteral("studio:beaker")}, {"x", 40}, {"y", 40}},
            QJsonObject{{"op", QStringLiteral("add_apparatus")}, {"id", QStringLiteral("bad")},
                        {"kind", QStringLiteral("studio:does-not-exist")}, {"x", 50}, {"y", 50}},
        }},
    }, &rollbackErr);
    QVERIFY(rollbackErr);

    const QJsonObject sceneState = mcp.callTool(QStringLiteral("drawing_inspect"), {
        {"includePorts", true},
    }, &isErr);
    QVERIFY2(!isErr, qPrintable(sceneState.value(QStringLiteral("text")).toString()));
    QCOMPARE(sceneState.value(QStringLiteral("itemCount")).toInt(), 3);
    QCOMPARE(sceneState.value(QStringLiteral("connectionCount")).toInt(), 1);

    const QString chemPath = tempDir.filePath(QStringLiteral("mcp_roundtrip.chem"));
    const QJsonObject saveRes = mcp.callTool(QStringLiteral("chem_project_save"), {{"path", chemPath}}, &isErr);
    QVERIFY2(!isErr, qPrintable(saveRes.value(QStringLiteral("text")).toString()));
    QVERIFY(QFileInfo::exists(chemPath));

    // Export PNG (with base64 preview block), SVG, and PDF
    const QString pngPath = tempDir.filePath(QStringLiteral("out.png"));
    const QString svgPath = tempDir.filePath(QStringLiteral("out.svg"));
    const QString pdfPath = tempDir.filePath(QStringLiteral("out.pdf"));
    QJsonArray exportContent;
    const QJsonObject exportRes = mcp.callTool(QStringLiteral("drawing_export"), {
        {"pngPath", pngPath},
        {"svgPath", svgPath},
        {"pdfPath", pdfPath},
        {"scale", 2},
        {"includeBase64Png", true},
    }, &isErr, &exportContent);
    QVERIFY2(!isErr, qPrintable(exportRes.value(QStringLiteral("text")).toString()));
    QCOMPARE(exportContent.size(), 2);
    QCOMPARE(exportContent.at(1).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("image"));
    QCOMPARE(exportContent.at(1).toObject().value(QStringLiteral("mimeType")).toString(), QStringLiteral("image/png"));
    QVERIFY(QFileInfo(pngPath).size() > 1000);
    QVERIFY(QFileInfo(svgPath).size() > 500);
    QVERIFY(QFileInfo(pdfPath).size() > 500);
    QVERIFY(exportRes.value(QStringLiteral("width")).toInt() > 100);
}

void McpTests::contentLengthFraming() {
    const QString isolatedPipe =
        QStringLiteral("chem-mcp-test-cl-%1").arg(QCoreApplication::applicationPid());
    McpProcessHarness mcp;
    QVERIFY(mcp.start({QStringLiteral("--headless")}, isolatedPipe));

    mcp.sendContentLength({
        {"jsonrpc", QStringLiteral("2.0")},
        {"id", 10},
        {"method", QStringLiteral("initialize")},
        {"params", QJsonObject{{"protocolVersion", QStringLiteral("2025-03-26")}}},
    });
    const QJsonObject initResp = mcp.readContentLengthResponse();
    QCOMPARE(initResp.value(QStringLiteral("id")).toInt(), 10);
    QVERIFY(initResp.contains(QStringLiteral("result")));

    mcp.sendContentLength({
        {"jsonrpc", QStringLiteral("2.0")},
        {"id", 11},
        {"method", QStringLiteral("ping")},
    });
    const QJsonObject pingResp = mcp.readContentLengthResponse();
    QCOMPARE(pingResp.value(QStringLiteral("id")).toInt(), 11);
    QVERIFY(pingResp.contains(QStringLiteral("result")));
}

void McpTests::liveBridgeAndHeadlessFallback() {
    DrawingView liveView;
    liveView.resize(1100, 740);
    const QString testPipe =
        QStringLiteral("chem-mcp-test-live-%1").arg(QCoreApplication::applicationPid());

    LiveBridgeServer bridge([&liveView](const QString& method, const QJsonObject& params, QString* error) -> QJsonObject {
        if (method == QLatin1String("health")) {
            const QJsonObject s = liveView.inspectScene(false, false);
            return {
                {"version", QStringLiteral(CHEM_VERSION)},
                {"pid", QCoreApplication::applicationPid()},
                {"title", QStringLiteral("Live Test Window")},
                {"page", 2},
                {"dirty", false},
                {"itemCount", s.value(QStringLiteral("itemCount"))},
                {"connectionCount", s.value(QStringLiteral("connectionCount"))},
            };
        }
        if (method == QLatin1String("drawing_inspect"))
            return liveView.inspectScene(params.value(QStringLiteral("includePorts")).toBool(true), false);
        if (method == QLatin1String("drawing_apply_operations"))
            return applyCanvasOperations(&liveView, params, error);
        if (method == QLatin1String("drawing_export"))
            return exportCanvas(&liveView, params, QStringLiteral("live-gui"), error);
        if (error) *error = QStringLiteral("unsupported");
        return {};
    });
    QVERIFY(bridge.start(testPipe));

    McpProcessHarness mcp;
    QVERIFY(mcp.start({}, testPipe));
    mcp.request(QStringLiteral("initialize"), {{"protocolVersion", QStringLiteral("2025-03-26")}});
    mcp.sendLine({{"jsonrpc", QStringLiteral("2.0")}, {"method", QStringLiteral("notifications/initialized")}});

    bool isErr = false;
    const QJsonObject h1 = mcp.callTool(QStringLiteral("chem_health"), {}, &isErr);
    QVERIFY2(!isErr, qPrintable(h1.value(QStringLiteral("text")).toString()));
    QCOMPARE(h1.value(QStringLiteral("mode")).toString(), QStringLiteral("live"));
    QCOMPARE(h1.value(QStringLiteral("liveConnected")).toBool(), true);
    QCOMPARE(h1.value(QStringLiteral("title")).toString(), QStringLiteral("Live Test Window"));

    QCOMPARE(liveView.undoStack.count(), 0);
    const QJsonObject opRes = mcp.callTool(QStringLiteral("drawing_apply_operations"), {
        {"operations", QJsonArray{
            QJsonObject{{"op", QStringLiteral("add_apparatus")}, {"id", QStringLiteral("live_beaker")},
                        {"kind", QStringLiteral("studio:beaker")}, {"x", 200}, {"y", 200}},
            QJsonObject{{"op", QStringLiteral("add_text")}, {"id", QStringLiteral("live_lbl")},
                        {"text", QStringLiteral("实时画布")}, {"x", 200}, {"y", 140}},
        }},
    }, &isErr);
    QVERIFY2(!isErr, qPrintable(opRes.value(QStringLiteral("text")).toString()));
    QCOMPARE(opRes.value(QStringLiteral("mode")).toString(), QStringLiteral("live"));
    QCOMPARE(opRes.value(QStringLiteral("itemCount")).toInt(), 2);
    // All ops in one call produce a single undoable command on liveView.undoStack
    QCOMPARE(liveView.undoStack.count(), 1);
    QVERIFY(liveView.findItem(QStringLiteral("live_beaker")) != nullptr);

    // Shut down live bridge and confirm automatic seamless fallback to headless
    bridge.stop();
    const QJsonObject h2 = mcp.callTool(QStringLiteral("chem_health"), {}, &isErr);
    QVERIFY2(!isErr, qPrintable(h2.value(QStringLiteral("text")).toString()));
    QCOMPARE(h2.value(QStringLiteral("mode")).toString(), QStringLiteral("headless"));
    QCOMPARE(h2.value(QStringLiteral("liveConnected")).toBool(), false);
}

void McpTests::v2AutoConnectValidateMoleculeAndCustomPacks() {
    QTemporaryDir libDir;
    QVERIFY(libDir.isValid());
    qputenv("CHEM_USER_LIBRARY_DIR", libDir.path().toUtf8());
    auto cleanupEnv = qScopeGuard([] { qunsetenv("CHEM_USER_LIBRARY_DIR"); });

    McpProcessHarness mcp;
    QVERIFY(mcp.start({QStringLiteral("--headless")}));
    const QJsonObject initResp = mcp.request(QStringLiteral("initialize"), {{"protocolVersion", QStringLiteral("2025-06-18")}});
    QCOMPARE(initResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("protocolVersion")).toString(),
             QStringLiteral("2025-06-18"));
    mcp.sendLine({{"jsonrpc", QStringLiteral("2.0")}, {"method", QStringLiteral("notifications/initialized")}});

    bool isErr = false;
    // structuredContent present in tools/call response
    const QJsonObject rawCall = mcp.request(QStringLiteral("tools/call"), {
        {"name", QStringLiteral("chem_health")},
        {"arguments", QJsonObject{}},
    });
    QVERIFY(rawCall.value(QStringLiteral("result")).toObject().contains(QStringLiteral("structuredContent")));

    // Clear and add stand + clamp + flask + mantle, then auto_connect all pairs!
    mcp.callTool(QStringLiteral("drawing_clear"), {}, &isErr);
    mcp.callTool(QStringLiteral("drawing_apply_operations"), {
        {"operations", QJsonArray{
            QJsonObject{{"op", "add_apparatus"}, {"id", "s1"}, {"kind", "studio:retort-stand"}, {"x", 100}, {"y", 100}},
            QJsonObject{{"op", "add_apparatus"}, {"id", "c1"}, {"kind", "studio:clamp"}, {"x", 220}, {"y", 160}},
            QJsonObject{{"op", "add_apparatus"}, {"id", "f1"}, {"kind", "studio:round-bottom-flask"}, {"x", 360}, {"y", 160}},
            QJsonObject{{"op", "add_apparatus"}, {"id", "m1"}, {"kind", "studio:heating-mantle"}, {"x", 360}, {"y", 300}},
        }},
    }, &isErr);
    QVERIFY(!isErr);

    const QJsonObject ac = mcp.callTool(QStringLiteral("drawing_auto_connect"), {
        {"pairs", QJsonArray{
            QJsonObject{{"from", "s1"}, {"to", "c1"}, {"mode", "assembly"}},
            QJsonObject{{"from", "c1"}, {"to", "f1"}, {"mode", "assembly"}},
            QJsonObject{{"from", "f1"}, {"to", "m1"}, {"mode", "assembly"}},
        }},
    }, &isErr);
    QVERIFY2(!isErr, qPrintable(ac.value(QStringLiteral("text")).toString()));
    QCOMPARE(ac.value(QStringLiteral("connectionCount")).toInt(), 3);

    const QJsonObject valRes = mcp.callTool(QStringLiteral("drawing_validate"), {}, &isErr);
    QVERIFY(!isErr);
    QVERIFY(valRes.value(QStringLiteral("valid")).toBool());

    // Dynamic PNG snapshot resource
    const QJsonObject snapRes = mcp.request(QStringLiteral("resources/read"), {
        {"uri", QStringLiteral("chem://drawing/snapshot.png")},
    });
    const QJsonObject snapContent = snapRes.value(QStringLiteral("result")).toObject()
                                        .value(QStringLiteral("contents")).toArray().first().toObject();
    QCOMPARE(snapContent.value(QStringLiteral("mimeType")).toString(), QStringLiteral("image/png"));
    QVERIFY(QByteArray::fromBase64(snapContent.value(QStringLiteral("blob")).toString().toLatin1()).size() > 1000);

    // Undo / redo history
    const QJsonObject hUndo = mcp.callTool(QStringLiteral("drawing_history"), {{"action", "undo"}}, &isErr);
    QVERIFY(!isErr);
    QVERIFY(hUndo.value(QStringLiteral("canRedo")).toBool());
    const QJsonObject hRedo = mcp.callTool(QStringLiteral("drawing_history"), {{"action", "redo"}}, &isErr);
    QVERIFY(!isErr);
    QVERIFY(hRedo.value(QStringLiteral("canUndo")).toBool());

    // Insert 2D molecule directly onto canvas
    const QJsonObject molIns = mcp.callTool(QStringLiteral("molecule_insert_to_canvas"), {
        {"smiles", QStringLiteral("c1ccccc1O")}, {"x", 600}, {"y", 180},
    }, &isErr);
    QVERIFY2(!isErr, qPrintable(molIns.value(QStringLiteral("text")).toString()));
    QVERIFY(molIns.value(QStringLiteral("inserted")).toBool());

    // Export spec -> import custom -> manage packs
    const QJsonObject spec = mcp.callTool(QStringLiteral("apparatus_export_spec"), {
        {"kind", QStringLiteral("studio:beaker")},
    }, &isErr);
    QVERIFY(!isErr);
    QCOMPARE(spec.value(QStringLiteral("format")).toString(), QStringLiteral("chem-studio-apparatus"));
    QJsonObject customSpec = spec;
    customSpec[QStringLiteral("id")] = QStringLiteral("user:mcp-beaker");
    customSpec[QStringLiteral("name")] = QStringLiteral("MCP 定制烧杯");
    const QJsonObject imp = mcp.callTool(QStringLiteral("apparatus_import_custom"), {
        {"spec", customSpec},
    }, &isErr);
    QVERIFY2(!isErr, qPrintable(imp.value(QStringLiteral("text")).toString()));
    QVERIFY(imp.value(QStringLiteral("imported")).toBool());
    const QJsonObject packs = mcp.callTool(QStringLiteral("apparatus_manage_packs"), {
        {"action", QStringLiteral("list")},
    }, &isErr);
    QVERIFY(!isErr);
    QVERIFY(packs.value(QStringLiteral("packs")).toArray().size() >= 4);
}

QTEST_MAIN(McpTests)
#include "mcp_tests.moc"
