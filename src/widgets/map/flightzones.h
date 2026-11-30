#ifndef FLIGHTZONES_H
#define FLIGHTZONES_H

#include <QObject>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QDateTime>
#include <QStringList>
#include <QList>

/**
 * The geographical zones for drones (UAS geozones) of an EUROCAE ED-318 file (GeoJSON): a map layer,
 * colored by type: prohibited (red), authorization required (orange), conditional (yellow).
 * A source of zone_sources.xml: downloaded (addr) to zones/ of the user data, loaded from there.
 * The zones are drawn once, in the scene coordinates of a fixed zoom level, and scaled
 * with the zoom level of the map.
 */
class FlightZones : public QObject
{
    Q_OBJECT
public:
    enum ZoneType {PROHIBITED = 0, REQ_AUTHORIZATION = 1, CONDITIONAL = 2, OTHER = 3};

    explicit FlightZones(QGraphicsScene* scene, int tile_size, QObject *parent = nullptr);

    /// load an ED-318 file (the zones of a file loaded before are removed); false (and error) if not readable
    bool load(QString path, QString* error = nullptr);
    void clear();

    /// the zoom level of the map changed
    void setZoomLevel(int zoom_level);
    void setVisible(bool visible);
    bool isVisible() {return visible;}
    void setOpacity(qreal opacity);
    void setZValue(int z);

    int count() {return zones.size();}
    QString fileName() {return file_name;}
    /// the name in the layers panel (the title of the source, "(expired)" when the file is)
    QString title();
    void setTitle(QString t) {_title = t;}
    QDateTime validTo() {return valid_to;}

    /// the zones at this place (top first), a card each (rich text)
    QStringList describeAt(QPointF scene_pos);

    /// one of the zones drawn
    bool isZoneItem(QGraphicsItem* item) {return item && item->parentItem() == root;}

    static QColor color(ZoneType type);
    static QString typeName(ZoneType type);

private:
    struct Zone {
        ZoneType type;
        QString identifier;
        QString name;
        QString message;
        QString altitudes;
        QString conditions;
        QString schedule;
        QGraphicsPathItem* item;
    };

    QGraphicsScene* scene;
    int tile_size;
    QGraphicsRectItem* root;    // the zones are its children (scale, opacity, visibility)
    QList<Zone> zones;
    bool visible = true;
    QString file_name;
    QString _title;
    QDateTime valid_to;
};

#endif // FLIGHTZONES_H
