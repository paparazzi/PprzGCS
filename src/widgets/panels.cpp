#include <QPointer>
#include "panels.h"
#include "mapwidget.h"
#include "gcs_utils.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <algorithm>

// where the windows go (QT_LOGGING_RULES="windows.debug=true")
Q_LOGGING_CATEGORY(LOG_WINDOWS, "windows", QtWarningMsg)

////////////////////////////////// Window placement //////////////////////////////////

QJsonObject windowPlacement(QWidget* w) {
    // on the main screen as its screen is not connected: where it goes when the screen is back
    auto kept = w->property("kept_placement");
    if(kept.isValid()) {
        return kept.toJsonObject();
    }
    bool max = w->isMaximized(), full = w->isFullScreen();
    QRect g = (max || full) ? w->normalGeometry() : w->geometry();
    auto screen = w->screen();
    QPoint offset = screen ? g.topLeft() - screen->geometry().topLeft() : g.topLeft();
    return QJsonObject{{"screen", screen ? screen->name() : QString()},
                       {"x", offset.x()}, {"y", offset.y()}, {"w", g.width()}, {"h", g.height()},
                       {"max", max}, {"full", full}, {"top", isOnTop(w)}};
}

/// A screen by its name, or by its number in the list of screens (0: the first)
static QScreen* findScreen(QString name) {
    auto screens = QGuiApplication::screens();
    for(auto s: screens) {
        if(s->name() == name) {
            return s;
        }
    }
    bool is_number;
    int n = name.toInt(&is_number);
    if(is_number && n >= 0 && n < screens.size()) {
        return screens[n];
    }
    return nullptr;
}

void restoreWindowPlacement(QWidget* w, const QJsonObject& o) {
    if(o.isEmpty()) {
        return;
    }
    QScreen* screen = findScreen(o["screen"].toString());
    bool same_screen = screen != nullptr;
    if(!same_screen) {
        screen = QGuiApplication::primaryScreen();
        w->setProperty("kept_placement", o);
    } else {
        w->setProperty("kept_placement", QVariant());
    }
    if(screen == nullptr) {
        return;
    }
    if(w->isVisible() && (w->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen))) {
        // moved as a normal window, then maximized again (on its new screen)
        w->setWindowState(w->windowState() & ~(Qt::WindowMaximized | Qt::WindowFullScreen));
    }
    w->setScreen(screen);
    QRect avail = screen->availableGeometry();
    QSize size(qBound(200, o["w"].toInt(800), avail.width()), qBound(150, o["h"].toInt(600), avail.height()));
    QPoint pos = screen->geometry().topLeft() + QPoint(o["x"].toInt(), o["y"].toInt());
    if(!same_screen || !o.contains("x") || !o.contains("y")) {
        pos = avail.center() - QPoint(size.width() / 2, size.height() / 2);
    }
    // all of it on the screen
    pos.setX(qBound(avail.left(), pos.x(), avail.right() + 1 - size.width()));
    pos.setY(qBound(avail.top(), pos.y(), avail.bottom() + 1 - size.height()));
    w->setGeometry(QRect(pos, size));
    qCDebug(LOG_WINDOWS).noquote() << QString("%1 on %2%3: %4x%5+%6+%7%8")
        .arg(w->windowTitle(), screen->name(), same_screen ? "" : QString(" (%1 not connected)").arg(o["screen"].toString()))
        .arg(size.width()).arg(size.height()).arg(pos.x()).arg(pos.y())
        .arg(o["full"].toBool() ? " full screen" : o["max"].toBool() ? " maximized" : "");
    if(o.contains("top") && o["top"].toBool() != isOnTop(w)) {
        setOnTop(w, o["top"].toBool());
    }
    if(o["full"].toBool()) {
        w->setWindowState(Qt::WindowFullScreen);
    } else if(o["max"].toBool()) {
        w->setWindowState(Qt::WindowMaximized);
    }
}

bool isOnTop(QWidget* w) {
    return w->window()->windowFlags().testFlag(Qt::WindowStaysOnTopHint);
}

void setOnTop(QWidget* w, bool on) {
    w = w->window();
    bool visible = w->isVisible();
    // (Qt hides a window whose flags change)
    w->setWindowFlag(Qt::WindowStaysOnTopHint, on);
    if(visible) {
        w->show();
    }
}

void toggleFullScreen(QWidget* w) {
    w = w->window();
    w->setWindowState(w->windowState() ^ Qt::WindowFullScreen);
}

void addFullScreenShortcut(QWidget* w) {
    auto shortcut = new QShortcut(QKeySequence(Qt::Key_F11), w);
    shortcut->setContext(Qt::WindowShortcut);
    QObject::connect(shortcut, &QShortcut::activated, w, [w]() {toggleFullScreen(w);});
}

////////////////////////////////// PanelManager //////////////////////////////////

PanelManager* PanelManager::get() {
    // a new one after a restart (Settings: restart now): the old one went with the old application
    static QPointer<PanelManager> instance;
    if(instance.isNull()) {
        instance = new PanelManager(qApp);
    }
    return instance;
}

PanelManager::PanelManager(QObject* parent) : QObject(parent) {
    // monitors plugged in and out while the GCS runs
    connect(qApp, &QGuiApplication::screenRemoved, this, &PanelManager::screenRemoved);
    connect(qApp, &QGuiApplication::screenAdded, this, &PanelManager::screenAdded);
    // the windows moved or resized: saved once they stop
    save_timer = new QTimer(this);
    save_timer->setSingleShot(true);
    save_timer->setInterval(500);
    connect(save_timer, &QTimer::timeout, this, &PanelManager::save);
}

QString PanelManager::idFromMime(const QMimeData* mime) {
    if(mime == nullptr || !mime->hasFormat(MIME)) {
        return QString();
    }
    return QString::fromUtf8(mime->data(MIME));
}

void PanelManager::registerPanel(QString id, QWidget* w, QString title, QString icon, PanelTabs* tabs) {
    w->setProperty("panel_id", id);
    Panel p;
    p.widget = w;
    p.title = title;
    p.icon = icon;
    p.location = tabs ? tabs->id() : "rail";
    p.initial_location = p.location;
    p.initial_index = tabs ? tabs->indexOf(w) : 0;
    p.order = panels.size();
    panels[id] = p;
}

void PanelManager::registerTabs(PanelTabs* tabs) {
    tab_groups.append(tabs);
}

void PanelManager::setMap(MapWidget* m) {
    if(_map == nullptr) {
        _map = m;
        registerTabs(m->bottomTabs());
        connect(m, &MapWidget::railCardResized, this, [=,this](QWidget* widget, QSize size) {
            for(auto &p: panels) {
                if(p.widget == widget) {
                    p.rail_size = size;
                }
            }
            save();
        });
        connect(m, &MapWidget::railCardMoved, this, [=,this](QWidget* widget, QPoint pos) {
            for(auto &p: panels) {
                if(p.widget == widget) {
                    p.rail_pos = pos;
                }
            }
            save();
        });
    }
}

PanelTabs* PanelManager::tabsById(QString id) {
    for(auto &t: tab_groups) {
        if(t && t->id() == id) {
            return t;
        }
    }
    return nullptr;
}

/// Take the panel out of its tab group or the rail.
void PanelManager::detach(QString id) {
    auto &p = panels[id];
    if(p.location == "rail") {
        if(_map) {
            _map->removeRailPanel(p.widget);
        }
    } else if(auto tabs = tabsById(p.location)) {
        int index = tabs->indexOf(p.widget);
        if(index >= 0) {
            tabs->removeTab(index);
        }
    }
    p.location = "";
}

void PanelManager::moveToTabs(QString id, PanelTabs* tabs, int index) {
    if(!contains(id) || tabs == nullptr) {
        return;
    }
    auto &p = panels[id];
    if(p.location == tabs->id()) {
        // reorder in the same group
        int old = tabs->indexOf(p.widget);
        if(index < 0 || index == old) {
            return;
        }
        tabs->tabBar()->moveTab(old, qMin(index, tabs->count() - 1));
        save();
        return;
    }
    detach(id);
    index = tabs->insertTab(index, p.widget, p.title);
    tabs->setCurrentIndex(index);
    p.widget->show();
    p.location = tabs->id();
    save();
    QTimer::singleShot(0, this, &PanelManager::cleanupEmptySplits);
}

PanelTabs* PanelManager::createSplitBelow(PanelTabs* above, QString id) {
    auto splitter = qobject_cast<QSplitter*>(above->parentWidget());
    if(splitter == nullptr) {
        return nullptr;
    }
    if(id.isEmpty()) {
        do {
            id = QString("split_%1").arg(++split_count);
        } while(tabsById(id));
    }
    auto tabs = new PanelTabs(id);
    int index = splitter->indexOf(above);
    splitter->insertWidget(index + 1, tabs);
    // the new group takes half of the one above, once the splitter has its size (at start the
    // window is not shown yet)
    QPointer<QSplitter> sp = splitter;
    QPointer<PanelTabs> new_tabs = tabs;
    QPointer<PanelTabs> above_tabs = above;
    QTimer::singleShot(0, this, [=]() {
        if(!sp || !new_tabs || !above_tabs) {
            return;
        }
        auto sizes = sp->sizes();
        int a = sp->indexOf(above_tabs), b = sp->indexOf(new_tabs);
        if(a < 0 || b < 0) {
            return;
        }
        int total = sizes[a] + sizes[b];
        sizes[a] = total - total / 2;
        sizes[b] = total / 2;
        sp->setSizes(sizes);
    });
    tabs->setProperty("split_after", above->id());
    registerTabs(tabs);
    splits.append(tabs);
    return tabs;
}

void PanelManager::moveToNewTabsBelow(QString id, PanelTabs* above) {
    if(!contains(id) || above == nullptr) {
        return;
    }
    auto tabs = createSplitBelow(above);
    if(tabs) {
        moveToTabs(id, tabs);
    }
}

void PanelManager::moveToRail(QString id, int index) {
    if(!contains(id) || _map == nullptr) {
        return;
    }
    if(panels[id].location == "rail") {
        int old = _map->railIndexOf(panels[id].widget);
        if(index < 0 || index == old || index == old + 1) {
            return;     // already there
        }
        if(old < index) {
            index--;    // after taking it out
        }
    }
    detach(id);
    auto &p = panels[id];
    _map->addRailPanel(id, p.widget, p.title, p.icon, index);
    _map->setRailCardSize(p.widget, p.rail_size);
    _map->setRailCardPos(p.widget, p.rail_pos);
    p.location = "rail";
    save();
    QTimer::singleShot(0, this, &PanelManager::cleanupEmptySplits);
}

void PanelManager::cleanupEmptySplits() {
    for(auto &t: QList<QPointer<PanelTabs>>(splits)) {
        if(t && t->count() == 0) {
            splits.removeAll(t);
            tab_groups.removeAll(t);
            t->deleteLater();
        }
    }
    splits.removeAll(nullptr);
    tab_groups.removeAll(nullptr);
    // a window without panels goes, the others show the titles of their panels
    for(auto &w: QList<QPointer<PanelWindow>>(windows)) {
        if(!w) {
            continue;
        }
        QStringList titles;
        for(auto &t: tab_groups) {
            if(t && t->window() == w) {
                for(int i=0; i<t->count(); i++) {
                    titles.append(t->tabText(i));
                }
            }
        }
        if(titles.isEmpty()) {
            windows.removeAll(w);
            tab_groups.removeAll(w->tabs());
            w->deleteLater();
        } else {
            w->setWindowTitle(titles.join(", ") + " - PprzGCS");
        }
    }
    windows.removeAll(nullptr);
    save();
    emit panelsMoved();
}

void PanelManager::save() {
    if(restoring || shutting_down) {
        return;
    }
    save_timer->stop();
    QJsonArray js_splits;
    for(auto &t: splits) {
        if(t && t->count() > 0) {
            js_splits.append(QJsonObject{{"id", t->id()}, {"after", t->property("split_after").toString()}});
        }
    }
    QJsonObject js_panels;
    for(auto it = panels.begin(); it != panels.end(); ++it) {
        if(!it->widget) {
            continue;
        }
        int index = 0;
        if(auto tabs = tabsById(it->location)) {
            index = tabs->indexOf(it->widget);
        } else if(it->location == "rail" && _map) {
            index = _map->railIndexOf(it->widget);
        }
        // where the layout file has it: when the file changes, the file wins for this panel
        QJsonObject o{{"in", it->location}, {"index", index}, {"from", it->initial_location}};
        if(it->rail_size.isValid()) {
            o["w"] = it->rail_size.width();
            o["h"] = it->rail_size.height();
        }

        js_panels[it.key()] = o;
    }
    QJsonArray js_windows;
    for(auto &w: windows) {
        if(w) {
            js_windows.append(QJsonObject{{"id", w->id()}, {"place", windowPlacement(w)}});
        }
    }
    QJsonObject js_layout_windows;
    for(auto &lw: layout_windows) {
        // not while on the main screen because its screen is not connected (the layout file or
        // the last placement then applies at the next start)
        if(lw.window && lw.window->isVisible() && !lw.window->isMinimized() &&
           !lw.window->property("kept_placement").isValid()) {
            lw.place = windowPlacement(lw.window);
        }
        if(lw.window && !lw.place.isEmpty()) {
            js_layout_windows[lw.window->id()] = lw.place;
        }
    }
    QJsonObject root{{"version", 3}, {"windows", js_windows}, {"layout_windows", js_layout_windows},
                     {"splits", js_splits}, {"panels", js_panels}};
    QSettings settings(appConfig()->value("SETTINGS_PATH").toString(), QSettings::IniFormat);
    settings.setValue("panels/" + layout_name, QString(QJsonDocument(root).toJson(QJsonDocument::Compact)));
}

/// Put the panels where they were last time (unknown panels or groups are skipped).
void PanelManager::restore() {
    QSettings settings(appConfig()->value("SETTINGS_PATH").toString(), QSettings::IniFormat);
    auto txt = settings.value("panels/" + layout_name).toString();
    if(txt.isEmpty()) {
        return;
    }
    auto root = QJsonDocument::fromJson(txt.toUtf8()).object();
    restoring = true;
    auto js_layout_windows = root["layout_windows"].toObject();
    for(auto &lw: layout_windows) {
        if(lw.window && js_layout_windows.contains(lw.window->id())) {
            lw.place = js_layout_windows[lw.window->id()].toObject();
            restoreWindowPlacement(lw.window, lw.place);
        }
    }
    for(auto v: root["windows"].toArray()) {
        auto o = v.toObject();
        if(!o["id"].toString().isEmpty() && !tabsById(o["id"].toString())) {
            auto w = createWindow(o["id"].toString());
            restoreWindowPlacement(w, o["place"].toObject());
            // once the main window is shown (at start, the event loop runs after it), and before
            // its splits take their sizes
            QPointer<PanelWindow> pw = w;
            QTimer::singleShot(0, this, [pw]() {
                if(pw) {
                    pw->show();
                }
            });
        }
    }
    for(auto v: root["splits"].toArray()) {
        auto o = v.toObject();
        auto above = tabsById(o["after"].toString());
        if(above && !tabsById(o["id"].toString())) {
            createSplitBelow(above, o["id"].toString());
        }
    }
    // in the saved order, so the indexes are right
    struct Item {QString id; QString in; int index;};
    QList<Item> items;
    auto js_panels = root["panels"].toObject();
    for(auto it = js_panels.begin(); it != js_panels.end(); ++it) {
        auto o = it->toObject();
        // version 1 had no positions on the rail
        int index = (o["in"].toString() == "rail" && root["version"].toInt() < 2) ? -1 : o["index"].toInt();
        items.append({it.key(), o["in"].toString(), index});
        if(contains(it.key()) && o.contains("w")) {
            panels[it.key()].rail_size = QSize(o["w"].toInt(), o["h"].toInt());
        }

    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {return a.index < b.index;});
    // where they were, and in the same order (a panel already in its group is moved in it)
    for(auto &item: items) {
        if(!contains(item.id) || layoutFileMoved(item.id, js_panels[item.id].toObject())) {
            continue;
        }
        if(item.in == "rail") {
            if(panels[item.id].location != "rail") {
                moveToRail(item.id, item.index);
            } else if(_map) {
                int old = _map->railIndexOf(panels[item.id].widget);
                if(item.index >= 0 && old != item.index) {
                    detach(item.id);
                    auto &p = panels[item.id];
                    _map->addRailPanel(item.id, p.widget, p.title, p.icon, item.index);
                    p.location = "rail";
                }
                _map->setRailCardSize(panels[item.id].widget, panels[item.id].rail_size);
                _map->setRailCardPos(panels[item.id].widget, panels[item.id].rail_pos);
            }
        } else if(auto tabs = tabsById(item.in)) {
            moveToTabs(item.id, tabs, item.index);
        }
    }
    // the first tab of each group
    for(auto &t: tab_groups) {
        if(t && t->count() > 0) {
            t->setCurrentIndex(0);
        }
    }
    restoring = false;
    cleanupEmptySplits();
}

/// The layout file has put this panel somewhere else since it was saved: its place in the file wins.
/// Saved before version 3 (no "from"): only when the file puts it in one of its windows.
bool PanelManager::layoutFileMoved(const QString& id, const QJsonObject& saved) {
    auto &p = panels[id];
    if(saved.contains("from")) {
        return saved["from"].toString() != p.initial_location;
    }
    auto tabs = tabsById(p.initial_location);
    if(!tabs || saved["in"].toString() == p.initial_location) {
        return false;
    }
    for(auto &lw: layout_windows) {
        if(lw.window && lw.window == tabs->window()) {
            return true;
        }
    }
    return false;
}

/// Back to the layout file's arrangement.
void PanelManager::reset() {
    restoring = true;
    for(auto &lw: layout_windows) {
        if(lw.window) {
            lw.place = QJsonObject();
            lw.window->setWindowState(Qt::WindowNoState);
            restoreWindowPlacement(lw.window, lw.initial_place);
            lw.window->show();
        }
    }
    for(auto &p: panels) {
        p.rail_size = QSize();
        p.rail_pos = QPoint(-1, -1);
        if(_map && p.location == "rail") {
            _map->setRailCardSize(p.widget, QSize());
            _map->setRailCardPos(p.widget, QPoint(-1, -1));
        }
    }
    QList<QString> ids = panels.keys();
    std::sort(ids.begin(), ids.end(), [this](const QString& a, const QString& b) {
        return panels[a].initial_index < panels[b].initial_index;
    });
    for(auto &id: ids) {
        auto &p = panels[id];
        if(!p.widget || p.location == p.initial_location) {
            continue;
        }
        if(p.initial_location == "rail") {
            moveToRail(id);
        } else if(auto tabs = tabsById(p.initial_location)) {
            moveToTabs(id, tabs, p.initial_index);
        }
    }
    for(auto &t: tab_groups) {
        if(t && t->count() > 0) {
            t->setCurrentIndex(0);
        }
    }
    restoring = false;
    cleanupEmptySplits();
}

/// Where a panel dragged over global_pos would go.
PanelManager::Target PanelManager::targetAt(QPoint global_pos, QString id) {
    Target t;
    auto w = QApplication::widgetAt(global_pos);
    for(; w != nullptr; w = w->parentWidget()) {
        if(w == drop_hint) {
            continue;
        }
        if(w->objectName() == "map_rail") {
            t.kind = RAIL;
            t.rect = QRect(w->mapToGlobal(QPoint(0, 0)), w->size());
            if(_map) {
                QRect line;
                t.index = _map->railInsertAt(global_pos, &line);
                if(line.isValid()) {
                    t.rect = line;      // a line where it goes
                }
            }
            return t;
        }
        if(auto tabs = qobject_cast<PanelTabs*>(w)) {
            QPoint pos = tabs->mapFromGlobal(global_pos);
            QRect r(tabs->mapToGlobal(QPoint(0, 0)), tabs->size());
            bool alone = panels.value(id).location == tabs->id() && tabs->count() == 1;
            bool on_bar = tabs->tabBar()->geometry().contains(pos);
            if(!on_bar && tabs->isSplittable() && pos.y() > tabs->height() * 0.6 && !alone) {
                t.kind = SPLIT;
                t.rect = QRect(r.left(), r.top() + r.height() / 2, r.width(), r.height() - r.height() / 2);
            } else {
                t.kind = tabs->id() == "map_bottom" ? BOTTOM : TABS;
                t.rect = r;
                if(on_bar) {
                    t.index = tabs->tabBar()->tabAt(tabs->tabBar()->mapFrom(tabs, pos));
                }
            }
            t.tabs = tabs;
            return t;
        }
        if(auto map = qobject_cast<MapWidget*>(w)) {
            t.kind = BOTTOM;
            t.tabs = map->bottomTabs();
            int h = map->height() * 35 / 100;
            QRect r(map->mapToGlobal(QPoint(0, map->height() - h)), QSize(map->width(), h));
            t.rect = r;
            return t;
        }
    }
    return t;
}

void PanelManager::startDrag(QString id, QWidget* source, QPixmap pixmap) {
    if(!contains(id) || !dragged_id.isEmpty()) {
        return;
    }
    auto window = source->window();
    dragged_id = id;
    drop_hint = new QWidget(window);
    drop_hint->setObjectName("panel_drop_hint");
    drop_hint->setAttribute(Qt::WA_TransparentForMouseEvents);
    drop_hint->setStyleSheet("#panel_drop_hint {background: rgba(29, 95, 201, 50); border: 2px solid #1d5fc9; border-radius: 6px;}");
    drop_hint->hide();

    // a panel can go to any of the windows
    QList<QPair<QPointer<QWidget>, bool>> accepted_drops;
    for(auto w: topWindows()) {
        accepted_drops.append({w, w->acceptDrops()});
        w->setAcceptDrops(true);
    }
    qApp->installEventFilter(this);

    auto drag = new QDrag(source);
    auto mime = new QMimeData();
    mime->setData(MIME, id.toUtf8());
    drag->setMimeData(mime);
    if(!pixmap.isNull()) {
        drag->setPixmap(pixmap.scaledToWidth(qMin(pixmap.width(), 160), Qt::SmoothTransformation));
    }
    // Escape cancels the drag: seen before the filter of the drag (installed by exec, so called
    // before this one, and which takes the key) once the drag runs
    drag_escaped = false;
    QTimer::singleShot(0, this, [this]() {
        if(!dragged_id.isEmpty()) {
            qApp->removeEventFilter(this);
            qApp->installEventFilter(this);
        }
    });
    auto action = drag->exec(Qt::MoveAction);
    QPoint drop_pos = QCursor::pos();

    qApp->removeEventFilter(this);
    for(auto &a: accepted_drops) {
        if(a.first) {
            a.first->setAcceptDrops(a.second);
        }
    }
    // dropped out of the GCS: a window of its own there (the window, if it is its only panel).
    // Not when the drag was cancelled with Escape (the same action)
    if(action == Qt::IgnoreAction && !drag_escaped && QApplication::widgetAt(drop_pos) == nullptr) {
        QTimer::singleShot(0, this, [=,this]() {moveToNewWindow(id, drop_pos);});
    }
    if(drop_hint) {
        drop_hint->deleteLater();
    }
    dragged_id.clear();
}

bool PanelManager::eventFilter(QObject* obj, QEvent* event) {
    (void)obj;
    auto type = event->type();
    if(type == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        drag_escaped = true;
        return false;   // the drag is cancelled by Qt
    }
    if(type != QEvent::DragEnter && type != QEvent::DragMove && type != QEvent::Drop && type != QEvent::DragLeave) {
        return false;
    }
    if(type == QEvent::DragLeave) {
        if(drop_hint) {
            drop_hint->hide();
        }
        return false;
    }
    auto e = static_cast<QDropEvent*>(event);
    QString id = idFromMime(e->mimeData());
    if(id.isEmpty()) {
        return false;
    }
    auto receiver = qobject_cast<QWidget*>(obj);
    if(receiver == nullptr) {
        return false;
    }
    QPoint global = receiver->mapToGlobal(e->position().toPoint());
    auto t = targetAt(global, id);

    if(type == QEvent::Drop) {
        if(drop_hint) {
            drop_hint->hide();
        }
        // after the drag (the source tab bar or rail button may be removed)
        QPointer<PanelTabs> tabs = t.tabs;
        int index = t.index;
        switch(t.kind) {
        case RAIL:
            QTimer::singleShot(0, this, [=,this]() {moveToRail(id, index);});
            break;
        case TABS:
        case BOTTOM:
            QTimer::singleShot(0, this, [=,this]() {if(tabs) moveToTabs(id, tabs, index);});
            break;
        case SPLIT:
            QTimer::singleShot(0, this, [=,this]() {if(tabs) moveToNewTabsBelow(id, tabs);});
            break;
        case NONE:
            e->ignore();
            return true;
        }
        e->acceptProposedAction();
        return true;
    }

    if(t.kind == NONE) {
        if(drop_hint) {
            drop_hint->hide();
        }
        e->ignore();
        return true;
    }
    if(drop_hint) {
        if(drop_hint->parentWidget() != receiver->window()) {
            drop_hint->setParent(receiver->window());
        }
        auto window = drop_hint->parentWidget();
        drop_hint->setGeometry(QRect(window->mapFromGlobal(t.rect.topLeft()), t.rect.size()));
        drop_hint->raise();
        drop_hint->show();
    }
    e->acceptProposedAction();
    return true;
}

////////////////////////////////// PanelTabs //////////////////////////////////

PanelTabs::PanelTabs(QString id, QWidget* parent, bool splittable) : QTabWidget(parent),
    _id(id), splittable(splittable)
{
    setObjectName(id);
    setTabBar(new PanelTabBar(this));
    setDocumentMode(true);
    hide();     // until a panel is added
}

int PanelTabs::indexOfPanel(QString id) {
    for(int i=0; i<count(); i++) {
        if(panelAt(i) == id) {
            return i;
        }
    }
    return -1;
}

QString PanelTabs::panelAt(int index) {
    auto w = widget(index);
    if(w == nullptr) {
        return QString();
    }
    return w->property("panel_id").toString();
}

void PanelTabs::tabInserted(int index) {
    QTabWidget::tabInserted(index);
    setVisible(count() > 0);
    updateBar();
}

void PanelTabs::tabRemoved(int index) {
    QTabWidget::tabRemoved(index);
    setVisible(count() > 0);
    updateBar();
}

/// No tab bar when the only panel is one without a tab of its own (e.g. the strips, as they were
/// before they could be moved: <tabs bar="auto"> in the layout), in whichever group or window it
/// is: it is then moved with its right click menu
void PanelTabs::updateBar() {
    bool alone_without_tab = count() == 1 && widget(0)->property("panel_hide_bar").toBool();
    tabBar()->setVisible(!alone_without_tab);
}

/// Right click on a panel (not handled by it) whose tab bar is hidden: its menu
void PanelTabs::contextMenuEvent(QContextMenuEvent* e) {
    if(tabBar()->isVisible() || count() == 0) {
        QTabWidget::contextMenuEvent(e);
        return;
    }
    PanelManager::get()->panelMenu(panelAt(currentIndex()), this, e->globalPos());
}

////////////////////////////////// PanelTabBar //////////////////////////////////

PanelTabBar::PanelTabBar(PanelTabs* tabs) : QTabBar(tabs), tabs(tabs) {
    setToolTip("Drag a tab to move it");
}

void PanelTabBar::mousePressEvent(QMouseEvent* e) {
    press_pos = e->position().toPoint();
    press_index = tabAt(press_pos);
    QTabBar::mousePressEvent(e);
}

void PanelTabBar::mouseMoveEvent(QMouseEvent* e) {
    if((e->buttons() & Qt::LeftButton) && press_index >= 0 &&
       (e->position().toPoint() - press_pos).manhattanLength() > QApplication::startDragDistance() * 2) {
        QString id = tabs->panelAt(press_index);
        auto pix = grab(tabRect(press_index));
        press_index = -1;
        PanelManager::get()->startDrag(id, this, pix);
        return;
    }
    QTabBar::mouseMoveEvent(e);
}

void PanelTabBar::contextMenuEvent(QContextMenuEvent* e) {
    QString id = tabs->panelAt(tabAt(e->pos()));
    if(id.isEmpty()) {
        QTabBar::contextMenuEvent(e);
        return;
    }
    PanelManager::get()->panelMenu(id, tabs, e->globalPos());
}

/// A name for a tab group in the menus: its panels (or its place when it is empty), and its window
QString PanelManager::groupName(PanelTabs* tabs) {
    QStringList titles;
    for(int i=0; i<tabs->count(); i++) {
        titles.append(title(tabs->panelAt(i)));
    }
    QString name = titles.join(", ");
    if(tabs->id() == "map_bottom") {
        name = titles.isEmpty() ? "Bottom of the map" : QString("Bottom of the map (%1)").arg(name);
    } else if(titles.isEmpty()) {
        // the panels the layout file has there
        QStringList initial;
        for(auto &p: panels) {
            if(p.widget && p.initial_location == tabs->id()) {
                initial.append(p.title);
            }
        }
        name = initial.isEmpty() ? QString("Empty group %1").arg(tabs->id())
                                 : QString("Place of %1 (empty)").arg(initial.join(", "));
    }
    auto w = tabs->window();
    if(_map && w != _map->window()) {
        name += QString(" - %1").arg(w->windowTitle().remove(" - PprzGCS"));
    }
    return name;
}

void PanelManager::panelMenu(QString id, PanelTabs* tabs, QPoint pos) {
    if(!contains(id)) {
        return;
    }
    auto &p = panels[id];
    QMenu menu;
    if(inWindow(id)) {
        menu.addAction("Back to the main window", this, [=,this]() {moveHome(id);});
    }
    if(!inWindow(id) || (tabs && tabs->count() > 1)) {
        menu.addAction("Open in a new window", this, [=,this]() {moveToNewWindow(id, pos);});
    }
    // as dragging it (e.g. the strips, without a tab to drag)
    auto move_menu = menu.addMenu("Move to");
    if(_map && p.location != "rail" && !p.icon.isEmpty()) {
        move_menu->addAction("The map rail", this, [=,this]() {moveToRail(id);});
    }
    QList<PanelTabs*> groups;
    for(auto &t: tab_groups) {
        // (the empty groups of the panel windows go with their window)
        if(t && t->id() != p.location && (t->count() > 0 || !qobject_cast<PanelWindow*>(t->window()))) {
            groups.append(t);
        }
    }
    if(!move_menu->isEmpty() && !groups.isEmpty()) {
        move_menu->addSeparator();
    }
    for(auto t: groups) {
        QPointer<PanelTabs> pt = t;
        move_menu->addAction(groupName(t), this, [=,this]() {
            if(pt) {
                moveToTabs(id, pt);
                showPanel(id);
            }
        });
    }
    move_menu->setEnabled(!move_menu->isEmpty());
    // the window of the panel (e.g. a PFD or the video on a screen of its own)
    if(tabs) {
        menu.addSeparator();
        auto full = menu.addAction("Full screen", this, [tabs]() {toggleFullScreen(tabs);});
        full->setShortcut(QKeySequence(Qt::Key_F11));
        full->setCheckable(true);
        full->setChecked(tabs->window()->isFullScreen());
        if(qobject_cast<GcsWindow*>(tabs->window())) {
            QPointer<QWidget> w = tabs->window();
            auto top = menu.addAction("Always on top", this, [=,this](bool on) {
                if(w) {
                    setOnTop(w, on);
                    saveLater();
                }
            });
            top->setCheckable(true);
            top->setChecked(isOnTop(w));
        }
    }
    menu.exec(pos);
}

void PanelManager::showPanel(QString id) {
    if(!contains(id)) {
        return;
    }
    auto &p = panels[id];
    if(p.location == "rail") {
        if(_map) {
            _map->openRailPanel(p.widget);
        }
    } else if(auto tabs = tabsById(p.location)) {
        tabs->setCurrentWidget(p.widget);
    }
}

////////////////////////////////// Panel windows //////////////////////////////////

QList<QWidget*> PanelManager::topWindows() {
    QList<QWidget*> list;
    if(_map) {
        list.append(_map->window());
    }
    for(auto &t: tab_groups) {
        if(t && !list.contains(t->window())) {
            list.append(t->window());
        }
    }
    return list;
}

PanelWindow* PanelManager::createWindow(QString id) {
    if(id.isEmpty()) {
        int n = 0;
        do {
            id = QString("window_%1").arg(++n);
        } while(tabsById(id));
    }
    auto w = new PanelWindow(id);
    windows.append(w);
    registerTabs(w->tabs());
    connect(w, &PanelWindow::placementChanged, this, &PanelManager::saveLater);
    connect(w, &PanelWindow::closeRequested, this, &PanelManager::closeWindow);
    return w;
}

PanelWindow* PanelManager::windowOf(QString id) {
    if(!contains(id)) {
        return nullptr;
    }
    for(auto &w: windows) {
        if(w && panels[id].widget->window() == w) {
            return w;
        }
    }
    return nullptr;
}

bool PanelManager::inWindow(QString id) {
    return windowOf(id) != nullptr;
}

void PanelManager::moveToNewWindow(QString id, QPoint global_pos) {
    if(!contains(id)) {
        return;
    }
    auto &p = panels[id];
    auto old = windowOf(id);
    if(old && old->tabs()->count() == 1 && old->tabs()->indexOf(p.widget) == 0) {
        // its only panel: the window goes there
        old->move(global_pos - QPoint(20, 10));
        old->raise();
        return;
    }
    QSize size = p.widget->isVisible() ? p.widget->size() : p.widget->sizeHint();
    if(p.location == "rail" && p.rail_size.isValid()) {
        size = p.rail_size;
    }
    size = size.expandedTo(QSize(360, 280));
    auto w = createWindow();
    // the window is on the screen of the drop (with its title bar there)
    auto screen = QGuiApplication::screenAt(global_pos);
    QRect avail = screen ? screen->availableGeometry() : QRect(global_pos, size);
    size = size.boundedTo(avail.size());
    QPoint pos = global_pos - QPoint(20, 10);
    pos.setX(qBound(avail.left(), pos.x(), avail.right() + 1 - size.width()));
    pos.setY(qBound(avail.top(), pos.y(), avail.bottom() + 1 - size.height()));
    w->setGeometry(QRect(pos, size));
    moveToTabs(id, w->tabs());
    w->show();
    w->raise();
    w->activateWindow();
}

void PanelManager::moveHome(QString id) {
    if(!contains(id)) {
        return;
    }
    auto &p = panels[id];
    if(p.initial_location == "rail") {
        // among the panels on the rail, in the order of the layout file
        int index = 0;
        for(auto &other: panels) {
            if(other.widget && other.location == "rail" && other.order < p.order) {
                index++;
            }
        }
        moveToRail(id, index);
    } else if(auto tabs = tabsById(p.initial_location)) {
        moveToTabs(id, tabs, p.initial_index);
    }
}

/// The panels of a closed window go back where the layout file has them.
void PanelManager::closeWindow(PanelWindow* w) {
    QList<QString> ids;
    for(auto it = panels.begin(); it != panels.end(); ++it) {
        if(it->widget && it->widget->window() == w) {
            ids.append(it.key());
        }
    }
    std::sort(ids.begin(), ids.end(), [this](const QString& a, const QString& b) {
        return panels[a].initial_index < panels[b].initial_index;
    });
    for(auto &id: ids) {
        moveHome(id);
    }
    // a panel without a place in the main window stays (cannot happen with a layout file)
    cleanupEmptySplits();
}

QList<QWidget*> PanelManager::gcsWindows() {
    QList<QWidget*> list;
    for(auto w: QApplication::topLevelWidgets()) {
        if(w->inherits("PprzMain") || qobject_cast<GcsWindow*>(w) != nullptr) {
            list.append(w);
        }
    }
    return list;
}

/// A monitor is unplugged: its windows go to the main screen, and remember where they were
/// (Qt only moves them after this signal), to go back when it is plugged in again.
void PanelManager::screenRemoved(QScreen* screen) {
    qCDebug(LOG_WINDOWS).noquote() << "Screen removed:" << screen->name();
    for(auto w: gcsWindows()) {
        if(w->screen() != screen) {
            continue;
        }
        if(!w->property("kept_placement").isValid()) {
            w->setProperty("kept_placement", windowPlacement(w));
        }
        // once Qt has moved it (it may be out of the screens): centered on the main screen
        QPointer<QWidget> pw = w;
        QTimer::singleShot(0, this, [pw]() {
            if(pw) {
                restoreWindowPlacement(pw, pw->property("kept_placement").toJsonObject());
            }
        });
    }
}

/// A monitor is plugged in: the windows that were on it go back.
void PanelManager::screenAdded(QScreen* screen) {
    qCDebug(LOG_WINDOWS).noquote() << "Screen added:" << screen->name();
    QPointer<QScreen> ps = screen;
    // once the window manager knows the screen too
    QTimer::singleShot(1000, this, [=,this]() {
        if(!ps) {
            return;
        }
        for(auto w: gcsWindows()) {
            auto kept = w->property("kept_placement");
            if(kept.isValid() && findScreen(kept.toJsonObject()["screen"].toString()) == ps) {
                restoreWindowPlacement(w, kept.toJsonObject());
            }
        }
    });
}

void PanelManager::saveLater() {
    if(!restoring && !shutting_down) {
        save_timer->start();
    }
}

void PanelManager::deleteWindows() {
    shutting_down = true;
    save_timer->stop();
    for(auto &w: windows) {
        delete w;
    }
    windows.clear();
    deleteLayoutWindows();
    splits.removeAll(nullptr);
    tab_groups.removeAll(nullptr);
}

void PanelManager::addLayoutWindow(GcsWindow* w, QJsonObject initial_place) {
    layout_windows.append({w, initial_place, QJsonObject()});
    restoreWindowPlacement(w, initial_place);
    connect(w, &GcsWindow::placementChanged, this, &PanelManager::saveLater);
}

void PanelManager::deleteLayoutWindows() {
    for(auto &lw: layout_windows) {
        delete lw.window;
    }
    layout_windows.clear();
}

QList<GcsWindow*> PanelManager::layoutWindows() {
    QList<GcsWindow*> list;
    for(auto &lw: layout_windows) {
        if(lw.window) {
            list.append(lw.window);
        }
    }
    return list;
}

GcsWindow::GcsWindow(QString id, QString title) : QWidget(nullptr, Qt::Window), _id(id) {
    setAttribute(Qt::WA_QuitOnClose, false);    // the GCS quits with its main window
    setWindowIcon(QIcon(":/pictures/icon.svg"));
    setWindowTitle(title.isEmpty() ? QString("PprzGCS") : title);
    addFullScreenShortcut(this);
}

void GcsWindow::moveEvent(QMoveEvent* e) {
    QWidget::moveEvent(e);
    if(isVisible()) {
        emit placementChanged();
    }
}

void GcsWindow::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    if(isVisible()) {
        emit placementChanged();
    }
}

void GcsWindow::changeEvent(QEvent* e) {
    QWidget::changeEvent(e);
    if(e->type() == QEvent::WindowStateChange) {
        emit placementChanged();
    }
}

PanelWindow::PanelWindow(QString id) : GcsWindow(id) {
    auto lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    // in a splitter: it can be split like the tab groups of the main window
    auto splitter = new QSplitter(Qt::Vertical, this);
    splitter->setChildrenCollapsible(false);
    lay->addWidget(splitter);
    _tabs = new PanelTabs(this->id(), splitter);
    splitter->addWidget(_tabs);
}

void PanelWindow::closeEvent(QCloseEvent* e) {
    if(!e->spontaneous()) {
        // the GCS quits (Qt closes all its windows first, and would not quit if one refused):
        // the panels stay here, to open in this window again at the next start
        e->accept();
        return;
    }
    // closed by the user: the PanelManager takes the panels back and deletes the window
    e->ignore();
    emit closeRequested(this);
}
