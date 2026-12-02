#include "ui/main_window.h"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QLineEdit>
#include <QLocale>
#include <QTimer>
#include <QMessageBox>
#include <QScreen>
#include <QStandardPaths>
int main(int argc, char** argv) {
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
        qputenv("CHEM_DATA_DIR", QDir(data).filePath("work").toUtf8());
        qputenv("CHEM_WEBVIEW_PROFILE", QDir(data).filePath("webview2").toUtf8());
        qputenv("BABEL_DATADIR", bundle.filePath("openbabel/data").toUtf8());
        qputenv("BABEL_LIBDIR", bundle.filePath("openbabel/plugins").toUtf8());
    }
    try {
        chem::initializeChemistry();
    } catch (const std::exception& error) {
        QMessageBox::critical(nullptr, "Chem Studio", QString::fromUtf8(error.what()));
        return 1;
    }
    QLocale::setDefault(QLocale(QLocale::Chinese, QLocale::China));
    const QStringList args = app.arguments();
    auto argValue = [&args](const QString& flag) -> QString {
        const int idx = args.indexOf(flag);
        return (idx >= 0 && idx + 1 < args.size()) ? args[idx + 1] : QString();
    };
    const QString openPath = argValue("--open");
    const QString exportPngPath = argValue("--export-png");
    const QString exportSvgPath = argValue("--export-svg");
    bool okScale = false;
    int exportScale = argValue("--scale").toInt(&okScale);
    exportScale = okScale ? qBound(1, exportScale, 8) : 2;
    const bool headlessExport = !exportPngPath.isEmpty() || !exportSvgPath.isEmpty();
    bool snapshot = args.contains("--screenshots");
    chem::MainWindow window(snapshot || headlessExport);
    if (headlessExport) {
        if (!openPath.isEmpty() && !window.openProjectFile(openPath))
            return 1;
        bool ok = true;
        if (!exportPngPath.isEmpty())
            ok = ok && window.exportDrawingPng(exportPngPath, exportScale);
        if (!exportSvgPath.isEmpty())
            ok = ok && window.exportDrawingSvg(exportSvgPath);
        return ok ? 0 : 1;
    }
    const int sizeIndex = args.indexOf("--size");
    if (sizeIndex >= 0 && sizeIndex + 1 < args.size()) {
        const auto dimensions = args[sizeIndex + 1].split('x');
        if (dimensions.size() == 2)
            window.resize(dimensions[0].toInt(), dimensions[1].toInt());
    } else if (!snapshot && app.primaryScreen()) {
        const auto available = app.primaryScreen()->availableGeometry().size() - QSize(24,48);
        window.resize(window.size().boundedTo(available).expandedTo(window.minimumSize()));
    }
    window.show();
    if (!openPath.isEmpty())
        window.openProjectFile(openPath);
    const int pageIndex = args.indexOf("--page");
    if (pageIndex >= 0 && pageIndex + 1 < args.size())
        window.showPage(qBound(0, args[pageIndex + 1].toInt(), 5));
    const int domainIndex = args.indexOf("--apparatus-domain");
    if (domainIndex >= 0 && domainIndex + 1 < args.size())
        if (auto* domain = window.findChild<QComboBox*>("apparatusDomain")) {
            const int index = domain->findData(args[domainIndex + 1]);
            if (index >= 0) domain->setCurrentIndex(index);
        }
    const int queryIndex = args.indexOf("--apparatus-search");
    if (queryIndex >= 0 && queryIndex + 1 < args.size())
        if (auto* search = window.findChild<QLineEdit*>("apparatusSearch"))
            search->setText(args[queryIndex + 1]);
    if (snapshot) {
        int i = args.indexOf("--screenshots");
        QString dir = i + 1 < args.size() ? args[i + 1] : "screenshots";
        QTimer::singleShot(2500, &window, [&window, dir] { window.captureScreenshots(dir); });
    }
    return app.exec();
}
