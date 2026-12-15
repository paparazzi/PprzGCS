#include "configurator.h"
#include <QtXml>
#include <QFile>
#include <QScreen>
#include <QGuiApplication>
#include <QVBoxLayout>
#include <QPushButton>
#include <QSplitter>
#include <QTabWidget>
#include "panels.h"
#include "dispatcher_ui.h"
#include "AircraftManager.h"
#include <QMainWindow>
#include <iostream>
#include "pprzmain.h"
#include <QLabel>
#include <QMessageBox>
#include <QFileInfo>
#include <iostream>
#include "configurable.h"
#include "widget_utils.h"
#include "gcs_utils.h"
#include "PprzApplication.h"
#include "speaker.h"

static const char* DEFAULT_WIDTH = "1600";
static const char* DEFAULT_HEIGHT = "800";

Q_LOGGING_CATEGORY(LOG_CONFIG, "config")

QWidget* rec_layout_build(QDomElement &ele, QSplitter* parent, int* size) {
    *size = ele.attribute("size", "10").toInt();
    if(ele.tagName() == "rows" or ele.tagName()=="columns") {
        QString id  = ele.attribute("id" , "");
        QSplitter* splitter = new QSplitter(parent);
        if(id != "") {
            splitter->setObjectName(id);
        }
        splitter->setChildrenCollapsible(false);
        if(ele.tagName()=="rows") {
            splitter->setOrientation(Qt::Vertical);
        } else{
            splitter->setOrientation(Qt::Horizontal);
        }

        QList<int> sizes;
        for(auto child=ele.firstChildElement(); !child.isNull(); child=child.nextSiblingElement()) {
            int s = 0;
            rec_layout_build(child, splitter, &s);
            sizes.append(s);
        }
        splitter->setSizes(sizes);

        if(parent != nullptr) {
            parent->addWidget(splitter);
        } else {
            return splitter;
        }

    } else if(ele.tagName()=="tabs") {
        // widgets as tabs: <tabs><widget name="flightplan" title="Flight plan"/>...</tabs>
        // the panels can be dragged to other groups, the bottom of the map or the map rail
        // the groups without an id are numbered (per application: a restart builds the layout again)
        QString tabs_id = ele.attribute("id");
        if(tabs_id.isEmpty()) {
            int tabs_count = qApp->property("pprz_tabs_count").toInt();
            qApp->setProperty("pprz_tabs_count", tabs_count + 1);
            tabs_id = tabs_count == 0 ? QString("tabs") : QString("tabs_%1").arg(tabs_count + 1);
        }
        auto tabs = new PanelTabs(tabs_id, parent);
        // bar="auto": no tab bar above its panels while one is alone in a group (also in another
        // group or window it was moved to); moved with its right click menu
        bool hide_bar = ele.attribute("bar") == "auto";
        PanelManager::get()->registerTabs(tabs);
        for(auto child=ele.firstChildElement("widget"); !child.isNull(); child=child.nextSiblingElement("widget")) {
            int s = 0;
            QWidget* w = rec_layout_build(child, nullptr, &s);
            w->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
            w->setProperty("panel_hide_bar", hide_bar);
            auto name = child.attribute("name");
            auto title = child.attribute("title", name);
            auto icon = child.attribute("icon", "rail_" + name.toLower() + ".svg");
            tabs->addTab(w, title);
            PanelManager::get()->registerPanel(child.attribute("id", name), w, title, icon, tabs);
            if(name == "checklist") {
                // no tab for an aircraft without a checklist (in whichever tab group it is now)
                QObject::connect(DispatcherUi::get(), &DispatcherUi::ac_selected, w, [w](QString ac_id) {
                    if(!AircraftManager::get()->aircraftExists(ac_id)) {
                        return;
                    }
                    bool has_checklist = !AircraftManager::get()->getAircraft(ac_id)->getChecklist().isEmpty();
                    for(auto p = w->parentWidget(); p != nullptr; p = p->parentWidget()) {
                        auto tw = qobject_cast<QTabWidget*>(p);
                        if(tw != nullptr && tw->indexOf(w) >= 0) {
                            tw->setTabVisible(tw->indexOf(w), has_checklist);
                            break;
                        }
                    }
                });
            }
        }
        if(parent != nullptr) {
            parent->addWidget(tabs);
        } else {
            return tabs;
        }
    } else if(ele.tagName()=="widget") {
        QString name = ele.attribute("name", "");
        auto container = ele.attribute("container", "stack");
        if(name == "") {
            qCritical(LOG_CONFIG)  << "Invalid widget name";
            exit(-1);
        }

        QString alt = ele.attribute("alt", "");
        QString id  = ele.attribute("id" , name);

        QWidget* widget = makeWidget(parent, container, name, alt);
        widget->setObjectName(id);
        if(parent != nullptr) {
            // in a splitter, the widget takes the size the splitter gives it (some containers
            // are fixed-size for when they float over the map)
            widget->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
        }

        for(auto layout_ele=ele.firstChildElement(); !layout_ele.isNull(); layout_ele=layout_ele.nextSiblingElement()) {
            if(layout_ele.tagName() == "configure") {
                Configurable* c = dynamic_cast<Configurable*>(widget);
                if(c != nullptr) {
                    c->configure(layout_ele);
                } else {
                    qCritical(LOG_CONFIG)  << "Class does not inherit from Configurable!!!";
                    exit(-1);
                }
            } else {
                qCritical(LOG_CONFIG)  << "Unhandled tag " + layout_ele.tagName();
                exit(-1);
            }
        }

        if(parent != nullptr) {
            parent->addWidget(widget);
        } else {
            return widget;
        }
    } else {
        qCritical(LOG_CONFIG)  << "Invalid tag: the tag should be one of [rows, columns, tabs, widget]";
        exit(-1);
    }
    return nullptr;
}

void configure_speech(QDomElement ele) {
    (void)ele;
    if(ele.isNull()) {
        return;
    }

    if(ele.hasAttribute("locale")) {
        auto locale = ele.attribute("locale");
        pprzApp()->toolbox()->speaker()->setLocale(locale);
    }

    for(auto m=ele.firstChildElement(); !m.isNull(); m=m.nextSiblingElement()) {
        bool ok;
        auto name = m.attribute("name");
        auto text = m.attribute("text");
        auto timeout = m.attribute("timeout").toInt(&ok);
        if(!ok) {continue;}
        auto priority = m.attribute("priority", "0").toInt(&ok);
        if(!ok) {continue;}
        int expire;
        if(m.hasAttribute("expire")) {
            expire = m.attribute("expire").toInt(&ok);
            if(!ok) {continue;}
        } else {
            expire = timeout;
        }
        auto onChangeStr = m.attribute("onChange", "false");
        auto postprocessing = m.attribute("postprocessing", "");
        bool onChange = false;
        if(onChangeStr == "1" || onChangeStr == "true") {
            onChange = true;
        }
        pprzApp()->toolbox()->speaker()->registerMessage(name, text, timeout, priority, expire, onChange, postprocessing);
    }

    if(speech()) {
        pprzApp()->toolbox()->speaker()->addSentence("Welcome to Paparazzi!");
    }
}

/// The screen of a <window>: its name (e.g. HDMI-1) or its number in the list of screens (0: the
/// first), as is (also when it is not connected: the window goes there when it is plugged in)
static QString screenName(QString screen) {
    auto screens = QGuiApplication::screens();
    bool is_number;
    int n = screen.toInt(&is_number);
    if(is_number && n >= 0 && n < screens.size()) {
        return screen;
    }
    for(auto s: screens) {
        if(s->name() == screen) {
            return screen;
        }
    }
    QStringList names;
    for(auto s: screens) {
        names.append(s->name());
    }
    qWarning(LOG_CONFIG).noquote() << QString("No screen %1 for a window of the layout (on the main screen); the screens are: %2")
                                      .arg(screen, names.join(", "));
    return screen;
}

/// A <window> of the layout: a window besides the main one (e.g. on another screen), with one child
/// like the main window: rows, columns, tabs or widget.
static QString buildLayoutWindow(QDomElement ele, int number) {
    auto child = ele.firstChildElement();
    if(child.isNull() || !child.nextSiblingElement().isNull()) {
        return "a \"window\" element must have exactly one child: rows, columns, tabs or widget.";
    }
    QString id = ele.attribute("id", QString("window_layout_%1").arg(number));
    auto w = new GcsWindow(id, ele.attribute("title", id));
    auto lay = new QVBoxLayout(w);
    lay->setContentsMargins(0, 0, 0, 0);
    // in a splitter: its tab groups can be split
    auto splitter = new QSplitter(Qt::Vertical, w);
    splitter->setChildrenCollapsible(false);
    lay->addWidget(splitter);
    int s;
    rec_layout_build(child, splitter, &s);

    auto is_true = [&](QString attr) {
        auto v = ele.attribute(attr, "false").toLower();
        return v == "true" || v == "1";
    };
    QJsonObject place{{"w", ele.attribute("width", "800").toInt()}, {"h", ele.attribute("height", "600").toInt()},
                      {"max", is_true("maximized")}, {"full", is_true("fullscreen")},
                      {"top", is_true("ontop")}};
    if(ele.hasAttribute("screen")) {
        place["screen"] = screenName(ele.attribute("screen"));
    } else if(QGuiApplication::primaryScreen()) {
        place["screen"] = QGuiApplication::primaryScreen()->name();
    }
    if(ele.hasAttribute("x") && ele.hasAttribute("y")) {
        place["x"] = ele.attribute("x").toInt();
        place["y"] = ele.attribute("y").toInt();
    }
    PanelManager::get()->addLayoutWindow(w, place);
    return QString();
}

/// A layout that cannot be used: the error in red on the terminal and in a dialog, which starts
/// with the default layout or quits
static PprzMain* layoutError(QString filename, QString error) {
    QString message = QString("The layout file %1 cannot be used: %2").arg(filename, error);
    qCritical(LOG_CONFIG).noquote() << message;
    QString default_layout = user_or_app_path("default_layout.xml");
    QMessageBox box(QMessageBox::Critical, "PprzGCS: layout error",
                    message + "\n\nFix the file, or choose another layout in Settings > General > Layout.");
    QPushButton* use_default = nullptr;
    if(QFileInfo(filename) != QFileInfo(default_layout)) {
        use_default = box.addButton("Start with the default layout", QMessageBox::AcceptRole);
    }
    box.addButton("Quit", QMessageBox::RejectRole);
    box.exec();
    if(use_default != nullptr && box.clickedButton() == use_default) {
        return configure(default_layout);
    }
    exit(-1);
}

PprzMain* configure(QString filename) {
    QDomDocument xmlLayout;
    QFile f(filename);
    if(!f.open(QFile::ReadOnly | QFile::Text)) {
        return layoutError(filename, "it cannot be opened.");
    }

    QString error;
    int line, column;
    bool parsed = xmlLayout.setContent(&f, &error, &line, &column);
    f.close();
    if(!parsed) {
        return layoutError(filename, QString("line %1, column %2: %3").arg(line).arg(column).arg(error));
    }

    QDomElement root = xmlLayout.documentElement();

    // the windows: <window> elements next to each other, the first one is the main window.
    // <layout> (the format before v1.4) is read as a <window>.
    QList<QDomElement> window_elements;
    for(auto e = root.firstChildElement(); !e.isNull(); e = e.nextSiblingElement()) {
        if(e.tagName() == "window" || e.tagName() == "layout") {
            window_elements.append(e);
        }
    }
    if(window_elements.isEmpty()) {
        return layoutError(filename, "no \"window\" element.");
    }
    auto main_ele = window_elements.takeFirst();

    int width = main_ele.attribute("width", DEFAULT_WIDTH).toInt();
    int height = main_ele.attribute("height", DEFAULT_HEIGHT).toInt();

    // its content, and <window> elements in it (the windows were in the main one before)
    QDomElement first_element;
    QList<QDomElement> inner_windows;
    for(auto e = main_ele.firstChildElement(); !e.isNull(); e = e.nextSiblingElement()) {
        if(e.tagName() == "window") {
            inner_windows.append(e);
        } else if(first_element.isNull()) {
            first_element = e;
        } else {
            first_element = QDomElement();
            break;
        }
    }
    if (first_element.isNull()) {
        return layoutError(filename, QString("the main \"%1\" element must have exactly one child: rows, columns or widget.")
                                     .arg(main_ele.tagName()));
    }
    window_elements = inner_windows + window_elements;

    int s;
    QWidget* widget = rec_layout_build(first_element, nullptr, &s);

    auto window = pprzApp()->mainWindow();
    window->setupUi(width, height, widget);
    window->restorePlacement(QFileInfo(filename).completeBaseName());

    for(int i=0; i<window_elements.size(); i++) {
        auto error = buildLayoutWindow(window_elements[i], i + 1);
        if(!error.isEmpty()) {
            PanelManager::get()->deleteLayoutWindows();
            return layoutError(filename, error);
        }
    }
    // shown with the main window (at start, the event loop runs after it), before the panels are
    // restored in them and their splits take their sizes
    for(auto w: PanelManager::get()->layoutWindows()) {
        QPointer<GcsWindow> pw = w;
        QTimer::singleShot(0, w, [pw]() {
            if(pw) {
                pw->show();
            }
        });
    }

    // the panels where the user put them last time, per layout file
    PanelManager::get()->setLayoutName(QFileInfo(filename).completeBaseName());
    PanelManager::get()->restore();


    //configure speech
    configure_speech(root.firstChildElement("speech"));


    return window;
}
