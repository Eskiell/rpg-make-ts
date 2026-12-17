#pragma once
#include "art.h"
#include <QActionGroup>
#include <QLabel>
#include <QMainWindow>
#include <QScrollArea>
#include <QTreeWidget>
#include <QUndoStack>

class QGridLayout;
namespace rpg {
class Canvas;
class Palette;
class LayerButton;
class Editor : public QMainWindow {
  public:
    Editor();
    bool open(const QString &path);
    void openScripts();
    const Project &document() const { return project; }
    const Map &map() const { return project.maps.constFind(active).value(); }
    int currentLayer() const { return mode; }
    bool editingEvents() const { return mode == TileLayerCount; }
    int currentMap() const { return active; }

  private:
    friend class Canvas;
    friend class Palette;
    Project project = Project::sample();
    int active = 1, mode = 0, scale = 32;
    Tool tool = Tool::Pencil;
    Stamp brush;
    Tiles tiles{project};
    QString file;
    QUndoStack history;
    Canvas *canvas;
    Palette *palette;
    QTreeWidget *tree;
    QScrollArea *scroll, *paletteScroll;
    QLabel *mapInfo, *location, *hint, *modeInfo;
    QAction *grid, *dim, *hideHigher, *erase, *copy, *paste, *cut;
    QAction *onlineMenu;
    QAction *collisions, *savePrefabAction, *renameAction;
    QList<QAction *> modes, tools;
    QList<LayerButton *> layerButtons;
    struct LayerState {
        LayerMask hidden, locked;
    };
    QMap<int, LayerState> layerStates;
    int soloLayer = -1, previousMode = 0;
    std::array<int, TileLayerCount> tileCounts{};
    LayerMask hiddenLayers() const;
    LayerMask lockedLayers() const { return layerStates.value(active).locked; }
    LayerMask protectedLayers() const { return hiddenLayers() | lockedLayers(); }
    void isolateLayer(int index);
    void setLayerLocked(int index, bool locked);
    void savePrefab();
    void openPrefabs();
    void setLayerVisible(int index, bool visible);
    void updateTileCounts();
    void createActions();
    void createLayerBar(QGridLayout *layout);
    void updateLayerBar();
    void renameLayer(int index);
    void closeEvent(QCloseEvent *event) override;
    void switchMap(int id);
    void treeMenu(QPoint point);
    void mapDialog(int id, int parent);
    void removeMap(int id);
    void refresh(bool rebuild);
    void commit(Project next, int id, const QString &label, bool rebuild = true);
    void commitMap(const Map &next, const QString &label);
    void load(Project next, QString path);
    void chooseMode(int index);
    void chooseTool(Tool next);
    void pick(Stamp s);
    void updateInfo();
    void editEvent(QPoint pos);
    void openDatabase(QRect tilesetSelection = {});
    void testGame();
    void exportImage();
    bool canDiscard();
    bool save(bool as = false);
};
class Palette : public QWidget {
  public:
    explicit Palette(Editor &host);
    QRect selection{1, 0, 1, 1};

  private:
    Editor &editor;
    QPoint origin;
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void select(QPoint last);
};
class Canvas : public QWidget {
  public:
    explicit Canvas(Editor &host);
    QPoint cursorCell{-1, -1};
    QRect selection;
    void reset(bool clearClipboard = false);
    void copyArea(bool remove);
    void pasteArea();
    void eraseArea();
    void changeScale(int value);
    void beginPrefab(int index);
    bool placingPrefab() const { return prefabIndex >= 0; }
    QString prefabHint() const;

  private:
    Editor &editor;
    std::optional<Map> preview;
    QMap<int, Stamp> clipboard;
    std::optional<Event> copiedEvent;
    int prefabIndex = -1;
    LayerMask prefabLayers;
    QPoint pickedCell{-1, -1};
    void pickLayer(QPoint at);
    void drawPrefab(QPainter &p, QRect area);
    void placePrefab(QPoint at);
    void drawCollisions(QPainter &p, const Map &map, QRect area);
    bool dragging = false, placing = false, sampling = false;
    QPoint origin, previous;
    QPoint cell(QPoint pos) const;
    void applyDrag(QPoint pos);
    void contextMenu(QPoint global);
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void leaveEvent(QEvent *event) override;
};
QIcon icon(QString name);
void styleEditor();
} // namespace rpg
