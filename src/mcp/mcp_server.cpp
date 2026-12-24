#include "mcp_server.h"
#include "canvas_actions.h"
#include "live_bridge.h"
#include "core/chemistry.h"
#include "core/document.h"
#include "core/runtime_paths.h"
#include "ui/apparatus_library.h"
#include "ui/apparatus_search.h"
#include "ui/drawing.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QMap>
#include <QPainter>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QSet>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <cmath>
#include <exception>

namespace chem {
namespace {
QJsonObject jsonRpcResult(const QJsonValue& id, const QJsonObject& result) {
    return {
        {"jsonrpc", QStringLiteral("2.0")},
        {"id", id},
        {"result", result},
    };
}

QJsonObject jsonRpcError(const QJsonValue& id, int code, const QString& message) {
    return {
        {"jsonrpc", QStringLiteral("2.0")},
        {"id", id},
        {"error", QJsonObject{{"code", code}, {"message", message}}},
    };
}

QJsonObject propString(const QString& description) {
    return {{"type", QStringLiteral("string")}, {"description", description}};
}

QJsonObject propNumber(const QString& description) {
    return {{"type", QStringLiteral("number")}, {"description", description}};
}

QJsonObject propInt(const QString& description) {
    return {{"type", QStringLiteral("integer")}, {"description", description}};
}

QJsonObject propBool(const QString& description) {
    return {{"type", QStringLiteral("boolean")}, {"description", description}};
}

QJsonObject makeTool(const QString& name, const QString& description, const QJsonObject& properties,
                     const QStringList& required = {}, bool readOnly = false, bool destructive = false,
                     bool idempotent = false) {
    QJsonArray req;
    for (const auto& r : required)
        req.append(r);
    QJsonObject schema{
        {"type", QStringLiteral("object")},
        {"properties", properties},
    };
    if (!req.isEmpty())
        schema[QStringLiteral("required")] = req;
    return {
        {"name", name},
        {"description", description},
        {"inputSchema", schema},
        {"annotations", QJsonObject{
            {"readOnlyHint", readOnly},
            {"destructiveHint", destructive},
            {"idempotentHint", idempotent || readOnly},
            {"openWorldHint", false},
        }},
    };
}

QString categoryCodeName(ElementCategory category) {
    switch (category) {
    case ElementCategory::AlkaliMetal: return QStringLiteral("alkali-metal");
    case ElementCategory::AlkalineEarth: return QStringLiteral("alkaline-earth");
    case ElementCategory::TransitionMetal: return QStringLiteral("transition-metal");
    case ElementCategory::PostTransition: return QStringLiteral("post-transition");
    case ElementCategory::Metalloid: return QStringLiteral("metalloid");
    case ElementCategory::ReactiveNonmetal: return QStringLiteral("reactive-nonmetal");
    case ElementCategory::Halogen: return QStringLiteral("halogen");
    case ElementCategory::NobleGas: return QStringLiteral("noble-gas");
    case ElementCategory::Lanthanide: return QStringLiteral("lanthanide");
    case ElementCategory::Actinide: return QStringLiteral("actinide");
    }
    return QStringLiteral("unknown");
}

QJsonObject elementToJson(const ElementInfo& info) {
    QJsonArray shells;
    for (const int s : info.shells)
        shells.append(s);
    return {
        {"atomicNumber", info.atomicNumber},
        {"symbol", info.symbol},
        {"chineseName", info.chineseName},
        {"englishName", info.englishName},
        {"atomicMass", info.atomicMass},
        {"massDisplay", info.massDisplay},
        {"category", categoryCodeName(info.category)},
        {"categoryName", info.categoryName},
        {"group", info.group},
        {"period", info.period},
        {"block", info.block},
        {"stateAtStp", info.stateAtStp},
        {"electronConfig", info.electronConfig},
        {"shells", shells},
        {"electronegativity", info.electronegativity},
        {"oxidationStates", info.oxidationStates},
        {"meltingPoint", info.meltingPoint},
        {"boilingPoint", info.boilingPoint},
        {"density", info.density},
    };
}

bool saveMoleculeExports(const Molecule& mol, const QJsonObject& args, QJsonObject* result, QString* error) {
    const QString svgPath = args.value(QStringLiteral("svgPath")).toString().trimmed();
    const QString molPath = args.value(QStringLiteral("molPath")).toString().trimmed();
    const QString pngPath = args.value(QStringLiteral("pngPath")).toString().trimmed();
    if (!svgPath.isEmpty()) {
        QDir().mkpath(QFileInfo(svgPath).absolutePath());
        QSaveFile f(svgPath);
        const QByteArray bytes = mol.svg.toUtf8();
        if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
            if (error)
                *error = QStringLiteral("写出分子 SVG 失败: %1").arg(svgPath);
            return false;
        }
        (*result)[QStringLiteral("svgPath")] = QFileInfo(svgPath).absoluteFilePath();
    }
    if (!molPath.isEmpty()) {
        QDir().mkpath(QFileInfo(molPath).absolutePath());
        QSaveFile f(molPath);
        const QString text = !mol.molfile3D.isEmpty() ? mol.molfile3D : mol.molfile;
        const QByteArray bytes = text.toUtf8();
        if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
            if (error)
                *error = QStringLiteral("写出 MOL 文件失败: %1").arg(molPath);
            return false;
        }
        (*result)[QStringLiteral("molPath")] = QFileInfo(molPath).absoluteFilePath();
    }
    if (!pngPath.isEmpty()) {
        QDir().mkpath(QFileInfo(pngPath).absolutePath());
        QSvgRenderer renderer(mol.svg.toUtf8());
        renderer.setAspectRatioMode(Qt::KeepAspectRatio);
        QImage image(1280, 960, QImage::Format_ARGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        renderer.render(&painter);
        painter.end();
        if (!image.save(pngPath)) {
            if (error)
                *error = QStringLiteral("写出分子 PNG 失败: %1").arg(pngPath);
            return false;
        }
        (*result)[QStringLiteral("pngPath")] = QFileInfo(pngPath).absoluteFilePath();
    }
    return true;
}

bool exportViaDirectWriteSubprocess(DrawingView* view, const QJsonObject& projectEnvelope,
                                    const QJsonObject& params, QJsonObject* result,
                                    QString* error, QByteArray* outPngBytes) {
    const QString exePath = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("ChemStudio.exe"));
    if (!QFileInfo::exists(exePath)) {
        if (error)
            *error = QStringLiteral("未找到同级 ChemStudio.exe，无法使用 DirectWrite 子进程导出");
        return false;
    }
    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        if (error)
            *error = QStringLiteral("无法创建临时导出目录");
        return false;
    }
    QJsonObject state = projectEnvelope;
    state[QStringLiteral("drawing")] = view->state();
    state[QStringLiteral("page")] = 2;
    const QString chemPath = tempDir.filePath(QStringLiteral("render.chem"));
    QString saveErr;
    if (!saveProject(chemPath, state, &saveErr)) {
        if (error)
            *error = saveErr;
        return false;
    }

    const QString pngPath = params.value(QStringLiteral("pngPath")).toString().trimmed();
    const QString svgPath = params.value(QStringLiteral("svgPath")).toString().trimmed();
    const QString pdfPath = params.value(QStringLiteral("pdfPath")).toString().trimmed();
    const int scale = qBound(1, params.value(QStringLiteral("scale")).toInt(2), 8);
    const bool includeBase64Png = params.value(QStringLiteral("includeBase64Png")).toBool(false);

    if (pngPath.isEmpty() && svgPath.isEmpty() && pdfPath.isEmpty() && !includeBase64Png) {
        if (error)
            *error = QStringLiteral("请至少指定 pngPath、svgPath、pdfPath 或 includeBase64Png=true");
        return false;
    }

    QString targetPng = pngPath;
    if (targetPng.isEmpty() && includeBase64Png)
        targetPng = tempDir.filePath(QStringLiteral("preview.png"));

    QJsonObject out{
        {"renderer", QStringLiteral("directwrite")},
        {"scale", scale},
    };

    if (!targetPng.isEmpty() || !svgPath.isEmpty()) {
        QStringList procArgs{QStringLiteral("--open"), chemPath};
        if (!targetPng.isEmpty()) {
            QDir().mkpath(QFileInfo(targetPng).absolutePath());
            procArgs << QStringLiteral("--export-png") << targetPng
                     << QStringLiteral("--scale") << QString::number(scale);
        }
        if (!svgPath.isEmpty()) {
            QDir().mkpath(QFileInfo(svgPath).absolutePath());
            procArgs << QStringLiteral("--export-svg") << svgPath;
        }
        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.remove(QStringLiteral("QT_QPA_PLATFORM"));
        proc.setProcessEnvironment(env);
        proc.start(exePath, procArgs);
        if (!proc.waitForFinished(60000) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
            if (error)
                *error = QStringLiteral("ChemStudio.exe DirectWrite 导出失败: %1")
                             .arg(QString::fromUtf8(proc.readAllStandardError()).trimmed());
            return false;
        }
        if (!pngPath.isEmpty()) {
            const QImage img(pngPath);
            out[QStringLiteral("pngPath")] = QFileInfo(pngPath).absoluteFilePath();
            out[QStringLiteral("pngBytes")] = QFileInfo(pngPath).size();
            if (!img.isNull()) {
                out[QStringLiteral("width")] = img.width();
                out[QStringLiteral("height")] = img.height();
            }
        }
        if (!svgPath.isEmpty()) {
            out[QStringLiteral("svgPath")] = QFileInfo(svgPath).absoluteFilePath();
            out[QStringLiteral("svgBytes")] = QFileInfo(svgPath).size();
        }
        if (includeBase64Png && !targetPng.isEmpty()) {
            QFile f(targetPng);
            if (f.open(QIODevice::ReadOnly)) {
                QByteArray bytes = f.readAll();
                if (outPngBytes)
                    *outPngBytes = bytes;
                const QImage img = QImage::fromData(bytes, "PNG");
                if (!out.contains(QStringLiteral("width")) && !img.isNull()) {
                    out[QStringLiteral("width")] = img.width();
                    out[QStringLiteral("height")] = img.height();
                }
            }
        }
    }

    if (!pdfPath.isEmpty()) {
        QDir().mkpath(QFileInfo(pdfPath).absolutePath());
        if (!view->exportPdf(pdfPath)) {
            if (error)
                *error = QStringLiteral("导出 PDF 失败: %1").arg(pdfPath);
            return false;
        }
        out[QStringLiteral("pdfPath")] = QFileInfo(pdfPath).absoluteFilePath();
        out[QStringLiteral("pdfBytes")] = QFileInfo(pdfPath).size();
    }

    *result = out;
    return true;
}
} // namespace

McpServer::McpServer(bool forceHeadlessMode, QString pipeName, QObject* parent)
    : QObject(parent),
      forceHeadless(forceHeadlessMode),
      bridgePipeName(pipeName.trimmed().isEmpty() ? defaultLiveBridgeName() : pipeName.trimmed()) {
    resetHeadlessWorkspace();
}

McpServer::~McpServer() = default;

void McpServer::resetHeadlessWorkspace(const QString& title) {
    headlessProjectPath.clear();
    headlessProject = {
        {"name", title.trimmed().isEmpty() ? QStringLiteral("未命名化学文稿") : title.trimmed()},
        {"editor", QString()},
        {"reaction", QStringLiteral("H2 + O2 -> H2O")},
        {"smiles", QStringLiteral("CCO")},
        {"masses", QJsonArray{}},
        {"moleculeSourceMol", QString()},
        {"moleculeView", 0},
        {"structureDocument", QJsonObject{}},
        {"moleculeSourceIsDrawing", false},
        {"drawing", QJsonArray{}},
        {"snippets", QJsonArray{}},
        {"page", 2},
    };
    if (ownedDrawing)
        ownedDrawing->restore({});
}

DrawingView* McpServer::headlessDrawing() {
    if (!ownedDrawing) {
        ownedDrawing = std::make_unique<DrawingView>();
        ownedDrawing->resize(1100, 740);
        const QJsonArray saved = headlessProject.value(QStringLiteral("drawing")).toArray();
        if (!saved.isEmpty())
            ownedDrawing->restore(saved);
    }
    return ownedDrawing.get();
}

ApparatusSearchIndex* McpServer::searchIndex() {
    if (!ownedSearchIndex)
        ownedSearchIndex = std::make_unique<ApparatusSearchIndex>(apparatusSearchEntries());
    return ownedSearchIndex.get();
}

bool McpServer::tryLiveCall(const QString& method, const QJsonObject& params, QJsonObject* result,
                            QString* error, bool* connected) {
    if (connected)
        *connected = false;
    if (forceHeadless)
        return false;
    return LiveBridgeClient::call(method, params, result, error, connected, bridgePipeName);
}

QJsonObject McpServer::handleJsonRpc(const QJsonObject& request, bool* hasResponse) {
    const QString method = request.value(QStringLiteral("method")).toString();
    const bool hasId = request.contains(QLatin1String("id"));
    const QJsonValue id = request.value(QLatin1String("id"));
    const bool isNotification = !hasId || method.startsWith(QLatin1String("notifications/"));

    if (isNotification) {
        if (hasResponse)
            *hasResponse = false;
        return {};
    }
    if (hasResponse)
        *hasResponse = true;

    if (method.isEmpty())
        return jsonRpcError(id, -32600, QStringLiteral("Invalid JSON-RPC request: missing method"));

    const QJsonObject params = request.value(QStringLiteral("params")).toObject();

    if (method == QLatin1String("initialize")) {
        const QString requested = params.value(QStringLiteral("protocolVersion")).toString();
        static const QStringList supported{
            QStringLiteral("2025-06-18"),
            QStringLiteral("2025-03-26"),
            QStringLiteral("2024-11-05"),
        };
        if (supported.contains(requested))
            negotiatedProtocolVersion = requested;
        return jsonRpcResult(id, {
            {"protocolVersion", negotiatedProtocolVersion},
            {"capabilities", QJsonObject{
                {"tools", QJsonObject{{"listChanged", true}}},
                {"resources", QJsonObject{{"subscribe", false}, {"listChanged", true}}},
                {"prompts", QJsonObject{{"listChanged", false}}},
            }},
            {"serverInfo", QJsonObject{
                {"name", QStringLiteral("chem-studio")},
                {"version", QStringLiteral(CHEM_VERSION)},
            }},
            {"instructions",
             QStringLiteral("Chem Studio MCP v2 supports Hybrid Mode (Live GUI pipe or Headless workbench), 26 tools with structuredContent, 5 expert assembly prompts, dynamic apparatus/snapshot resources, and .chemapp/.chempack custom apparatus & skin pack management.")},
        });
    }

    if (method == QLatin1String("ping"))
        return jsonRpcResult(id, QJsonObject{});

    if (method == QLatin1String("tools/list"))
        return jsonRpcResult(id, {{"tools", toolDefinitions()}});

    if (method == QLatin1String("tools/call")) {
        const QString name = params.value(QStringLiteral("name")).toString();
        const QJsonObject args = params.value(QStringLiteral("arguments")).toObject();
        QString toolError;
        QByteArray pngBytes;
        QJsonObject res;
        try {
            res = dispatchTool(name, args, &toolError, &pngBytes);
        } catch (const std::exception& ex) {
            toolError = QString::fromUtf8(ex.what());
        }
        if (!toolError.isEmpty()) {
            return jsonRpcResult(id, {
                {"content", QJsonArray{QJsonObject{{"type", QStringLiteral("text")}, {"text", toolError}}}},
                {"isError", true},
            });
        }
        QJsonArray content{
            QJsonObject{
                {"type", QStringLiteral("text")},
                {"text", QString::fromUtf8(QJsonDocument(res).toJson(QJsonDocument::Indented))},
            },
        };
        if (!pngBytes.isEmpty()) {
            content.append(QJsonObject{
                {"type", QStringLiteral("image")},
                {"data", QString::fromLatin1(pngBytes.toBase64())},
                {"mimeType", QStringLiteral("image/png")},
            });
        }
        return jsonRpcResult(id, {
            {"content", content},
            {"structuredContent", res},
        });
    }

    if (method == QLatin1String("prompts/list"))
        return jsonRpcResult(id, {{"prompts", promptDefinitions()}});

    if (method == QLatin1String("prompts/get")) {
        const QString pname = params.value(QStringLiteral("name")).toString();
        const QJsonObject pargs = params.value(QStringLiteral("arguments")).toObject();
        QString pErr;
        const QJsonObject promptObj = getPrompt(pname, pargs, &pErr);
        if (!pErr.isEmpty())
            return jsonRpcError(id, -32602, pErr);
        return jsonRpcResult(id, promptObj);
    }

    if (method == QLatin1String("resources/list"))
        return jsonRpcResult(id, {{"resources", resourceDefinitions()}});

    if (method == QLatin1String("resources/templates/list"))
        return jsonRpcResult(id, {{"resourceTemplates", resourceTemplateDefinitions()}});

    if (method == QLatin1String("resources/read")) {
        const QString uri = params.value(QStringLiteral("uri")).toString();
        QString resError;
        QByteArray blob;
        QString mime;
        const QJsonObject contentObj = readResource(uri, &resError, &blob, &mime);
        if (!resError.isEmpty())
            return jsonRpcError(id, -32602, resError);
        if (!blob.isEmpty()) {
            return jsonRpcResult(id, {
                {"contents", QJsonArray{
                    QJsonObject{
                        {"uri", uri},
                        {"mimeType", mime.isEmpty() ? QStringLiteral("application/octet-stream") : mime},
                        {"blob", QString::fromLatin1(blob.toBase64())},
                    },
                }},
            });
        }
        return jsonRpcResult(id, {
            {"contents", QJsonArray{
                QJsonObject{
                    {"uri", uri},
                    {"mimeType", QStringLiteral("application/json")},
                    {"text", QString::fromUtf8(QJsonDocument(contentObj).toJson(QJsonDocument::Indented))},
                },
            }},
        });
    }

    return jsonRpcError(id, -32601, QStringLiteral("Method not found: %1").arg(method));
}

QJsonArray McpServer::toolDefinitions() const {
    return {
        makeTool(QStringLiteral("chem_health"),
                 QStringLiteral("检查 Chem Studio 运行状态：检测本机 GUI 是否在线（实时桥接模式或无头模式）、版本与器材库规模。"),
                 {}),
        makeTool(QStringLiteral("chem_project_info"),
                 QStringLiteral("获取当前工作区或指定 .chem 项目文件的基础信息（标题、页面、反应式、SMILES、图形和连接统计）。"),
                 {{"projectPath", propString(QStringLiteral("可选，指定磁盘上的 .chem 文件只读检查"))}}),
        makeTool(QStringLiteral("chem_project_open"),
                 QStringLiteral("打开一个 .chem 项目文件到当前实时画布（或无头会话）。"),
                 {{"path", propString(QStringLiteral(".chem 项目文件路径"))},
                  {"page", propInt(QStringLiteral("可选，切换到指定页面索引 0..5，实验绘图为 2"))}},
                 {QStringLiteral("path")}),
        makeTool(QStringLiteral("chem_project_save"),
                 QStringLiteral("保存当前工作区到指定 .chem 项目文件。"),
                 {{"path", propString(QStringLiteral("可选，目标 .chem 路径；实时模式下若已有当前文件可省略"))}}),
        makeTool(QStringLiteral("chem_project_new"),
                 QStringLiteral("重置当前工作区为干净新项目（无阻塞弹窗）。"),
                 {{"title", propString(QStringLiteral("可选，新项目标题"))},
                  {"page", propInt(QStringLiteral("可选，默认页面索引，默认为 2（实验绘图）"))}}),
        makeTool(QStringLiteral("apparatus_search"),
                 QStringLiteral("使用 Chem Studio 离线 BGE-small-zh 语义检索与关键词混合检索引擎搜索 400+ 种实验器材（化学/生化/物理/标注）。"),
                 {{"query", propString(QStringLiteral("自然语言或关键词查询，如 '三颈圆底烧瓶'、'直形冷凝管'、'抽滤'"))},
                  {"domain", propString(QStringLiteral("可选领域过滤，如 reaction/separation/connectors/thermal/measurement/biochemistry/electrical/physics/support/annotation"))},
                  {"category", propString(QStringLiteral("可选二级分类名称过滤"))},
                  {"limit", propInt(QStringLiteral("返回最大数量，默认 15，最大 50"))}},
                 {QStringLiteral("query")}),
        makeTool(QStringLiteral("apparatus_list_catalog"),
                 QStringLiteral("列出可用器材目录，支持按领域与分类过滤及分页浏览，同时返回全部可用领域与分类列表。"),
                 {{"domain", propString(QStringLiteral("可选领域过滤"))},
                  {"category", propString(QStringLiteral("可选分类过滤"))},
                  {"includeHidden", propBool(QStringLiteral("是否包含仅用于旧版兼容的隐藏器材，默认 false"))},
                  {"offset", propInt(QStringLiteral("分页起始偏移，默认 0"))},
                  {"limit", propInt(QStringLiteral("每页数量，默认 100，最大 500"))}}),
        makeTool(QStringLiteral("apparatus_inspect"),
                 QStringLiteral("查询指定器材 ID 的几何尺寸、全部端口坐标/朝向/口径/类型，以及是否支持口数、孔数、液位、蒸汽和文字覆写。"),
                 {{"kind", propString(QStringLiteral("器材类型 ID，例如 studio:round-bottom-flask、studio:liebig-condenser、lab:water-bath-multi"))}},
                 {QStringLiteral("kind")}),
        makeTool(QStringLiteral("drawing_inspect"),
                 QStringLiteral("检查画布中所有已摆放图形、当前场景坐标、端口实时场景坐标、已建立连接及整体包围盒。"),
                 {{"includePorts", propBool(QStringLiteral("是否返回各图形每个接口的实时场景坐标与占用状态，默认 true"))},
                  {"includeArtwork", propBool(QStringLiteral("是否包含各图形 SVG 源码（体积较大），默认 false"))},
                  {"projectPath", propString(QStringLiteral("可选，只读检查指定 .chem 文件而非当前会话"))}}),
        makeTool(QStringLiteral("drawing_clear"),
                 QStringLiteral("清空实验绘图画布，或加载内置示例装置图（可单步撤销）。"),
                 {{"loadExample", propBool(QStringLiteral("为 true 时加载内置示例装置，默认 false"))},
                  {"switchToDrawing", propBool(QStringLiteral("实时模式下是否自动切换到实验绘图页，默认 true"))}}),
        makeTool(QStringLiteral("drawing_apply_operations"),
                 QStringLiteral("批量对实验绘图画布执行原子操作：添加器材/文本/图片、设置液位与双相液色/翻转/口数/孔数/蒸汽/文字覆写、端口装配连接与插入深度、柔性探头端点移动、断开、对齐分布与删除。"),
                 {{"operations", QJsonObject{
                       {"type", QStringLiteral("array")},
                       {"description", QStringLiteral("操作数组。每项含 op 字段，支持: add_apparatus, add_text, add_image, update_item, move_flexible_port, set_custom_port, connect, disconnect, delete_items, align, distribute, arrange, fit_view")},
                       {"items", QJsonObject{{"type", QStringLiteral("object")}}},
                   }},
                  {"atomic", propBool(QStringLiteral("默认为 true，任意操作失败时整体回滚"))},
                  {"clearFirst", propBool(QStringLiteral("执行前是否先清空画布，默认 false"))},
                  {"fitView", propBool(QStringLiteral("执行完毕后是否自动缩放适配视口，默认 false"))},
                  {"switchToDrawing", propBool(QStringLiteral("实时模式下是否切换到实验绘图页，默认 true"))},
                  {"projectPath", propString(QStringLiteral("可选，直接读写指定 .chem 文件"))},
                  {"createIfMissing", propBool(QStringLiteral("配合 projectPath 使用：文件不存在时是否新建，默认 false"))}},
                 {QStringLiteral("operations")}),
        makeTool(QStringLiteral("drawing_check_connection"),
                 QStringLiteral("在不改动画布的前提下检查两个器材的特定端口或全部端口组合是否兼容连接（刚性接头/插入/支撑/软管/导线/光路）。"),
                 {{"from", propString(QStringLiteral("源器材实例 ID"))},
                  {"fromPort", propString(QStringLiteral("可选，源端口名；留空时返回全部兼容端口对"))},
                  {"to", propString(QStringLiteral("目标器材实例 ID"))},
                  {"toPort", propString(QStringLiteral("可选，目标端口名"))},
                  {"mode", propString(QStringLiteral("连接模式：automatic（默认）/ hose / assembly"))},
                  {"projectPath", propString(QStringLiteral("可选，在指定 .chem 文件上下文中检查"))}},
                 {QStringLiteral("from"), QStringLiteral("to")}),
        makeTool(QStringLiteral("drawing_export"),
                 QStringLiteral("将当前画布或指定 .chem 文件导出为高清 PNG（可选直接附带 MCP 图片预览块）、纯矢量 SVG 与 A4 PDF。"),
                 {{"pngPath", propString(QStringLiteral("可选，PNG 输出路径"))},
                  {"svgPath", propString(QStringLiteral("可选，SVG 输出路径"))},
                  {"pdfPath", propString(QStringLiteral("可选，PDF 输出路径"))},
                  {"scale", propInt(QStringLiteral("PNG 缩放倍率 1..8，默认 2"))},
                  {"includeBase64Png", propBool(QStringLiteral("为 true 时在 MCP 结果中额外返回可视觉检视的 PNG 图像块，默认 false"))},
                  {"renderer", propString(QStringLiteral("无头渲染引擎：qt（默认，最快）或 directwrite（调用 ChemStudio.exe 子进程）"))},
                  {"projectPath", propString(QStringLiteral("可选，直接导出指定 .chem 文件"))}},
                 {}, true, false, true),
        makeTool(QStringLiteral("drawing_auto_connect"),
                 QStringLiteral("自动挑选两个器材间最合适的空闲兼容接口并完成吸附连接（优先刚性装配），支持单对或批量 pairs。"),
                 {{"from", propString(QStringLiteral("源器材实例 ID"))},
                  {"to", propString(QStringLiteral("目标器材实例 ID"))},
                  {"mode", propString(QStringLiteral("可选：automatic（默认）/ assembly / hose"))},
                  {"pairs", QJsonObject{{"type", QStringLiteral("array")}, {"description", QStringLiteral("可选批量连接对 [{from, to, mode}]")}}},
                  {"atomic", propBool(QStringLiteral("默认为 true"))},
                  {"fitView", propBool(QStringLiteral("默认 false"))},
                  {"switchToDrawing", propBool(QStringLiteral("默认 true"))}}),
        makeTool(QStringLiteral("drawing_validate"),
                 QStringLiteral("自动体检画布：检测跨装配体明显重叠（已扣除电热套/铁架台中空区域）、未接流体/磨口端口与异常缩放。"),
                 {{"projectPath", propString(QStringLiteral("可选，指定 .chem 文件进行只读体检"))}},
                 {}, true, false, true),
        makeTool(QStringLiteral("drawing_history"),
                 QStringLiteral("查询当前画布撤销栈状态或执行 undo / redo。"),
                 {{"action", propString(QStringLiteral("status（默认）/ undo / redo"))}}),
        makeTool(QStringLiteral("drawing_get_selection"),
                 QStringLiteral("获取当前画布选中的器材列表及坐标/旋转/缩放。"),
                 {}, {}, true, false, true),
        makeTool(QStringLiteral("molecule_insert_to_canvas"),
                 QStringLiteral("使用 Open Babel 将 SMILES 或 MOL 生成的 2D 矢量分子结构图直接插入实验绘图画布。"),
                 {{"smiles", propString(QStringLiteral("可选 SMILES 字符串"))},
                  {"molfile", propString(QStringLiteral("可选 MOL 文本"))},
                  {"x", propNumber(QStringLiteral("画布 X 坐标，默认 200"))},
                  {"y", propNumber(QStringLiteral("画布 Y 坐标，默认 200"))},
                  {"switchToDrawing", propBool(QStringLiteral("默认 true"))}}),
        makeTool(QStringLiteral("apparatus_export_spec"),
                 QStringLiteral("将任意内置或自定义器材导出为开放标准 .chemapp.json v1 定义（含尺寸、端口、液腔与 SVG）。"),
                 {{"kind", propString(QStringLiteral("器材类型 ID"))},
                  {"outputPath", propString(QStringLiteral("可选，写出到磁盘路径"))}},
                 {QStringLiteral("kind")}, true, false, true),
        makeTool(QStringLiteral("apparatus_import_custom"),
                 QStringLiteral("导入自定义器材 (.chemapp.json / .chemapp) 或器材包/皮肤包 (.chempack / 目录) 或内联 spec JSON，并热重载器材库与 GUI 面板。"),
                 {{"path", propString(QStringLiteral("可选，磁盘上的 .chemapp.json / .chemapp / .chempack 或目录路径"))},
                  {"spec", QJsonObject{{"type", QStringLiteral("object")}, {"description", QStringLiteral("可选，内联 .chemapp.json v1 对象")}}}}),
        makeTool(QStringLiteral("apparatus_manage_packs"),
                 QStringLiteral("管理已安装器材包与外观皮肤包（列出包、一键切换 Banana 3/自定义皮肤包或移除自定义器材/包）。"),
                 {{"action", propString(QStringLiteral("list（默认）/ set_skin / remove"))},
                  {"packId", propString(QStringLiteral("切换或移除时的包 ID；set_skin 传空字符串恢复标准矢量 SVG"))},
                  {"id", propString(QStringLiteral("remove 时可选的单个自定义器材 ID"))}}),
        makeTool(QStringLiteral("chemistry_balance_reaction"),
                 QStringLiteral("配平化学方程式、检验元素与电荷守恒，支持按指定物质量或质量进行化学计量换算，并可选择同步到实时 GUI。"),
                 {{"equation", propString(QStringLiteral("化学方程式，如 'Cu + HNO3 -> Cu(NO3)2 + NO + H2O' 或 'N2 + H2 <=> NH3'"))},
                  {"knownFormula", propString(QStringLiteral("可选，用于计量计算的已知物质化学式"))},
                  {"knownSpeciesIndex", propInt(QStringLiteral("可选，反应物从 0 起的索引（当未指定 knownFormula 时生效）"))},
                  {"knownMassGrams", propNumber(QStringLiteral("可选，已知物质质量（克）"))},
                  {"knownMoles", propNumber(QStringLiteral("可选，已知物质物质的量（mol）"))},
                  {"syncToGui", propBool(QStringLiteral("可选，同步方程式到运行中的 Chem Studio 窗口"))}},
                 {QStringLiteral("equation")}),
        makeTool(QStringLiteral("chemistry_analyze_formula"),
                 QStringLiteral("解析并规范化化学式/离子式，计算精确摩尔质量、电荷与各元素质量分数，同时输出 Unicode/HTML/LaTeX 排版。"),
                 {{"formula", propString(QStringLiteral("化学式或水合物/离子式，如 'CuSO4·5H2O'、'Cr2O7^2-'"))}},
                 {QStringLiteral("formula")}),
        makeTool(QStringLiteral("chemistry_element_info"),
                 QStringLiteral("查询元素周期表 1–118 号元素的完整物化数据（原子量、电子排布、电子层、电负性、氧化态、熔沸点、密度、中文名等），或按周期/族/类别筛选。"),
                 {{"atomicNumber", propInt(QStringLiteral("可选，原子序数 1..118"))},
                  {"symbol", propString(QStringLiteral("可选，元素符号，如 'Fe'、'Cu'"))},
                  {"name", propString(QStringLiteral("可选，中文或英文元素名称，如 '铁'、'Sodium'"))},
                  {"category", propString(QStringLiteral("可选类别过滤，如 transition-metal, halogen, noble-gas"))},
                  {"period", propInt(QStringLiteral("可选周期过滤 1..7"))},
                  {"group", propInt(QStringLiteral("可选族过滤 1..18"))}}),
        makeTool(QStringLiteral("molecule_from_smiles"),
                 QStringLiteral("通过 Open Babel 将 SMILES 字符串解析为规范 SMILES、分子式、精确质量、MOL (V2000/3D) 与二维结构图 SVG/PNG。"),
                 {{"smiles", propString(QStringLiteral("SMILES 字符串，如 'CC(=O)Oc1ccccc1C(=O)O'"))},
                  {"build3D", propBool(QStringLiteral("是否生成 3D 构象 molfile3D，默认 false"))},
                  {"svgPath", propString(QStringLiteral("可选，导出分子 2D SVG 文件路径"))},
                  {"molPath", propString(QStringLiteral("可选，导出 MOL 文件路径"))},
                  {"pngPath", propString(QStringLiteral("可选，导出分子 2D PNG 文件路径"))},
                  {"syncToGui", propBool(QStringLiteral("可选，同步 SMILES 到运行中的 Chem Studio 窗口"))}},
                 {QStringLiteral("smiles")}),
        makeTool(QStringLiteral("molecule_from_molfile"),
                 QStringLiteral("从 MOL (V2000/V3000) 文本或文件路径解析分子结构、规范 SMILES、质量，并可导出 SVG/PNG 或构建 3D 构象。"),
                 {{"molfile", propString(QStringLiteral("可选，MOL 文件全文内容"))},
                  {"molPath", propString(QStringLiteral("可选，磁盘上的 .mol 文件路径"))},
                  {"build3D", propBool(QStringLiteral("是否生成 3D 构象 molfile3D，默认 false"))},
                  {"svgPath", propString(QStringLiteral("可选，导出 SVG 文件路径"))},
                  {"pngPath", propString(QStringLiteral("可选，导出 PNG 文件路径"))}}),
    };
}

QJsonArray McpServer::resourceDefinitions() const {
    return {
        QJsonObject{
            {"uri", QStringLiteral("chem://catalog/summary")},
            {"name", QStringLiteral("Chem Studio Apparatus Catalog Summary")},
            {"description", QStringLiteral("438+ 项全矢量/自定义器材清单统计、领域与分类分布")},
            {"mimeType", QStringLiteral("application/json")},
        },
        QJsonObject{
            {"uri", QStringLiteral("chem://workspace/state")},
            {"name", QStringLiteral("Chem Studio Workspace State")},
            {"description", QStringLiteral("当前工作区模式（live/headless）、项目摘要与画布统计")},
            {"mimeType", QStringLiteral("application/json")},
        },
        QJsonObject{
            {"uri", QStringLiteral("chem://custom/packs")},
            {"name", QStringLiteral("Installed Apparatus & Skin Packs")},
            {"description", QStringLiteral("已安装的内置/自定义器材包与当前激活的外观皮肤包")},
            {"mimeType", QStringLiteral("application/json")},
        },
    };
}

QJsonArray McpServer::resourceTemplateDefinitions() const {
    return {
        QJsonObject{
            {"uriTemplate", QStringLiteral("chem://apparatus/{id}")},
            {"name", QStringLiteral("Apparatus Geometry & Ports")},
            {"description", QStringLiteral("查询任意器材 ID 的几何尺寸、端口与可调参数")},
            {"mimeType", QStringLiteral("application/json")},
        },
        QJsonObject{
            {"uriTemplate", QStringLiteral("chem://apparatus/{id}/chemapp")},
            {"name", QStringLiteral("Apparatus Standard Spec (.chemapp.json)")},
            {"description", QStringLiteral("导出任意器材为标准 .chemapp.json v1 定义")},
            {"mimeType", QStringLiteral("application/json")},
        },
        QJsonObject{
            {"uriTemplate", QStringLiteral("chem://drawing/snapshot.png")},
            {"name", QStringLiteral("Current Canvas PNG Snapshot")},
            {"description", QStringLiteral("获取当前实验绘图画布 PNG 实时快照")},
            {"mimeType", QStringLiteral("image/png")},
        },
    };
}

QJsonArray McpServer::promptDefinitions() const {
    auto p = [](const QString& name, const QString& desc, const QJsonArray& args = {}) {
        return QJsonObject{{"name", name}, {"description", desc}, {"arguments", args}};
    };
    return {
        p(QStringLiteral("assemble_distillation"),
          QStringLiteral("使用标准磨口器材装配常压蒸馏装置（圆底烧瓶+分馏柱/蒸馏头+直形冷凝管+接收瓶+加热套/铁架台）并执行体检。"),
          {QJsonObject{{"name", QStringLiteral("liquid")}, {"description", QStringLiteral("可选，蒸馏液体名称")}, {"required", false}}}),
        p(QStringLiteral("assemble_reflux"),
          QStringLiteral("装配加热回流装置（铁架台+万能夹+圆底烧瓶+球形冷凝管+内凹半球形电热套）并检查液面与磁力搅拌子。") ),
        p(QStringLiteral("assemble_titration"),
          QStringLiteral("装配酸碱滴定装置（滴定管+滴定管夹+铁架台+锥形瓶）。")),
        p(QStringLiteral("assemble_filtration"),
          QStringLiteral("装配过滤装置（过滤漏斗/布氏漏斗+铁圈/抽滤瓶+烧杯）。")),
        p(QStringLiteral("balance_and_stoichiometry"),
          QStringLiteral("配平化学方程式并执行化学计量质量/摩尔换算。"),
          {QJsonObject{{"name", QStringLiteral("equation")}, {"description", QStringLiteral("化学方程式")}, {"required", true}}}),
    };
}

QJsonObject McpServer::getPrompt(const QString& name, const QJsonObject& args, QString* error) const {
    auto singleUserMsg = [](const QString& desc, const QString& text) {
        return QJsonObject{
            {"description", desc},
            {"messages", QJsonArray{QJsonObject{
                {"role", QStringLiteral("user")},
                {"content", QJsonObject{{"type", QStringLiteral("text")}, {"text", text}}},
            }}},
        };
    };
    if (name == QLatin1String("assemble_distillation")) {
        const QString liq = args.value(QStringLiteral("liquid")).toString(QStringLiteral("乙醇/水混合液"));
        return singleUserMsg(QStringLiteral("常压蒸馏装置装配"),
                             QStringLiteral("请在 Chem Studio 画布中装配用于「%1」的常压蒸馏装置：\n"
                                            "1. 使用 apparatus_search/apparatus_inspect 确认 studio:round-bottom-flask、lab:standard-distillation-head、studio:liebig-condenser、lab:vacuum-receiver-adapter、studio:conical-flask、studio:heating-mantle、studio:retort-stand 与 studio:clamp 的端口；\n"
                                            "2. 使用 drawing_apply_operations 摆放并设置液位；\n"
                                            "3. 优先使用 auto_connect / connect 完成刚性磨口与夹持对接；\n"
                                            "4. 调用 drawing_validate 检查重叠与悬空接口，再用 drawing_export(includeBase64Png=true) 检查成图。").arg(liq));
    }
    if (name == QLatin1String("assemble_reflux")) {
        return singleUserMsg(QStringLiteral("加热回流装置装配"),
                             QStringLiteral("请在 Chem Studio 画布中装配回流装置：studio:retort-stand + studio:clamp + studio:round-bottom-flask（含 liquidLevel=0.45 与 studio:stirbar2）+ studio:allihn（上方回流）+ studio:heating-mantle（base 对接 surface 同心嵌套），完成后运行 drawing_validate 并导出 PNG 预览。"));
    }
    if (name == QLatin1String("assemble_titration")) {
        return singleUserMsg(QStringLiteral("酸碱滴定装置装配"),
                             QStringLiteral("请在 Chem Studio 画布中装配滴定装置：studio:retort-stand + studio:burette-clamp + studio:burette（通过 grip-site 夹持）+ 下方 studio:conical-flask，完成后运行 drawing_validate 并导出 PNG 预览。"));
    }
    if (name == QLatin1String("assemble_filtration")) {
        return singleUserMsg(QStringLiteral("过滤装置装配"),
                             QStringLiteral("请在 Chem Studio 画布中装配过滤装置：studio:retort-stand + studio:retort-ring + studio:filter-funnel + studio:beaker（含液体），完成后运行 drawing_validate 并导出 PNG 预览。"));
    }
    if (name == QLatin1String("balance_and_stoichiometry")) {
        const QString eq = args.value(QStringLiteral("equation")).toString(QStringLiteral("Cu + HNO3 -> Cu(NO3)2 + NO + H2O"));
        return singleUserMsg(QStringLiteral("配平与计量"),
                             QStringLiteral("请调用 chemistry_balance_reaction 配平「%1」，检验元素与电荷守恒，并用表格列出各物种化学计量关系。").arg(eq));
    }
    if (error)
        *error = QStringLiteral("未知 Prompt 名称: %1").arg(name);
    return {};
}

QJsonObject McpServer::readResource(const QString& uri, QString* error, QByteArray* outBlob, QString* outMime) {
    if (uri == QLatin1String("chem://catalog/summary")) {
        const auto defs = apparatusDefinitions();
        int studioCount = 0, labCount = 0, bioCount = 0, physicsCount = 0, basicCount = 0, customCount = 0, visibleCount = 0;
        QMap<QString, int> byDomain;
        for (const auto& d : defs) {
            if (d.catalogVisible)
                ++visibleCount;
            const auto* art = findArtwork(d.id);
            if (art && art->isCustom) ++customCount;
            else if (d.id.startsWith(QLatin1String("studio:"))) ++studioCount;
            else if (d.id.startsWith(QLatin1String("lab:"))) ++labCount;
            else if (d.id.startsWith(QLatin1String("bio:"))) ++bioCount;
            else if (d.id.startsWith(QLatin1String("physics:"))) ++physicsCount;
            else if (!d.id.contains(':')) ++basicCount;
            if (!d.domain.isEmpty())
                byDomain[d.domain] += 1;
        }
        QJsonObject domainJson;
        for (auto it = byDomain.cbegin(); it != byDomain.cend(); ++it)
            domainJson[it.key()] = it.value();
        return {
            {"totalDefinitions", defs.size()},
            {"catalogVisibleCount", visibleCount},
            {"activeSkinPack", activeSkinPack()},
            {"packs", QJsonObject{
                {"studio", studioCount},
                {"laboratory", labCount},
                {"biochemistry", bioCount},
                {"physics", physicsCount},
                {"custom", customCount},
                {"basic", basicCount},
            }},
            {"domains", domainJson},
        };
    }
    if (uri == QLatin1String("chem://workspace/state")) {
        QString dummyErr;
        return dispatchTool(QStringLiteral("chem_project_info"), {}, &dummyErr, nullptr);
    }
    if (uri == QLatin1String("chem://custom/packs")) {
        QString dummyErr;
        return dispatchTool(QStringLiteral("apparatus_manage_packs"), {{"action", QStringLiteral("list")}}, &dummyErr, nullptr);
    }
    if (uri == QLatin1String("chem://drawing/snapshot.png")) {
        QByteArray png;
        QString expErr;
        dispatchTool(QStringLiteral("drawing_export"), {{"includeBase64Png", true}, {"scale", 2}}, &expErr, &png);
        if (!expErr.isEmpty() || png.isEmpty()) {
            if (error) *error = expErr.isEmpty() ? QStringLiteral("生成快照失败") : expErr;
            return {};
        }
        if (outBlob) *outBlob = png;
        if (outMime) *outMime = QStringLiteral("image/png");
        return {};
    }
    if (uri.startsWith(QLatin1String("chem://apparatus/"))) {
        const QString tail = uri.mid(QStringLiteral("chem://apparatus/").size());
        if (tail.endsWith(QLatin1String("/chemapp"))) {
            const QString id = tail.left(tail.size() - 8);
            const QJsonObject spec = exportApparatusSpec(id, error);
            return spec;
        }
        const QJsonObject inspected = inspectApparatusKind(tail);
        if (!inspected.value(QStringLiteral("found")).toBool(false)) {
            if (error) *error = inspected.value(QStringLiteral("error")).toString();
            return {};
        }
        return inspected;
    }
    if (error)
        *error = QStringLiteral("未知资源 URI: %1").arg(uri);
    return {};
}

QJsonObject McpServer::dispatchTool(const QString& name, const QJsonObject& args, QString* error,
                                    QByteArray* outPngBytes) {
    if (name == QLatin1String("chem_health")) {
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        const bool ok = tryLiveCall(QStringLiteral("health"), {}, &liveRes, &liveErr, &connected);
        if (connected) {
            if (!ok) {
                if (error) *error = liveErr;
                return {};
            }
            liveRes[QStringLiteral("mode")] = QStringLiteral("live");
            liveRes[QStringLiteral("liveConnected")] = true;
            liveRes[QStringLiteral("catalogVisibleCount")] = apparatusSearchEntries().size();
            return liveRes;
        }
        auto* view = headlessDrawing();
        const QJsonObject summary = view->inspectScene(false, false);
        return {
            {"mode", QStringLiteral("headless")},
            {"liveConnected", false},
            {"forceHeadless", forceHeadless},
            {"pipe", bridgePipeName},
            {"version", QStringLiteral(CHEM_VERSION)},
            {"catalogVisibleCount", apparatusSearchEntries().size()},
            {"currentFile", headlessProjectPath},
            {"title", headlessProject.value(QStringLiteral("name"))},
            {"itemCount", summary.value(QStringLiteral("itemCount"))},
            {"connectionCount", summary.value(QStringLiteral("connectionCount"))},
        };
    }

    if (name == QLatin1String("chem_project_info")) {
        const QString projectPath = args.value(QStringLiteral("projectPath")).toString().trimmed();
        if (!projectPath.isEmpty()) {
            const QJsonObject proj = loadProject(projectPath);
            DrawingView tempView;
            tempView.resize(1100, 740);
            tempView.restore(proj.value(QStringLiteral("drawing")).toArray());
            const QJsonObject summary = tempView.inspectScene(false, false);
            return {
                {"mode", QStringLiteral("file")},
                {"path", QFileInfo(projectPath).absoluteFilePath()},
                {"title", proj.value(QStringLiteral("name"))},
                {"page", proj.value(QStringLiteral("page"))},
                {"reaction", proj.value(QStringLiteral("reaction"))},
                {"smiles", proj.value(QStringLiteral("smiles"))},
                {"bounds", summary.value(QStringLiteral("bounds"))},
                {"itemCount", summary.value(QStringLiteral("itemCount"))},
                {"connectionCount", summary.value(QStringLiteral("connectionCount"))},
            };
        }
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        const bool ok = tryLiveCall(QStringLiteral("project_info"), {}, &liveRes, &liveErr, &connected);
        if (connected) {
            if (!ok) {
                if (error) *error = liveErr;
                return {};
            }
            liveRes[QStringLiteral("mode")] = QStringLiteral("live");
            return liveRes;
        }
        const QJsonObject summary = headlessDrawing()->inspectScene(false, false);
        return {
            {"mode", QStringLiteral("headless")},
            {"title", headlessProject.value(QStringLiteral("name"))},
            {"currentFile", headlessProjectPath},
            {"page", headlessProject.value(QStringLiteral("page"))},
            {"reaction", headlessProject.value(QStringLiteral("reaction"))},
            {"smiles", headlessProject.value(QStringLiteral("smiles"))},
            {"bounds", summary.value(QStringLiteral("bounds"))},
            {"itemCount", summary.value(QStringLiteral("itemCount"))},
            {"connectionCount", summary.value(QStringLiteral("connectionCount"))},
        };
    }

    if (name == QLatin1String("chem_project_open")) {
        const QString path = args.value(QStringLiteral("path")).toString().trimmed();
        if (path.isEmpty() || !QFileInfo::exists(path)) {
            if (error) *error = QStringLiteral("项目文件不存在: %1").arg(path);
            return {};
        }
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        const bool ok = tryLiveCall(QStringLiteral("project_open"), args, &liveRes, &liveErr, &connected);
        if (connected) {
            if (!ok) {
                if (error) *error = liveErr;
                return {};
            }
            liveRes[QStringLiteral("mode")] = QStringLiteral("live");
            return liveRes;
        }
        headlessProject = loadProject(path);
        headlessProjectPath = QFileInfo(path).absoluteFilePath();
        if (args.contains(QStringLiteral("page")))
            headlessProject[QStringLiteral("page")] = qBound(0, args.value(QStringLiteral("page")).toInt(), 5);
        headlessDrawing()->restore(headlessProject.value(QStringLiteral("drawing")).toArray());
        const QJsonObject summary = headlessDrawing()->inspectScene(false, false);
        return {
            {"mode", QStringLiteral("headless")},
            {"currentFile", headlessProjectPath},
            {"title", headlessProject.value(QStringLiteral("name"))},
            {"page", headlessProject.value(QStringLiteral("page"))},
            {"bounds", summary.value(QStringLiteral("bounds"))},
            {"itemCount", summary.value(QStringLiteral("itemCount"))},
            {"connectionCount", summary.value(QStringLiteral("connectionCount"))},
        };
    }

    if (name == QLatin1String("chem_project_save")) {
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        const bool ok = tryLiveCall(QStringLiteral("project_save"), args, &liveRes, &liveErr, &connected);
        if (connected) {
            if (!ok) {
                if (error) *error = liveErr;
                return {};
            }
            liveRes[QStringLiteral("mode")] = QStringLiteral("live");
            return liveRes;
        }
        QString targetPath = args.value(QStringLiteral("path")).toString().trimmed();
        if (targetPath.isEmpty())
            targetPath = headlessProjectPath;
        if (targetPath.isEmpty()) {
            if (error) *error = QStringLiteral("请提供保存路径 path");
            return {};
        }
        if (!targetPath.endsWith(QLatin1String(".chem"), Qt::CaseInsensitive))
            targetPath += QLatin1String(".chem");
        QDir().mkpath(QFileInfo(targetPath).absolutePath());
        headlessProject[QStringLiteral("drawing")] = headlessDrawing()->state();
        QString saveErr;
        if (!saveProject(targetPath, headlessProject, &saveErr)) {
            if (error) *error = saveErr;
            return {};
        }
        headlessProjectPath = QFileInfo(targetPath).absoluteFilePath();
        return {
            {"mode", QStringLiteral("headless")},
            {"path", headlessProjectPath},
            {"bytes", QFileInfo(headlessProjectPath).size()},
            {"title", headlessProject.value(QStringLiteral("name"))},
        };
    }

    if (name == QLatin1String("chem_project_new")) {
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        const bool ok = tryLiveCall(QStringLiteral("project_new"), args, &liveRes, &liveErr, &connected);
        if (connected) {
            if (!ok) {
                if (error) *error = liveErr;
                return {};
            }
            liveRes[QStringLiteral("mode")] = QStringLiteral("live");
            return liveRes;
        }
        resetHeadlessWorkspace(args.value(QStringLiteral("title")).toString());
        if (args.contains(QStringLiteral("page")))
            headlessProject[QStringLiteral("page")] = qBound(0, args.value(QStringLiteral("page")).toInt(2), 5);
        return {
            {"mode", QStringLiteral("headless")},
            {"title", headlessProject.value(QStringLiteral("name"))},
            {"page", headlessProject.value(QStringLiteral("page"))},
            {"itemCount", 0},
            {"connectionCount", 0},
        };
    }

    if (name == QLatin1String("apparatus_search")) {
        const QString query = args.value(QStringLiteral("query")).toString().simplified();
        if (query.isEmpty()) {
            if (error) *error = QStringLiteral("query 不能为空");
            return {};
        }
        const QString domainFilter = args.value(QStringLiteral("domain")).toString().trimmed();
        const QString categoryFilter = args.value(QStringLiteral("category")).toString().trimmed();
        const int limit = qBound(1, args.value(QStringLiteral("limit")).toInt(15), 50);

        const SearchResult res = searchIndex()->search(query);
        QMap<QString, ApparatusDefinition> defMap;
        for (const auto& d : apparatusDefinitions())
            defMap.insert(d.id, d);

        QJsonArray items;
        int totalMatched = 0;
        for (const auto& hit : res.hits) {
            const auto defIt = defMap.constFind(hit.id);
            const QString dom = defIt != defMap.cend() ? defIt->domain : QString();
            const QString cat = defIt != defMap.cend() ? defIt->category : QString();
            if (!domainFilter.isEmpty() && dom != domainFilter)
                continue;
            if (!categoryFilter.isEmpty() && cat != categoryFilter)
                continue;
            ++totalMatched;
            if (items.size() >= limit)
                continue;

            DrawingItem sample(hit.id);
            QJsonArray portNames;
            for (auto it = sample.ports.cbegin(); it != sample.ports.cend(); ++it)
                portNames.append(it.key());
            QJsonArray neckCounts;
            for (const int n : sample.availableNeckCounts()) neckCounts.append(n);
            QJsonArray holeCounts;
            for (const int h : sample.availableHoleCounts()) holeCounts.append(h);

            items.append(QJsonObject{
                {"id", hit.id},
                {"name", defIt != defMap.cend() ? defIt->name : hit.id},
                {"domain", dom},
                {"category", cat},
                {"score", hit.score},
                {"ports", portNames},
                {"supportsLiquid", sample.supportsLiquid()},
                {"supportsSteam", sample.supportsSteam()},
                {"availableNeckCounts", neckCounts},
                {"availableHoleCounts", holeCounts},
            });
        }
        return {
            {"query", query},
            {"semantic", res.semantic},
            {"elapsedMs", res.elapsedMs},
            {"totalMatched", totalMatched},
            {"items", items},
        };
    }

    if (name == QLatin1String("apparatus_list_catalog")) {
        const QString domainFilter = args.value(QStringLiteral("domain")).toString().trimmed();
        const QString categoryFilter = args.value(QStringLiteral("category")).toString().trimmed();
        const bool includeHidden = args.value(QStringLiteral("includeHidden")).toBool(false);
        const int offset = qMax(0, args.value(QStringLiteral("offset")).toInt(0));
        const int limit = qBound(1, args.value(QStringLiteral("limit")).toInt(100), 500);

        QSet<QString> domains, categories;
        QJsonArray matched;
        for (const auto& d : apparatusDefinitions()) {
            if (!includeHidden && !d.catalogVisible)
                continue;
            if (!d.domain.isEmpty())
                domains.insert(d.domain);
            if (!d.category.isEmpty() && (domainFilter.isEmpty() || d.domain == domainFilter))
                categories.insert(d.category);
            if (!domainFilter.isEmpty() && d.domain != domainFilter)
                continue;
            if (!categoryFilter.isEmpty() && d.category != categoryFilter)
                continue;
            matched.append(QJsonObject{
                {"id", d.id},
                {"name", d.name},
                {"domain", d.domain},
                {"category", d.category},
                {"w", d.size.width()},
                {"h", d.size.height()},
                {"catalogVisible", d.catalogVisible},
            });
        }
        QJsonArray paged;
        for (int i = offset; i < matched.size() && paged.size() < limit; ++i)
            paged.append(matched.at(i));

        QStringList domList = domains.values();
        domList.sort();
        QStringList catList = categories.values();
        catList.sort();
        return {
            {"total", matched.size()},
            {"offset", offset},
            {"limit", limit},
            {"count", paged.size()},
            {"domains", QJsonArray::fromStringList(domList)},
            {"categories", QJsonArray::fromStringList(catList)},
            {"items", paged},
        };
    }

    if (name == QLatin1String("apparatus_inspect")) {
        const QString kind = args.value(QStringLiteral("kind")).toString().trimmed();
        const QJsonObject res = inspectApparatusKind(kind);
        if (!res.value(QStringLiteral("found")).toBool(false)) {
            if (error) *error = res.value(QStringLiteral("error")).toString();
            return {};
        }
        return res;
    }

    if (name == QLatin1String("drawing_inspect")) {
        const bool includePorts = args.value(QStringLiteral("includePorts")).toBool(true);
        const bool includeArtwork = args.value(QStringLiteral("includeArtwork")).toBool(false);
        const QString projectPath = args.value(QStringLiteral("projectPath")).toString().trimmed();
        if (!projectPath.isEmpty()) {
            const QJsonObject proj = loadProject(projectPath);
            DrawingView tempView;
            tempView.resize(1100, 740);
            tempView.restore(proj.value(QStringLiteral("drawing")).toArray());
            QJsonObject res = tempView.inspectScene(includePorts, includeArtwork);
            res[QStringLiteral("mode")] = QStringLiteral("file");
            res[QStringLiteral("path")] = QFileInfo(projectPath).absoluteFilePath();
            return res;
        }
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        const bool ok = tryLiveCall(QStringLiteral("drawing_inspect"), args, &liveRes, &liveErr, &connected);
        if (connected) {
            if (!ok) {
                if (error) *error = liveErr;
                return {};
            }
            liveRes[QStringLiteral("mode")] = QStringLiteral("live");
            return liveRes;
        }
        QJsonObject res = headlessDrawing()->inspectScene(includePorts, includeArtwork);
        res[QStringLiteral("mode")] = QStringLiteral("headless");
        return res;
    }

    if (name == QLatin1String("drawing_clear")) {
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        const bool ok = tryLiveCall(QStringLiteral("drawing_clear"), args, &liveRes, &liveErr, &connected);
        if (connected) {
            if (!ok) {
                if (error) *error = liveErr;
                return {};
            }
            liveRes[QStringLiteral("mode")] = QStringLiteral("live");
            return liveRes;
        }
        auto* view = headlessDrawing();
        if (args.value(QStringLiteral("loadExample")).toBool(false)) {
            view->loadExample();
        } else {
            const auto before = view->state();
            view->restore({});
            view->commitSnapshot(before, QStringLiteral("MCP 清空画布"));
        }
        headlessProject[QStringLiteral("drawing")] = view->state();
        QJsonObject res = view->inspectScene(false, false);
        res[QStringLiteral("mode")] = QStringLiteral("headless");
        return res;
    }

    if (name == QLatin1String("drawing_apply_operations")) {
        const QString projectPath = args.value(QStringLiteral("projectPath")).toString().trimmed();
        if (!projectPath.isEmpty()) {
            const bool createIfMissing = args.value(QStringLiteral("createIfMissing")).toBool(false);
            QJsonObject proj;
            if (QFileInfo::exists(projectPath)) {
                proj = loadProject(projectPath);
            } else if (createIfMissing) {
                proj = {
                    {"name", QFileInfo(projectPath).completeBaseName()},
                    {"drawing", QJsonArray{}},
                    {"page", 2},
                };
            } else {
                if (error) *error = QStringLiteral("项目文件不存在: %1").arg(projectPath);
                return {};
            }
            DrawingView tempView;
            tempView.resize(1100, 740);
            tempView.restore(proj.value(QStringLiteral("drawing")).toArray());
            QString opErr;
            QJsonObject res = applyCanvasOperations(&tempView, args, &opErr);
            if (!opErr.isEmpty()) {
                if (error) *error = opErr;
                return {};
            }
            proj[QStringLiteral("drawing")] = tempView.state();
            QDir().mkpath(QFileInfo(projectPath).absolutePath());
            QString saveErr;
            if (!saveProject(projectPath, proj, &saveErr)) {
                if (error) *error = saveErr;
                return {};
            }
            res[QStringLiteral("mode")] = QStringLiteral("file");
            res[QStringLiteral("path")] = QFileInfo(projectPath).absoluteFilePath();
            return res;
        }
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        const bool ok = tryLiveCall(QStringLiteral("drawing_apply_operations"), args, &liveRes, &liveErr, &connected);
        if (connected) {
            if (!ok) {
                if (error) *error = liveErr;
                return {};
            }
            liveRes[QStringLiteral("mode")] = QStringLiteral("live");
            return liveRes;
        }
        QString opErr;
        QJsonObject res = applyCanvasOperations(headlessDrawing(), args, &opErr);
        if (!opErr.isEmpty()) {
            if (error) *error = opErr;
            return {};
        }
        headlessProject[QStringLiteral("drawing")] = headlessDrawing()->state();
        res[QStringLiteral("mode")] = QStringLiteral("headless");
        return res;
    }

    if (name == QLatin1String("drawing_check_connection")) {
        const QString projectPath = args.value(QStringLiteral("projectPath")).toString().trimmed();
        const QString from = args.value(QStringLiteral("from")).toString();
        const QString fromPort = args.value(QStringLiteral("fromPort")).toString();
        const QString to = args.value(QStringLiteral("to")).toString();
        const QString toPort = args.value(QStringLiteral("toPort")).toString();
        const QString modeStr = args.value(QStringLiteral("mode")).toString();
        auto cmode = DrawingView::ConnectionMode::Automatic;
        if (modeStr.compare(QLatin1String("hose"), Qt::CaseInsensitive) == 0)
            cmode = DrawingView::ConnectionMode::Hose;
        else if (modeStr.compare(QLatin1String("assembly"), Qt::CaseInsensitive) == 0)
            cmode = DrawingView::ConnectionMode::Assembly;

        if (!projectPath.isEmpty()) {
            const QJsonObject proj = loadProject(projectPath);
            DrawingView tempView;
            tempView.resize(1100, 740);
            tempView.restore(proj.value(QStringLiteral("drawing")).toArray());
            QJsonObject res = tempView.checkConnection(from, fromPort, to, toPort, cmode);
            res[QStringLiteral("modeCheckedOn")] = QStringLiteral("file");
            return res;
        }
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        const bool ok = tryLiveCall(QStringLiteral("drawing_check_connection"), args, &liveRes, &liveErr, &connected);
        if (connected) {
            if (!ok) {
                if (error) *error = liveErr;
                return {};
            }
            liveRes[QStringLiteral("modeCheckedOn")] = QStringLiteral("live");
            return liveRes;
        }
        QJsonObject res = headlessDrawing()->checkConnection(from, fromPort, to, toPort, cmode);
        res[QStringLiteral("modeCheckedOn")] = QStringLiteral("headless");
        return res;
    }

    if (name == QLatin1String("drawing_export")) {
        const QString projectPath = args.value(QStringLiteral("projectPath")).toString().trimmed();
        const QString renderer = args.value(QStringLiteral("renderer")).toString(QStringLiteral("qt")).trimmed().toLower();
        if (!projectPath.isEmpty()) {
            const QJsonObject proj = loadProject(projectPath);
            DrawingView tempView;
            tempView.resize(1100, 740);
            tempView.restore(proj.value(QStringLiteral("drawing")).toArray());
            QJsonObject res;
            QString expErr;
            if (renderer == QLatin1String("directwrite")) {
                if (!exportViaDirectWriteSubprocess(&tempView, proj, args, &res, &expErr, outPngBytes)) {
                    if (error) *error = expErr;
                    return {};
                }
            } else {
                res = exportCanvas(&tempView, args, QStringLiteral("qt-offscreen"), &expErr, outPngBytes);
                if (!expErr.isEmpty()) {
                    if (error) *error = expErr;
                    return {};
                }
            }
            res[QStringLiteral("mode")] = QStringLiteral("file");
            return res;
        }

        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        const bool ok = tryLiveCall(QStringLiteral("drawing_export"), args, &liveRes, &liveErr, &connected);
        if (connected) {
            if (!ok) {
                if (error) *error = liveErr;
                return {};
            }
            const QString b64 = liveRes.take(QStringLiteral("base64Png")).toString();
            if (!b64.isEmpty() && outPngBytes)
                *outPngBytes = QByteArray::fromBase64(b64.toLatin1());
            liveRes[QStringLiteral("mode")] = QStringLiteral("live");
            return liveRes;
        }

        auto* view = headlessDrawing();
        QJsonObject res;
        QString expErr;
        if (renderer == QLatin1String("directwrite")) {
            if (!exportViaDirectWriteSubprocess(view, headlessProject, args, &res, &expErr, outPngBytes)) {
                if (error) *error = expErr;
                return {};
            }
        } else {
            res = exportCanvas(view, args, QStringLiteral("qt-offscreen"), &expErr, outPngBytes);
            if (!expErr.isEmpty()) {
                if (error) *error = expErr;
                return {};
            }
        }
        res[QStringLiteral("mode")] = QStringLiteral("headless");
        return res;
    }

    if (name == QLatin1String("chemistry_balance_reaction")) {
        const QString eq = args.value(QStringLiteral("equation")).toString();
        const Reaction r = balance(eq);
        const bool conserved = conserves(r);

        bool hasStoich = args.contains(QStringLiteral("knownMassGrams")) || args.contains(QStringLiteral("knownMoles"));
        double extent = 0.0;
        QString stoichBasis;
        if (hasStoich) {
            const QString knownFormula = args.value(QStringLiteral("knownFormula")).toString().trimmed();
            const Species* ref = nullptr;
            if (!knownFormula.isEmpty()) {
                const QString normalizedTarget = normalizeFormula(knownFormula);
                for (const auto& s : r.left)
                    if (normalizeFormula(s.text) == normalizedTarget) { ref = &s; break; }
                if (!ref) {
                    for (const auto& s : r.right)
                        if (normalizeFormula(s.text) == normalizedTarget) { ref = &s; break; }
                }
                if (!ref) {
                    if (error) *error = QStringLiteral("方程式中未找到指定物质: %1").arg(knownFormula);
                    return {};
                }
                stoichBasis = ref->text;
            } else {
                const int idx = args.value(QStringLiteral("knownSpeciesIndex")).toInt(0);
                if (idx < 0 || idx >= r.left.size()) {
                    if (error) *error = QStringLiteral("knownSpeciesIndex 超出反应物范围: %1").arg(idx);
                    return {};
                }
                ref = &r.left[idx];
                stoichBasis = ref->text;
            }
            double refMoles = 0.0;
            if (args.contains(QStringLiteral("knownMoles"))) {
                refMoles = args.value(QStringLiteral("knownMoles")).toDouble();
            } else {
                const double mass = args.value(QStringLiteral("knownMassGrams")).toDouble();
                if (ref->formula.molarMass <= 0.0) {
                    if (error) *error = QStringLiteral("参考物质摩尔质量无效");
                    return {};
                }
                refMoles = mass / ref->formula.molarMass;
            }
            if (!std::isfinite(refMoles) || refMoles < 0.0) {
                if (error) *error = QStringLiteral("已知物质量或质量必须为非负有限数值");
                return {};
            }
            extent = refMoles / double(ref->coefficient);
        }

        auto serializeSide = [&](const QVector<Species>& list) {
            QJsonArray arr;
            for (const auto& sp : list) {
                QJsonObject obj{
                    {"formula", sp.text},
                    {"coefficient", qint64(sp.coefficient)},
                    {"molarMass", sp.formula.molarMass},
                    {"charge", sp.formula.charge},
                };
                if (hasStoich) {
                    const double n = double(sp.coefficient) * extent;
                    obj[QStringLiteral("moles")] = n;
                    obj[QStringLiteral("massGrams")] = n * sp.formula.molarMass;
                }
                arr.append(obj);
            }
            return arr;
        };

        bool synced = false;
        if (args.value(QStringLiteral("syncToGui")).toBool(false)) {
            QJsonObject syncRes;
            QString syncErr;
            bool connected = false;
            if (tryLiveCall(QStringLiteral("sync_reaction"), {{"equation", eq}}, &syncRes, &syncErr, &connected) &&
                connected && syncErr.isEmpty()) {
                synced = true;
            }
        } else {
            headlessProject[QStringLiteral("reaction")] = eq;
        }

        QJsonObject res{
            {"plain", r.plain()},
            {"html", r.html()},
            {"latex", r.latex()},
            {"equilibrium", r.equilibrium},
            {"conserves", conserved},
            {"left", serializeSide(r.left)},
            {"right", serializeSide(r.right)},
            {"syncedToGui", synced},
        };
        if (hasStoich)
            res[QStringLiteral("stoichiometryBasis")] = stoichBasis;
        return res;
    }

    if (name == QLatin1String("chemistry_analyze_formula")) {
        const QString raw = args.value(QStringLiteral("formula")).toString();
        const QString norm = normalizeFormula(raw);
        const Formula f = parseFormula(norm);
        QJsonArray elements;
        for (const auto& [z, count] : f.atoms) {
            const ElementInfo info = elementInfo(z);
            const double mass = double(count) * info.atomicMass;
            const double frac = f.molarMass > 0.0 ? (mass / f.molarMass) * 100.0 : 0.0;
            elements.append(QJsonObject{
                {"atomicNumber", z},
                {"symbol", info.symbol},
                {"chineseName", info.chineseName},
                {"count", qint64(count)},
                {"atomicMass", info.atomicMass},
                {"totalMass", mass},
                {"massFractionPercent", frac},
            });
        }
        return {
            {"input", raw},
            {"normalized", norm},
            {"unicode", formulaUnicode(norm)},
            {"html", formulaHtml(norm)},
            {"latex", formulaLatex(norm)},
            {"molarMass", f.molarMass},
            {"charge", f.charge},
            {"totalAtoms", qint64(f.atomCount())},
            {"elements", elements},
        };
    }

    if (name == QLatin1String("chemistry_element_info")) {
        if (args.contains(QStringLiteral("atomicNumber"))) {
            const int z = args.value(QStringLiteral("atomicNumber")).toInt();
            if (z < 1 || z > 118) {
                if (error) *error = QStringLiteral("原子序数必须在 1..118 之间");
                return {};
            }
            return elementToJson(elementInfo(z));
        }
        const QString sym = args.value(QStringLiteral("symbol")).toString().trimmed();
        const QString elName = args.value(QStringLiteral("name")).toString().trimmed();
        if (!sym.isEmpty() || !elName.isEmpty()) {
            for (int z = 1; z <= 118; ++z) {
                const ElementInfo info = elementInfo(z);
                if (!sym.isEmpty() && info.symbol.compare(sym, Qt::CaseInsensitive) == 0)
                    return elementToJson(info);
                if (!elName.isEmpty() &&
                    (info.chineseName == elName ||
                     info.englishName.compare(elName, Qt::CaseInsensitive) == 0))
                    return elementToJson(info);
            }
            if (error) *error = QStringLiteral("未找到匹配元素: %1").arg(!sym.isEmpty() ? sym : elName);
            return {};
        }
        const QString catFilter = args.value(QStringLiteral("category")).toString().trimmed().toLower();
        const int periodFilter = args.value(QStringLiteral("period")).toInt(0);
        const int groupFilter = args.value(QStringLiteral("group")).toInt(0);
        QJsonArray items;
        for (int z = 1; z <= 118; ++z) {
            const ElementInfo info = elementInfo(z);
            if (!catFilter.isEmpty() &&
                categoryCodeName(info.category) != catFilter &&
                info.categoryName != catFilter)
                continue;
            if (periodFilter > 0 && info.period != periodFilter)
                continue;
            if (groupFilter > 0 && info.group != groupFilter)
                continue;
            items.append(QJsonObject{
                {"atomicNumber", info.atomicNumber},
                {"symbol", info.symbol},
                {"chineseName", info.chineseName},
                {"englishName", info.englishName},
                {"atomicMass", info.atomicMass},
                {"category", categoryCodeName(info.category)},
                {"categoryName", info.categoryName},
                {"period", info.period},
                {"group", info.group},
            });
        }
        return {
            {"count", items.size()},
            {"elements", items},
        };
    }

    if (name == QLatin1String("molecule_from_smiles")) {
        const QString smiles = args.value(QStringLiteral("smiles")).toString().trimmed();
        const bool build3D = args.value(QStringLiteral("build3D")).toBool(false);
        const Molecule mol = moleculeFromSmiles(smiles, build3D);
        QJsonObject res = mol.toJson();
        res[QStringLiteral("exactMass")] = mol.exactMass;
        res[QStringLiteral("atomCount")] = mol.atoms.size();
        res[QStringLiteral("bondCount")] = mol.bonds.size();
        res[QStringLiteral("molfile")] = mol.molfile;
        if (build3D)
            res[QStringLiteral("molfile3D")] = mol.molfile3D;
        res[QStringLiteral("svg")] = mol.svg;
        QString exportErr;
        if (!saveMoleculeExports(mol, args, &res, &exportErr)) {
            if (error) *error = exportErr;
            return {};
        }
        bool synced = false;
        if (args.value(QStringLiteral("syncToGui")).toBool(false)) {
            QJsonObject syncRes;
            QString syncErr;
            bool connected = false;
            if (tryLiveCall(QStringLiteral("sync_smiles"), {{"smiles", smiles}}, &syncRes, &syncErr, &connected) &&
                connected && syncErr.isEmpty()) {
                synced = true;
            }
        } else {
            headlessProject[QStringLiteral("smiles")] = smiles;
        }
        res[QStringLiteral("syncedToGui")] = synced;
        return res;
    }

    if (name == QLatin1String("molecule_from_molfile")) {
        QString content = args.value(QStringLiteral("molfile")).toString();
        const QString molPath = args.value(QStringLiteral("molPath")).toString().trimmed();
        if (content.trimmed().isEmpty() && !molPath.isEmpty()) {
            QFile f(molPath);
            if (!f.open(QIODevice::ReadOnly)) {
                if (error) *error = QStringLiteral("无法读取 MOL 文件: %1").arg(molPath);
                return {};
            }
            if (f.size() > 8 * 1024 * 1024) {
                if (error) *error = QStringLiteral("MOL 文件过大（超过 8 MiB）");
                return {};
            }
            content = QString::fromUtf8(f.readAll());
        }
        if (content.trimmed().isEmpty()) {
            if (error) *error = QStringLiteral("请提供 molfile 内容或 molPath 路径");
            return {};
        }
        const bool build3D = args.value(QStringLiteral("build3D")).toBool(false);
        const Molecule mol = moleculeFromMolfile(content, build3D);
        QJsonObject res = mol.toJson();
        res[QStringLiteral("exactMass")] = mol.exactMass;
        res[QStringLiteral("atomCount")] = mol.atoms.size();
        res[QStringLiteral("bondCount")] = mol.bonds.size();
        res[QStringLiteral("molfile")] = mol.molfile;
        if (build3D)
            res[QStringLiteral("molfile3D")] = mol.molfile3D;
        res[QStringLiteral("svg")] = mol.svg;
        QString exportErr;
        if (!saveMoleculeExports(mol, args, &res, &exportErr)) {
            if (error) *error = exportErr;
            return {};
        }
        return res;
    }

    if (name == QLatin1String("drawing_auto_connect")) {
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        if (tryLiveCall(name, args, &liveRes, &liveErr, &connected) && connected) {
            if (!liveErr.isEmpty()) { if (error) *error = liveErr; return {}; }
            return liveRes;
        }
        DrawingView* view = headlessDrawing();
        const QJsonObject res = autoConnectCanvasItems(view, args, error);
        if (error && !error->isEmpty()) return {};
        headlessProject[QStringLiteral("drawing")] = view->state();
        return res;
    }

    if (name == QLatin1String("drawing_validate")) {
        const QString projectPath = args.value(QStringLiteral("projectPath")).toString().trimmed();
        if (!projectPath.isEmpty()) {
            const QJsonObject proj = loadProject(projectPath);
            if (proj.isEmpty()) { if (error) *error = QStringLiteral("无法加载项目文件: %1").arg(projectPath); return {}; }
            DrawingView temp;
            temp.restore(proj.value(QStringLiteral("drawing")).toArray());
            return validateCanvas(&temp);
        }
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        if (tryLiveCall(name, args, &liveRes, &liveErr, &connected) && connected) {
            if (!liveErr.isEmpty()) { if (error) *error = liveErr; return {}; }
            return liveRes;
        }
        return validateCanvas(headlessDrawing());
    }

    if (name == QLatin1String("drawing_history")) {
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        if (tryLiveCall(name, args, &liveRes, &liveErr, &connected) && connected) {
            if (!liveErr.isEmpty()) { if (error) *error = liveErr; return {}; }
            return liveRes;
        }
        DrawingView* view = headlessDrawing();
        const QString action = args.value(QStringLiteral("action")).toString(QStringLiteral("status")).toLower();
        if (action == QLatin1String("undo") && view->undoStack.canUndo()) {
            view->undoStack.undo();
            headlessProject[QStringLiteral("drawing")] = view->state();
        } else if (action == QLatin1String("redo") && view->undoStack.canRedo()) {
            view->undoStack.redo();
            headlessProject[QStringLiteral("drawing")] = view->state();
        }
        return {
            {"action", action},
            {"canUndo", view->undoStack.canUndo()},
            {"canRedo", view->undoStack.canRedo()},
            {"undoText", view->undoStack.undoText()},
            {"redoText", view->undoStack.redoText()},
            {"index", view->undoStack.index()},
            {"count", view->undoStack.count()},
        };
    }

    if (name == QLatin1String("drawing_get_selection")) {
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        if (tryLiveCall(name, args, &liveRes, &liveErr, &connected) && connected) {
            if (!liveErr.isEmpty()) { if (error) *error = liveErr; return {}; }
            return liveRes;
        }
        DrawingView* view = headlessDrawing();
        QJsonArray items;
        for (auto* obj : view->scene()->selectedItems()) {
            if (auto* d = dynamic_cast<DrawingItem*>(obj)) {
                items.append(QJsonObject{
                    {"id", d->id}, {"kind", d->kind},
                    {"x", d->pos().x()}, {"y", d->pos().y()},
                    {"rotation", d->rotation()}, {"scale", d->scale()},
                });
            }
        }
        return {{"count", items.size()}, {"items", items}};
    }

    if (name == QLatin1String("molecule_insert_to_canvas")) {
        const QString smi = args.value(QStringLiteral("smiles")).toString().trimmed();
        const QString molfile = args.value(QStringLiteral("molfile")).toString();
        QString molSvg;
        if (!smi.isEmpty())
            molSvg = moleculeFromSmiles(smi, false).svg;
        else if (!molfile.trimmed().isEmpty())
            molSvg = moleculeFromMolfile(molfile, false).svg;
        if (molSvg.isEmpty()) {
            if (error) *error = QStringLiteral("请提供有效的 smiles 或 molfile");
            return {};
        }
        QJsonObject liveArgs = args;
        liveArgs[QStringLiteral("svg")] = molSvg;
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        if (tryLiveCall(name, liveArgs, &liveRes, &liveErr, &connected) && connected) {
            if (!liveErr.isEmpty()) { if (error) *error = liveErr; return {}; }
            return liveRes;
        }
        DrawingView* view = headlessDrawing();
        const QPointF pos(args.value(QStringLiteral("x")).toDouble(200),
                          args.value(QStringLiteral("y")).toDouble(200));
        if (!view->addSvgBytes(molSvg.toUtf8(), pos)) {
            if (error) *error = QStringLiteral("插入分子 SVG 失败");
            return {};
        }
        QString insertedId;
        for (auto* obj : view->scene()->selectedItems())
            if (auto* d = dynamic_cast<DrawingItem*>(obj))
                insertedId = d->id;
        headlessProject[QStringLiteral("drawing")] = view->state();
        return {{"inserted", true}, {"id", insertedId}, {"x", pos.x()}, {"y", pos.y()}};
    }

    if (name == QLatin1String("apparatus_export_spec")) {
        const QString kind = args.value(QStringLiteral("kind")).toString().trimmed();
        QJsonObject spec = exportApparatusSpec(kind, error);
        if (spec.isEmpty()) return {};
        const QString outPath = args.value(QStringLiteral("outputPath")).toString().trimmed();
        if (!outPath.isEmpty()) {
            QDir().mkpath(QFileInfo(outPath).absolutePath());
            QSaveFile f(outPath);
            const QByteArray bytes = QJsonDocument(spec).toJson(QJsonDocument::Indented);
            if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
                if (error) *error = QStringLiteral("写出 .chemapp.json 失败: %1").arg(outPath);
                return {};
            }
            spec[QStringLiteral("savedPath")] = QFileInfo(outPath).absoluteFilePath();
        }
        return spec;
    }

    if (name == QLatin1String("apparatus_import_custom")) {
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        if (tryLiveCall(name, args, &liveRes, &liveErr, &connected) && connected) {
            if (!liveErr.isEmpty()) { if (error) *error = liveErr; return {}; }
            reloadApparatusLibrary();
            ownedSearchIndex.reset();
            return liveRes;
        }
        QStringList ids;
        QString packId;
        bool ok = false;
        if (args.value(QStringLiteral("spec")).isObject()) {
            QString savedId;
            ok = saveCustomApparatus(args.value(QStringLiteral("spec")).toObject(), &savedId, nullptr, error);
            if (ok) ids.append(savedId);
        } else {
            ok = importCustomApparatusFile(args.value(QStringLiteral("path")).toString(), &ids, &packId, error);
        }
        if (!ok) return {};
        ownedSearchIndex.reset();
        QJsonArray arr;
        for (const auto& id : ids) arr.append(id);
        return {{"imported", true}, {"ids", arr}, {"packId", packId}};
    }

    if (name == QLatin1String("apparatus_manage_packs")) {
        QJsonObject liveRes;
        QString liveErr;
        bool connected = false;
        if (tryLiveCall(name, args, &liveRes, &liveErr, &connected) && connected) {
            if (!liveErr.isEmpty()) { if (error) *error = liveErr; return {}; }
            reloadApparatusLibrary();
            ownedSearchIndex.reset();
            return liveRes;
        }
        const QString action = args.value(QStringLiteral("action")).toString(QStringLiteral("list")).toLower();
        if (action == QLatin1String("set_skin")) {
            const QString pid = args.value(QStringLiteral("packId")).toString();
            if (!setActiveSkinPack(pid)) {
                if (error) *error = QStringLiteral("切换皮肤包失败: %1").arg(pid);
                return {};
            }
            if (ownedDrawing) ownedDrawing->refreshArtworkSkins();
            ownedSearchIndex.reset();
        } else if (action == QLatin1String("remove")) {
            const QString target = args.value(QStringLiteral("id")).toString(
                args.value(QStringLiteral("packId")).toString());
            if (!removeCustomApparatusOrPack(target, error))
                return {};
            if (ownedDrawing) ownedDrawing->refreshArtworkSkins();
            ownedSearchIndex.reset();
        }
        QJsonArray packsArr;
        for (const auto& p : installedApparatusPacks()) {
            packsArr.append(QJsonObject{
                {"id", p.id}, {"name", p.name}, {"version", p.version},
                {"packType", p.packType}, {"itemCount", p.itemCount},
                {"skinCount", p.skinCount}, {"isBuiltIn", p.isBuiltIn},
            });
        }
        return {{"activeSkinPack", activeSkinPack()}, {"packs", packsArr}};
    }

    if (error)
        *error = QStringLiteral("未知工具名称: %1").arg(name);
    return {};
}
} // namespace chem
