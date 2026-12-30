#include "pprzmain.h"
#include <QApplication>
#include <QPalette>
#include <QRegularExpression>
#include <QStyleFactory>
#include <QStyleHints>
#include <iostream>
#include "configurator.h"
#include <QNetworkProxy>
#include <QProcessEnvironment>
#include "pprz_dispatcher.h"
#include <QWizard>
#include "app_settings.h"
#include "gcs_utils.h"
#include <QSettings>
#include <QFileInfo>
#include "PprzApplication.h"
#include "gcs_utils.h"
#include "AircraftManager.h"
#include "globalconfig.h"
#include <QSocketNotifier>
#if defined(Q_OS_UNIX)
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "speaker.h"

#include "pprzgcs_version.h"
#ifndef PPRZGCS_VERSION
#error "you need to define PPRZGCS_VERSION!"
#endif

/// The computer is in dark mode (before the application sets its own palette).
bool system_is_dark() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    auto scheme = QGuiApplication::styleHints()->colorScheme();
    if(scheme != Qt::ColorScheme::Unknown) {
        return scheme == Qt::ColorScheme::Dark;
    }
#endif
    return QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
}

/// A dark style sheet: its QWidget background is dark (the night one); else (no background) light.
bool style_sheet_is_dark(const QString &style_sheet) {
    static const QRegularExpression re(R"((?:^|\})\s*QWidget\s*\{[^}]*background-color\s*:\s*([^;}]+))");
    auto m = re.match(style_sheet);
    if(m.hasMatch()) {
        QColor c(m.captured(1).trimmed());
        return c.isValid() && c.lightness() < 128;
    }
    return false;
}

/**
 * The palette of the style sheet, not of the computer: the widgets and colors that the style sheet
 * does not set (e.g. palette(mid)) are then light with the light style and dark with the night one,
 * also when the computer is in the other mode (else a mix of both).
 */
void set_palette(bool dark) {
    QApplication::setStyle(QStyleFactory::create("Fusion"));     // follows the palette on every OS
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QGuiApplication::styleHints()->setColorScheme(dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
#endif
    QPalette p;
    auto set = [&p](QPalette::ColorRole role, QColor c, QColor disabled = QColor()) {
        p.setColor(role, c);
        if(disabled.isValid()) {
            p.setColor(QPalette::Disabled, role, disabled);
        }
    };
    if(dark) {
        // the colors of night_style.qss
        set(QPalette::Window, QColor(0x1b1f25));
        set(QPalette::WindowText, QColor(0xe6e8eb), QColor(0x6e7781));
        set(QPalette::Base, QColor(0x232830));
        set(QPalette::AlternateBase, QColor(0x2a3038));
        set(QPalette::Text, QColor(0xe6e8eb), QColor(0x6e7781));
        set(QPalette::PlaceholderText, QColor(0x8c959f));
        set(QPalette::Button, QColor(0x2a3038));
        set(QPalette::ButtonText, QColor(0xe6e8eb), QColor(0x6e7781));
        set(QPalette::BrightText, QColor(0xff6b6b));
        set(QPalette::ToolTipBase, QColor(0x232830));
        set(QPalette::ToolTipText, QColor(0xe6e8eb));
        set(QPalette::Highlight, QColor(0x2d4a7a), QColor(0x333a44));
        set(QPalette::HighlightedText, QColor(0xffffff));
        set(QPalette::Link, QColor(0x6ca4f8));
        set(QPalette::LinkVisited, QColor(0xb392f0));
        set(QPalette::Light, QColor(0x444c56));
        set(QPalette::Midlight, QColor(0x3a424d));
        set(QPalette::Mid, QColor(0x3a424d));
        set(QPalette::Dark, QColor(0x15181d));
        set(QPalette::Shadow, QColor(0x0b0d10));
    } else {
        set(QPalette::Window, QColor(0xefefef));
        set(QPalette::WindowText, QColor(0x1f2328), QColor(0x8c959f));
        set(QPalette::Base, QColor(0xffffff));
        set(QPalette::AlternateBase, QColor(0xf6f8fa));
        set(QPalette::Text, QColor(0x1f2328), QColor(0x8c959f));
        set(QPalette::PlaceholderText, QColor(0x6e7781));
        set(QPalette::Button, QColor(0xefefef));
        set(QPalette::ButtonText, QColor(0x1f2328), QColor(0x8c959f));
        set(QPalette::BrightText, QColor(0xffffff));
        set(QPalette::ToolTipBase, QColor(0xffffdc));
        set(QPalette::ToolTipText, QColor(0x1f2328));
        set(QPalette::Highlight, QColor(0x308cc6), QColor(0xd0d7de));
        set(QPalette::HighlightedText, QColor(0xffffff));
        set(QPalette::Link, QColor(0x0969da));
        set(QPalette::LinkVisited, QColor(0x8250df));
        set(QPalette::Light, QColor(0xffffff));
        set(QPalette::Midlight, QColor(0xe3e3e3));
        set(QPalette::Mid, QColor(0xb8b8b8));
        set(QPalette::Dark, QColor(0x9f9f9f));
        set(QPalette::Shadow, QColor(0x767676));
    }
    QApplication::setPalette(p);
}

void launch_main_app() {
    auto settings = getAppSettings();
    // auto: the light (default) or the night style, as the computer is in light or dark mode
    QString auto_style = system_is_dark() ? "night_style.qss" : "default_style.qss";
    // a style or layout file that is not found (deleted, renamed, ...): start with the default one
    auto file_or_default = [&](QString key, QString default_file) {
        QString file = settings.value(key, default_file).toString();
        if(key == "APP_STYLE_FILE" && file == "auto") {
            file = auto_style;
        }
        QString path = user_or_app_path(file);
        if(!QFileInfo(path).isFile()) {
            qWarning() << key << settings.value(key).toString() << "not found, using" << default_file;
            path = user_or_app_path(default_file);
        }
        return path;
    };
    QString style_path = file_or_default("APP_STYLE_FILE", "default_style.qss");
    QFile file(style_path);
    if(!file.open(QFile::ReadOnly | QFile::Text)) {
        qCritical()  << "could not open " << style_path;
        exit(-1);
    }
    QTextStream stream(&file);
    QString style_sheet = stream.readAll();
    set_palette(style_sheet_is_dark(style_sheet));
    qApp->setStyleSheet(style_sheet);

    QString layout_path;

    switch (PprzMain::launch_type) {
    case DEFAULT:
    case NORMAL:
        layout_path = file_or_default("APP_LAYOUT_FILE", "default_layout.xml");
        break;
    case FLIGHTPLAN_EDIT:
        {
            auto st = qApp->styleSheet();
            st.append("MapWidget {qproperty-show_hidden_waypoints: true;}");
            qApp->setStyleSheet(st);
            layout_path = user_or_app_path("fp_editor_layout.xml");
        }
        break;
    case CONFIGURE:
        break;
    case QUIT:
        break;
    }

    if(PprzMain::launch_type == CONFIGURE) {
        auto setedit = new SettingsEditor(true);
        setedit->show();
    } else {
        PprzMain* w = configure(layout_path);
        PprzDispatcher::get()->start();
        w->show();
    }

}

#if defined(Q_OS_UNIX)
namespace {
// SIGTERM (e.g. Stop in the Paparazzi Center), SIGINT (Ctrl+C), SIGHUP (the terminal closed): PprzGCS quits as
// when its window is closed, so the recordings are closed properly. Through a socket: a signal handler may only
// write. A second signal while quitting: at once.
int quit_fds[2] = {-1, -1};
volatile sig_atomic_t quit_signals = 0;

void onQuitSignal(int sig) {
    if(quit_signals++ > 0) {
        std::signal(sig, SIG_DFL);
        std::raise(sig);
        return;
    }
    char c = 1;
    auto r = ::write(quit_fds[1], &c, 1);
    (void)r;
}

void setupQuitSignals(QCoreApplication* app) {
    if(quit_fds[0] < 0) {
        if(::socketpair(AF_UNIX, SOCK_STREAM, 0, quit_fds) != 0) {
            return;
        }
        struct sigaction sa = {};
        sa.sa_handler = onQuitSignal;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESTART;
        for(int sig: {SIGTERM, SIGINT, SIGHUP}) {
            sigaction(sig, &sa, nullptr);
        }
    }
    auto notifier = new QSocketNotifier(quit_fds[0], QSocketNotifier::Read, app);
    QObject::connect(notifier, &QSocketNotifier::activated, app, [=]() {
        char c;
        auto r = ::read(quit_fds[0], &c, 1);
        (void)r;
        QCoreApplication::quit();
    });
}
}
#endif

int main(int argc, char *argv[])
{
    qSetMessagePattern("[%{category}] %{file}:%{line} %{message}");

    int return_code = 0;
    do {
        auto gconfig = GlobalConfig::get();

        QCoreApplication::setApplicationName("pprzgcs");
        QCoreApplication::setApplicationVersion(PPRZGCS_VERSION);

        auto settings_path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/settings.conf";
        gconfig->setValue("SETTINGS_PATH", settings_path);

        PprzApplication a(argc, argv);
#if defined(Q_OS_UNIX)
        setupQuitSignals(&a);
#endif

        QCommandLineParser parser;
        parser.setApplicationDescription("Test helper");
        parser.addHelpOption();
        parser.addVersionOption();
        parser.addOption({{"c", "configure"}, "Configure app settings."});
        parser.addOption({{"s", "silent"}, "Silent mode."});
        parser.addOption({"verbose", "Verbose output (debug messages)."});   // (-v is --version)
        parser.addOption({{"f", "fpedit"}, "edit flight plan", "file"});
        parser.addOption({{"b", "bus"}, "Ivy bus", "bus"});
        parser.addOption({{"g", "swarm-conf", "groups-conf"},
                          "Swarm XML configuration file.", "file"});
        parser.addOption({"speech", "Enable speech"});
        parser.addOption({"show-aircraft", "Show only these aircraft (names or ids, separated by commas): the others "
                                           "are hidden, for this session (shown again from Aircrafts > Show)", "names"});
        // (always accepted: a session that passes it also starts a PprzGCS built without the recorder)
        parser.addOption({"record", "Record from the start the microphones and cameras of the profile (Settings, "
                                    "Recording); --record audio or --record video: only those, for this run"});
        parser.addOption({"profile", "The devices of this profile: microphones, cameras, alert output (Settings, Recording)", "name"});
        // --record takes an optional value (QCommandLineParser has none): --record [audio|video|all]
        QString record_what = "all";
        QStringList args = a.arguments();
        for(int i = 1; i < args.size(); i++) {
            if(args[i].startsWith("--record=")) {
                record_what = args[i].mid(9);
                args[i] = "--record";
            } else if(args[i] == "--record" && i + 1 < args.size() && !args[i + 1].startsWith("-")) {
                // (PprzGCS has no positional argument: a word after --record is its value)
                record_what = args.takeAt(i + 1);
            }
        }
        if(!QStringList({"audio", "video", "all"}).contains(record_what)) {
            std::cerr << "Unknown --record value '" << record_what.toStdString() << "' (audio, video or all)" << std::endl;
            return 1;
        }
        parser.process(args);

        setVerbose(parser.isSet("verbose"));

        setSpeech(parser.isSet("speech"));
        pprzApp()->toolbox()->speaker()->enableSpeech(parser.isSet("speech"));

        if(parser.isSet("fpedit") && PprzMain::launch_type == DEFAULT) {
            PprzMain::launch_type = FLIGHTPLAN_EDIT;
            appConfig()->setValue("FLIGHTPLAN_FILES", parser.values("fpedit"));
        }

        if(parser.isSet("configure") && PprzMain::launch_type == DEFAULT) {
            PprzMain::launch_type = CONFIGURE;
        }

        if(parser.isSet("bus")) {
            appConfig()->setValue("IVY_BUS", parser.value("bus"));
        }

        if(parser.isSet("swarm-conf")) {
            const QString swarmPath = parser.value("swarm-conf").trimmed();
            appConfig()->setValue("SWARM_CONF_PATH",
                                  swarmPath.isEmpty() ? QString()
                                                      : QFileInfo(swarmPath).absoluteFilePath());
        }

        QString config_path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir conf_dir(config_path);
        if(!conf_dir.exists()) {
            conf_dir.mkpath(conf_dir.path());
        }

        gconfig->setValue("USER_DATA_PATH", config_path);


        auto data_path = QString(qgetenv("PPRZGCS_DATA_PATH"));
        if(data_path == "") {
            data_path = QCoreApplication::applicationDirPath() + "/../share/pprzgcs";
            if(!QDir(data_path).exists()) {
                // not installed: run from the build directory with the data of the sources
                data_path = PPRZGCS_SOURCE_DATA_PATH;
            }
        }
        qDebug() << "DATA_PATH: " << data_path;
        gconfig->setValue("APP_DATA_PATH", data_path);

        set_app_settings();

        a.init();

        PprzDispatcher::get()->setSilent(parser.isSet("silent"));
        QStringList show_aircraft;
        for(auto &v: parser.values("show-aircraft")) {
            for(auto &n: v.split(",", Qt::SkipEmptyParts)) {
                show_aircraft.append(n.trimmed());
            }
        }
        AircraftManager::get()->setShowOnly(show_aircraft);
        gconfig->setValue("AUDIO_RECORD_ARG", parser.isSet("record"));
        gconfig->setValue("RECORD_WHAT", record_what);
        gconfig->setValue("PROFILE_ARG", parser.value("profile"));


        launch_main_app();

        if(PprzMain::launch_type == FLIGHTPLAN_EDIT) {
            auto fp_files = appConfig()->value("FLIGHTPLAN_FILES").toStringList();
            for(auto &fp_file: fp_files) {
                qDebug() << "edit flightplan " << fp_file;
                auto name = fp_file.split("/").last();
                AircraftManager::get()->addFPAircraft(name, fp_file);
            }
        }

        return_code = qApp->exec();
        a._shutdown();
        if(return_code != PprzMain::EXIT_CODE_REBOOT) {
            // closed (not a crash, not a restart from the settings): no recording again at the next start
            getAppSettings().setValue("audio/was_recording", false);
        }
    } while(return_code == PprzMain::EXIT_CODE_REBOOT);
    return return_code;
}
