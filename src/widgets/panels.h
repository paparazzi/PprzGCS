#ifndef PANELS_H
#define PANELS_H

#include <QtWidgets>
#include <QPointer>
#include <QJsonObject>
#include <functional>

class PanelTabs;
class PanelWindow;
class GcsWindow;
class MapWidget;

/// Where a window is: its screen (by name), its position on that screen, its size and whether it is
/// maximized or full screen. Restored on the same screen if it is there (else the primary one), and
/// kept on the screen; centered without a position. Positions are ignored on Wayland (the compositor
/// places the windows), but a full screen window goes to its screen. A window put on the primary
/// screen as its screen is not connected keeps its placement (it goes back to its screen at the next
/// start with that screen).
QJsonObject windowPlacement(QWidget* w);
void restoreWindowPlacement(QWidget* w, const QJsonObject& o);
/// Full screen on its screen, or back as it was (maximized or not): F11 in any window of the GCS
void toggleFullScreen(QWidget* w);
/// Its window stays above the other windows (e.g. the PFD over another application); saved with its placement
bool isOnTop(QWidget* w);
void setOnTop(QWidget* w, bool on);
void addFullScreenShortcut(QWidget* w);

/**
 * Panels (flight plan, settings, checklist, chat, PFD, ...) can be dragged between tab groups
 * (<tabs> in the layout), a new tab group under another one (split), the bottom of the map and
 * the rail of buttons on the map, or out of the GCS: a new window (e.g. on another screen), where
 * more panels can be dropped. The arrangement, with the windows and their screens, is saved per
 * layout file and restored at start.
 */
class PanelManager : public QObject
{
    Q_OBJECT
public:
    static PanelManager* get();
    static constexpr const char* MIME = "application/x-pprzgcs-panel";

    void setLayoutName(QString name) {layout_name = name;}

    /// A panel in a tab group, or (tabs == nullptr) in the map rail
    void registerPanel(QString id, QWidget* w, QString title, QString icon, PanelTabs* tabs);
    void registerTabs(PanelTabs* tabs);
    void setMap(MapWidget* m);
    MapWidget* map() {return _map;}

    bool contains(QString id) {return panels.contains(id) && panels[id].widget;}
    QString title(QString id) {return panels.value(id).title;}
    QString icon(QString id) {return panels.value(id).icon;}

    /// Start dragging a panel (from a tab or a rail button)
    void startDrag(QString id, QWidget* source, QPixmap pixmap);

    void moveToTabs(QString id, PanelTabs* tabs, int index = -1);
    void moveToNewTabsBelow(QString id, PanelTabs* above);
    void moveToRail(QString id, int index = -1);
    /// In a window of its own, its top left corner at global_pos
    void moveToNewWindow(QString id, QPoint global_pos);
    /// Back where the layout file puts it
    void moveHome(QString id);
    /// In a window of its own (not the main window)
    bool inWindow(QString id);
    /// Show a panel: open it on the rail or select its tab
    void showPanel(QString id);
    /// The menu of a panel (right click on its tab, or on it when its tab bar is hidden)
    void panelMenu(QString id, PanelTabs* tabs, QPoint global_pos);

    void restore();
    void reset();
    /// The main window goes: the panel windows too (not saved, they open again at the next start)
    void deleteWindows();

    /// A window of the layout file (a <window> after the main one), placed as the file says until the user
    /// moves it (then where it was last time)
    void addLayoutWindow(GcsWindow* w, QJsonObject initial_place);
    QList<GcsWindow*> layoutWindows();
    void deleteLayoutWindows();

    static QString idFromMime(const QMimeData* mime);

signals:
    void panelsMoved();     // e.g. to fit the strips again

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;

private:
    explicit PanelManager(QObject* parent = nullptr);
    enum TargetKind {NONE, RAIL, TABS, SPLIT, BOTTOM};
    struct Target {TargetKind kind = NONE; PanelTabs* tabs = nullptr; int index = -1; QRect rect;};
    Target targetAt(QPoint global_pos, QString id);
    void detach(QString id);
    void save();
    void saveLater();
    void cleanupEmptySplits();
    PanelWindow* createWindow(QString id = QString());
    void closeWindow(PanelWindow* w);
    PanelWindow* windowOf(QString id);
    QList<QWidget*> topWindows();
    QList<QWidget*> gcsWindows();       // the main window and the others, also hidden
    void screenRemoved(QScreen* screen);
    void screenAdded(QScreen* screen);
    PanelTabs* tabsById(QString id);
    QString groupName(PanelTabs* tabs);
    PanelTabs* createSplitBelow(PanelTabs* above, QString id = QString());
    bool layoutFileMoved(const QString& id, const QJsonObject& saved);

    struct Panel {
        QPointer<QWidget> widget;
        QString title;
        QString icon;
        QString location;           // tab group id, or "rail"
        QString initial_location;
        int initial_index = 0;
        int order = 0;              // in the layout file
        QSize rail_size;            // set by the user with the grip of the rail card
        QPoint rail_pos{-1, -1};    // moved by the user over the map (-1: next to the rail); not
                                    // saved: by the rail again after a restart
    };
    QMap<QString, Panel> panels;
    QList<QPointer<PanelTabs>> tab_groups;
    QList<QPointer<PanelTabs>> splits;      // created by a split
    QList<QPointer<PanelWindow>> windows;   // panels out of the main window
    struct LayoutWindow {QPointer<GcsWindow> window; QJsonObject initial_place; QJsonObject place;};
    QList<LayoutWindow> layout_windows;
    QTimer* save_timer = nullptr;
    bool shutting_down = false;
    MapWidget* _map = nullptr;
    QString layout_name = "default";
    bool restoring = false;
    int split_count = 0;
    QPointer<QWidget> drop_hint;
    QString dragged_id;
    bool drag_escaped = false;
};

/// A tab group that panels can be dragged out of and dropped on (drops are handled by the
/// PanelManager, also when the cursor is over the content of a panel).
class PanelTabs : public QTabWidget
{
    Q_OBJECT
public:
    explicit PanelTabs(QString id, QWidget* parent = nullptr, bool splittable = true);
    QString id() {return _id;}
    bool isSplittable() {return splittable;}
    int indexOfPanel(QString id);
    QString panelAt(int index);

protected:
    void tabInserted(int index) override;
    void tabRemoved(int index) override;
    void contextMenuEvent(QContextMenuEvent* e) override;

private:
    void updateBar();
    QString _id;
    bool splittable;
};

/// The tab bar of a PanelTabs: dragging a tab moves its panel.
class PanelTabBar : public QTabBar
{
    Q_OBJECT
public:
    explicit PanelTabBar(PanelTabs* tabs);
protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void contextMenuEvent(QContextMenuEvent* e) override;
private:
    PanelTabs* tabs;
    QPoint press_pos;
    int press_index = -1;
};

/// A window besides the main one (e.g. on another screen), which tells when it is moved or resized.
/// The GCS quits with its main window. Closing it hides it (File > Windows shows it again).
class GcsWindow : public QWidget
{
    Q_OBJECT
public:
    explicit GcsWindow(QString id, QString title = QString());
    QString id() {return _id;}

signals:
    void placementChanged();

protected:
    void moveEvent(QMoveEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    void changeEvent(QEvent* e) override;

private:
    QString _id;
};

/// A window of panels out of the main window (e.g. on another screen): a tab group, which can be
/// split like the others. Closing it puts its panels back where the layout file has them.
class PanelWindow : public GcsWindow
{
    Q_OBJECT
public:
    explicit PanelWindow(QString id);
    PanelTabs* tabs() {return _tabs;}

signals:
    void closeRequested(PanelWindow* w);

protected:
    void closeEvent(QCloseEvent* e) override;

private:
    PanelTabs* _tabs;
};

#endif // PANELS_H
