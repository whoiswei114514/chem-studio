#pragma once
#include <QGraphicsObject>
#include <QGraphicsView>
#include <QJsonArray>
#include <QImage>
#include <QLineF>
#include <QPointer>
#include <QPolygonF>
#include <QSet>
#include <QUndoStack>
#include <QMap>
#include <QSvgRenderer>
#include <memory>

namespace chem {
struct ApparatusGeometry;
inline constexpr double minimumApparatusScale = 0.1;
inline constexpr double maximumApparatusScale = 10.0;
struct ApparatusDefinition {
    QString id, name;
    QSizeF size;
    QString category{}, search{}, domain{};
    bool catalogVisible = true;
};
QVector<ApparatusDefinition> apparatusDefinitions();
class DrawingItem : public QGraphicsObject {
    friend class DrawingView;
  public:
    QString kind;
    QString label;
    QString id;
    QSizeF size{100, 120};
    QColor ink{"#334155"};
    bool colorCustomized = false;
    QByteArray artwork;
    QMap<QString, QPointF> ports;
    QMap<QString, QPointF> portDirections;
    QMap<QString, double> portDiameters;
    QMap<QString, QString> portTypes;
    QMap<QString, QLineF> portSegments;
    QMap<QString, QLineF> portEdges;
    QMap<QString, double> portDepths;
    QMap<QString, QPointF> portTargets;
    QSet<QString> customPorts;
    int neckCount = 0;
    int boreCount = -1;
    int holeCount = 0;
    bool flipX = false;
    bool flipY = false;
    bool steamEnabled = false;
    double liquidLevel = -1.0;
    QColor liquidColor;
    QColor liquidPhase2Color;
    QMap<QString, QString> textOverrides;
    QByteArray baseArtwork;
    QString cavityPath;
    double cavityYTop = 0;
    double cavityYBottom = 0;
    int probeAttenuation = 10;
    double stretchX = 1, stretchY = 1;
    std::shared_ptr<QSvgRenderer> renderer;
    explicit DrawingItem(QString type, QGraphicsItem* parent = nullptr);
    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;
    QJsonObject json() const;
    static DrawingItem* fromJson(const QJsonObject& object);
    QPointF portPosition(const QString& port) const;
    QPointF portDirection(const QString& port) const;
    double portDiameter(const QString& port) const;
    double portDepth(const QString& port) const;
    QVector<int> availableNeckCounts() const;
    bool setNeckCount(int count);
    QVector<int> availableHoleCounts() const;
    bool setHoleCount(int count);
    bool supportsSteam() const;
    void setSteamEnabled(bool enabled);
    bool supportsLiquid() const;
    void setLiquid(double level, QColor color, QColor phase2Color = {});
    QStringList availableTextFields() const;
    QString textFieldValue(const QString& field) const;
    void setTextOverride(const QString& field, const QString& text);
    void setFlipped(bool horizontal, bool vertical);
    void rebuildArtwork();
    bool setBoreCount(int count);
    bool setBoreDiameter(const QString& port, double diameter);
    QSet<QString> connectedBores() const;
    void setTextContent(const QString& text);
    void setInkColor(QColor color);
    void setStretch(double horizontal, double vertical);
    QSizeF displayedSize() const;
    QStringList flexiblePorts() const;
    bool isFlexiblePort(const QString& port) const;
    void moveFlexiblePort(const QString& port, QPointF scenePosition, QPointF sceneDirection = {});
    QRectF visualRect() const;

  protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant& value) override;
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event) override;
  private:
    QImage boredArtwork;
    QSet<QString> renderedBores;
    QImage exportArtwork;
    bool rasterizeExport = false;
    void applyGeometry(const ApparatusGeometry& geometry, bool preservePivot);
    QPainterPath flexibleShape() const;
    void paintFlexible(QPainter* painter) const;
};
class DrawingView : public QGraphicsView {
    Q_OBJECT
  public:
    explicit DrawingView(QWidget* parent = nullptr);
    ~DrawingView() override;
    QUndoStack undoStack;
    bool snap = true;
    bool grid = true;
    bool matchPortSizes = true;
    bool preserveAspectRatio = true;
    bool panMode = false;
    enum class ConnectionMode { Automatic, Hose, Assembly };
    enum class Handle { TopLeft, Top, TopRight, Right, BottomRight, Bottom, BottomLeft, Left, Rotation };
    QPointF handlePosition(Handle handle) const;
    QJsonArray state() const;
    void restore(const QJsonArray& state);
    void addApparatus(const QString& kind);
    void addApparatus(const QString& kind, QPointF position);
    bool addImage(const QString& path, QPointF position);
    bool addSvgBytes(const QByteArray& svgBytes, QPointF position);
    bool addImageData(const QImage& image, QPointF position);
    bool addText(const QString& text, QPointF position);
    void insertImage();
    void insertText();
    void deleteSelection();
    void duplicateSelection();
    bool copySelection();
    bool cutSelection();
    bool pasteClipboard(const QPointF* atScenePos = nullptr);
    bool canPasteClipboard() const;
    void refreshArtworkSkins();
    void rotateSelection(double degrees);
    void scaleSelection(double factor);
    void setSelectionTransform(QPointF position, double scale, double rotation);
    void setSelectionWidth(double width);
    void setSelectionHeight(double height);
    void setSelectionNeckCount(int count);
    void setSelectionBoreCount(int count);
    void setSelectionHoleCount(int count);
    void setSelectionSteamEnabled(bool enabled);
    void setSelectionLiquid(double level, const QColor& color, const QColor& phase2Color = {});
    void setSelectionTextOverride(const QString& field, const QString& text);
    bool editSelectionTextOverrides();
    void flipSelection(bool horizontal);
    void setSelectionProbeAttenuation(int value);
    double selectionInsertionDepth() const;
    void setSelectionInsertionDepth(double depth);
    void resetSelectionTransform();
    bool snapSelectionToPort(double distance = 18);
    void setSelectionColor(QColor color);
    void arrangeSelection(bool front);
    void alignSelection(bool vertical);
    void alignItems(Qt::Alignment alignment);
    void distributeSelection(bool horizontal);
    void connectSelection();
    void disconnectSelection();
    bool selectionHasConnections() const;
    bool canConnectItems(const QString& from, const QString& fromPort, const QString& to, const QString& toPort,
                         ConnectionMode mode = ConnectionMode::Automatic) const;
    bool connectItems(const QString& from, const QString& fromPort, const QString& to, const QString& toPort,
                      ConnectionMode mode = ConnectionMode::Automatic);
    DrawingItem* findItem(const QString& id) const;
    QJsonObject inspectScene(bool includePorts = true, bool includeArtwork = false) const;
    QJsonObject checkConnection(const QString& from, const QString& fromPort, const QString& to, const QString& toPort,
                                ConnectionMode mode = ConnectionMode::Automatic) const;
    int disconnectMatching(const QString& connectionId = {}, const QString& from = {}, const QString& fromPort = {},
                           const QString& to = {}, const QString& toPort = {}, const QString& itemId = {});
    void commitSnapshot(const QJsonArray& before, const QString& title, const QStringList& selection = {});
    bool suppressCommits() const { return commitsSuppressed; }
    void setSuppressCommits(bool suppressed) { commitsSuppressed = suppressed; }
    void setPort(const QString& itemId, const QString& port, QPointF point, QPointF direction);
    void updateConnections(DrawingItem* changedItem = nullptr);
    void setPanMode(bool enabled);
    void zoomBy(double factor);
    void fitCanvas();
    void renderContent(QPainter* painter, const QRectF& target = {});
    QByteArray svgData();
    void setSelectionLabel(const QString& text);
    bool exportSvg(const QString& path);
    bool exportPng(const QString& path, int scale = 2);
    bool exportPdf(const QString& path);
    void loadExample();
  signals:
    void changed();
    void selectionChanged(int count);
    void selectionTransformChanged();
    void operationFailed(const QString& message);
    void apparatusPackageDropped(const QString& path);

  protected:
    void drawBackground(QPainter* painter, const QRectF& rect) override;
    void drawForeground(QPainter* painter, const QRectF& rect) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void scrollContentsBy(int dx, int dy) override;
    void focusOutEvent(QFocusEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

  private:
    QJsonArray beforeDrag;
    QByteArray lastClipboardHash;
    int pasteCascadeStep = 0;
    bool preciseDrag = false;
    bool spaceDown = false;
    enum class DragMode { None, Move, Resize, Rotate, Pan, Port };
    DragMode activeDrag = DragMode::None;
    struct TransformState {
        QPointer<DrawingItem> item;
        QPointF position, origin, sceneOrigin;
        double scale = 1, rotation = 0;
        double stretchX = 1, stretchY = 1;
        QTransform sceneTransform;
    };
    QVector<TransformState> dragItems;
    QStringList dragSelection;
    QPointF dragStart, dragAnchor, dragAxis, dragPivot, panStart;
    QPointF dragLocalAxis, dragLocalAnchor;
    int dragHandle = 0;
    double lastPointerAngle = 0, rotationDelta = 0;
    bool previousPrecise = false;
    bool autoFit = true;
    bool fitting = false;
    bool extendingWorkspace = false;
    bool updatingConnections = false;
    bool commitsSuppressed = false;
    QPointer<DrawingItem> draggedPortItem, portCandidate;
    QString draggedPort, candidatePort;
    QPointF portPointer, portDirectionAnchor;
    QPointF portDragDirection, portSnapPointer;
    double portSnapDistance = 0;
    QPointF terminalGrabPoint;
    bool draggingTerminalBody = false;
    bool portMoved = false;
    QPair<DrawingItem*, QString> portAt(QPointF position, bool selectedOnly = false) const;
    QPair<DrawingItem*, QString> terminalAt(QPointF position) const;
    void updatePortDrag(QPointF position);
    QList<DrawingItem*> selectedShapes() const;
    QPolygonF selectionFrame() const;
    QVector<QPointF> handlePositions() const;
    int handleAt(QPointF position) const;
    void beginTransform(int handle, QPointF position);
    void cancelDrag();
    void ensureWorkspace(const QRectF& area = {});
    QRectF contentRect() const;
    bool matePorts(DrawingItem* moved, const QString& from, DrawingItem* target, const QString& to,
                   const QString& mode, double depth = -1, bool fit = true);
    void commit(const QJsonArray& before, const QString& label, const QStringList& selection = {});
};
} // namespace chem
