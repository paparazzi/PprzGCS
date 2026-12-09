#ifndef DISPATCHER_H
#define DISPATCHER_H

#include <QObject>
#include <QTimer>
#include <QSet>
#include <memory>
#include "PprzToolbox.h"
#include "PprzApplication.h"
#include <pprzlinkQt/IvyQtLink.h>
#include <pprzlinkQt/Message.h>

class PprzDispatcher : public PprzTool
{
    Q_OBJECT
public:
    /// load the aircraft again (as after a reboot: flight plan, settings, color)
    void reloadAircraft(QString ac_id);
    explicit PprzDispatcher(PprzApplication* app, PprzToolbox* toolbox);
    ~PprzDispatcher();

    static PprzDispatcher* get() {
        return pprzApp()->toolbox()->pprzDispatcher();
    }

    virtual void setToolbox(PprzToolbox* toolbox) override;

    void start();
    void stop();
    void unbindAll();

    void sendMessage(pprzlink::Message);
    pprzlink::MessageDictionary* getDict() {return dict;}

    /// true if the messages file (of the running Paparazzi) has this message
    bool hasMessage(QString msg_name);

    /// bind as below, but only if the message exists: for messages that older Paparazzi versions don't have
    long bindOptional(QString msg_name, QObject* context, pprzlink::messageCallback_t cb, bool hidden_too = false);

    /**
     * @brief bind message to callback. Use it only for messages not handled by default by the application.
     * The messages of the hidden aircraft (AircraftManager::setHidden) are not given, unless hidden_too
     * (for their status, kept up to date).
     * @param msg_name
     * @param cb
     * @return
     */
    long bind(QString msg_name, pprzlink::messageCallback_t cb);

    long bind(QString msg_name, QObject* context, pprzlink::messageCallback_t cb, bool hidden_too = false);

    void unBind(long bid);

    /// connected to the Ivy bus: messages can be sent
    bool isStarted() {return started;}
    /// a string field for Ivy: "" when empty (pprzlinkQt quotes the values with spaces, but sends an
    /// empty one as nothing: the message could not be parsed), without quotes inside
    static QString ivyString(QString s) {
        s.remove('"');
        return s.isEmpty() ? QString("\"\"") : s;
    }

    /// the pprzlink id of this GCS (the sender of its messages)
    QString getId() {return pprzlink_id;}

    bool isSilent() {return silent_mode;}
    void setSilent(bool silent) {
        if(silent != silent_mode) {
            silent_mode = silent;
            emit silentChanged(silent);
        }
    }

    /// messages were received from the server (since the start)
    bool serverSeen() {return server_seen;}

signals:
    /// silent mode: nothing is sent on the bus
    void silentChanged(bool silent);
    /// the server answers (again), or stopped answering (also: none at the start)
    void serverStatusChanged(bool ok);
    void aircraft_die(pprzlink::Message);
    void flight_param(pprzlink::Message);
    void ap_status(pprzlink::Message);
    void nav_status(pprzlink::Message);
    void circle_status(pprzlink::Message);
    void segment_status(pprzlink::Message);
    void engine_status(pprzlink::Message);
    void waypoint_moved(pprzlink::Message);
    void dl_values(pprzlink::Message);
    void telemetry_status(pprzlink::Message);
    void fly_by_wire(pprzlink::Message);
    void svsinfo(pprzlink::Message);


public slots:
    void requestAircrafts();

private:
    void updateSettings(pprzlink::Message msg);
    using sig_ptr_t = decltype(&PprzDispatcher::flight_param);

    void requestConfig(QString ac_id);
    /// ask the aircraft the values of its settings, a few per second: all of them (after a reboot:
    /// the values seen before are no longer valid), or those still unknown (the server did not
    /// have them: the aircraft would report them only slowly)
    void requestSettings(QString ac_id, bool only_unknown);
    QSet<QString> settings_after_reload;    // rebooted: its settings asked once reloaded
    void bindDeftoSignal(QString const &name, sig_ptr_t sig);

    QList<long> _bindIds;

    pprzlink::MessageDictionary* dict;
    pprzlink::IvyQtLink* link;

    QString pprzlink_id;

    bool started;
    bool silent_mode;

    qint64 time_msg_server;
    QTimer server_check_timer;
    bool server_ok = false;
    bool server_seen = false;
    int server_checks = 0;
};




#endif // DISPATCHER_H
