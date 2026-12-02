#ifndef MAP_NOTIFICATIONS_H
#define MAP_NOTIFICATIONS_H

#include <QtWidgets>
#include <functional>

/**
 * Notifications at the top of the map: chat messages (gone after a few seconds) and warnings
 * or alarms such as a low battery or a lost link (until fixed or dismissed). At most three rows;
 * alarms first; repeated messages of one sender update one row with a counter; the rest is
 * counted in a button that opens the chat.
 */
class MapNotifications : public QWidget
{
    Q_OBJECT
public:
    enum Level {INFO = 0, WARNING = 1, ALARM = 2};

    explicit MapNotifications(QWidget *parent = nullptr);

    /// A message (key: the sender, to merge repeats). A warning or alarm one (see messageLevel)
    /// stays until it is dismissed; the next ones of that sender and level are counted on its row.
    void message(QString sender, QString text, Level level = INFO);
    /// The level of a message of an aircraft by its prefix ("Warning:", "Error:" or "Alarm:",
    /// any case), and its text without that prefix
    static Level messageLevel(QString* text);
    /// A warning or alarm that stays until cleared (key: e.g. "bat:5"); level INFO clears it.
    /// Not shown when its kind (the key before ':') is switched off in the settings.
    void setState(QString key, QString sender, QString text, Level level);

    void reposition();
    /// The kinds of notifications: their setting (notify/<kind>), their name, on by default
    /// detail: when it shows (a line in the settings); levels: how it shows (Info, Warning, Alarm)
    struct Kind { QString key; QString group; QString name; QString detail; QStringList levels; bool on; };
    static QList<Kind> kinds();
    static bool enabled(QString kind);
    /// Keep clear of this panel over the map (moves when it is shown, hidden or resized)
    void avoid(QWidget* panel);

signals:
    void openChat();
    void senderClicked(QString sender);

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;

private:
    struct Item {
        QString key;
        QString sender;
        QString text;
        Level level;
        int count = 1;
        QTime time;
        QDateTime expires;      // invalid for states
        bool dismissed = false;
        Level dismissed_level = INFO;
        bool hovered = false;
    };

    void rebuild();
    void announce(QString key, QString sender, QString text, Level level);
    QHash<QString, qint64> announced;   // key:level -> when it was put in the chat
    static void playSound(bool alarm);
    QTimer* alarm_timer;        // an alarm beeps again until it clears or is dismissed
    QWidget* makeRow(const Item& item);
    void expire();
    static QString senderName(QString sender, QColor* color);

    QList<Item> items;          // newest last
    QVBoxLayout* layout;
    QPushButton* more_button;
    QTimer* timer;
    QList<QDateTime> recent;    // arrival times of recent messages (busy: shorter time)
    int hidden_messages = 0;
};

#endif // MAP_NOTIFICATIONS_H
