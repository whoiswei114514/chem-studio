#pragma once
#include <QDialog>
#include <QImage>
#include <QJsonObject>
#include <QVector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QListWidget;
class QSlider;
class QLabel;

namespace chem {

struct CustomPortEntry {
    QString id;
    double x = 0.5;
    double y = 0.5;
    double dx = 0.0;
    double dy = -1.0;
    QString type = QStringLiteral("mouth");
    double diameter = 0.0;
};

class PortEditorCanvas;

class CustomApparatusDialog : public QDialog {
    Q_OBJECT
  public:
    explicit CustomApparatusDialog(QWidget* parent = nullptr);
    QString savedApparatusId() const { return lastSavedId; }
    QString importedPackId() const { return lastPackId; }

  private:
    bool usingRaster = false;
    QByteArray loadedSvg;
    QImage rawRaster;
    QImage processedRaster;
    QVector<CustomPortEntry> ports;
    QString lastSavedId;
    QString lastPackId;

    PortEditorCanvas* preview = nullptr;
    QLineEdit* nameEdit = nullptr;
    QLineEdit* idEdit = nullptr;
    QComboBox* domainCombo = nullptr;
    QLineEdit* categoryEdit = nullptr;
    QLineEdit* searchEdit = nullptr;
    QComboBox* skinOfCombo = nullptr;
    QDoubleSpinBox* widthSpin = nullptr;
    QDoubleSpinBox* heightSpin = nullptr;

    QWidget* rasterControls = nullptr;
    QCheckBox* removeBgCheck = nullptr;
    QCheckBox* trimCheck = nullptr;
    QSlider* thresholdSlider = nullptr;
    QLabel* thresholdLabel = nullptr;

    QListWidget* portList = nullptr;
    QLineEdit* portIdEdit = nullptr;
    QComboBox* portTypeCombo = nullptr;
    QDoubleSpinBox* portDxSpin = nullptr;
    QDoubleSpinBox* portDySpin = nullptr;
    QDoubleSpinBox* portDiamSpin = nullptr;
    QLabel* statusLabel = nullptr;

    void openArtworkFile();
    void pasteArtworkFromClipboard();
    void importPackageFile();
    void refreshProcessedPreview();
    void refreshPortList(int selectRow = -1);
    void loadPortToEditor(int row);
    void applyEditorToPort();
    void applySkinTargetDefaults();
    QJsonObject buildSpecJson(QString* error = nullptr) const;
    void exportSpecJson();
    void saveToLibrary();
};

} // namespace chem
