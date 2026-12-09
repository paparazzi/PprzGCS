#include "pprzmain.h"
#include <QApplication>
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

void launch_main_app() {
    auto settings = getAppSettings();
    // a style or layout file that is not found (deleted, renamed, ...): start with the default one
    auto file_or_default = [&](QString key, QString default_file) {
        QString path = user_or_app_path(settings.value(key, default_file).toString());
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
    qApp->setStyleSheet(stream.readAll());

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

        setVerbose(parser.isSet("v"));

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
