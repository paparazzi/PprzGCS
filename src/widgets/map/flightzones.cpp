#include "flightzones.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QPainterPath>
#include <QPen>
#include <QtMath>
#include <algorithm>
#include "maputils.h"
#include "point2dlatlon.h"

namespace {

// the zones are drawn in the scene coordinates of this zoom level, and scaled
constexpr int REF_ZOOM = 18;
constexpr double EARTH_RADIUS = 6378137.0;

/// the text in English if there is one, else the first one ([{"text": ..., "lang": ...}])
QString localText(const QJsonValue& v) {
    auto texts = v.toArray();
    QString first;
    for(const auto& t: texts) {
        auto o = t.toObject();
        if(o["lang"].toString().startsWith("en")) {
            return o["text"].toString();
        }
        if(first.isEmpty()) {
            first = o["text"].toString();
        }
    }
    return first;
}

QString altitudeText(const QJsonObject& layer) {
    if(layer.isEmpty()) {
        return QString();
    }
    QString uom = layer["uom"].toString("m");
    auto alt = [&](QString value, QString ref) -> QString {
        if(!layer.contains(value) || layer[value].isNull()) {
            return QString();
        }
        double v = layer[value].toDouble();
        if(v == 0 && layer[ref].toString() != "AMSL") {
            return "GND";
        }
        return QString("%1 %2 %3").arg(v, 0, 'f', 0).arg(uom, layer[ref].toString());
    };
    QString lower = alt("lower", "lowerReference");
    QString upper = alt("upper", "upperReference");
    if(lower.isEmpty()) {
        lower = "GND";
    }
    if(upper.isEmpty()) {
        upper = "UNL";
    }
    QString text = lower + " – " + upper;
    if(uom == "ft") {     // (and in meters)
        auto m = [&](QString value) {return QString::number(qRound(layer[value].toDouble() * 0.3048));};
        text += QString("  (%1–%2 m)").arg(m("lower"), layer.contains("upper") ? m("upper") : "UNL");
    }
    return text;
}

/// "MON 06:00–23:00, FRI 06:00–16:00" (times in UTC)
QString scheduleText(const QJsonArray& schedule) {
    QStringList parts;
    for(const auto& s: schedule) {
        auto o = s.toObject();
        QStringList days;
        for(const auto& d: o["day"].toArray()) {
            days.append(d.toString());
        }
        parts.append(QString("%1 %2–%3").arg(days.join("/"),
                                             o["startTime"].toString().left(5),
                                             o["endTime"].toString().left(5)));
    }
    return parts.join(", ");
}

QPolygonF ring(const QJsonArray& coords) {
    QPolygonF poly;
    poly.reserve(coords.size());
    for(const auto& c: coords) {
        auto p = c.toArray();
        if(p.size() >= 2) {
            poly.append(scenePoint(Point2DLatLon(p[1].toDouble(), p[0].toDouble()), REF_ZOOM, 256));
        }
    }
    return poly;
}

/// a circle of radius meters around (lat, lon), as a polygon (small circles: flat earth)
QPolygonF circle(double lat, double lon, double radius) {
    QPolygonF poly;
    const int n = 72;
    for(int i = 0; i <= n; i++) {
        double a = 2 * M_PI * i / n;
        double dlat = qRadiansToDegrees(radius * cos(a) / EARTH_RADIUS);
        double dlon = qRadiansToDegrees(radius * sin(a) / (EARTH_RADIUS * cos(qDegreesToRadians(lat))));
        poly.append(scenePoint(Point2DLatLon(lat + dlat, lon + dlon), REF_ZOOM, 256));
    }
    return poly;
}

QPainterPath geometryPath(const QJsonObject& geo) {
    QPainterPath path;
    path.setFillRule(Qt::OddEvenFill);     // the holes of the polygons
    QString type = geo["type"].toString();
    auto coords = geo["coordinates"].toArray();
    if(type == "Polygon") {
        for(const auto& r: coords) {
            path.addPolygon(ring(r.toArray()));
            path.closeSubpath();
        }
    } else if(type == "MultiPolygon") {
        for(const auto& poly: coords) {
            for(const auto& r: poly.toArray()) {
                path.addPolygon(ring(r.toArray()));
                path.closeSubpath();
            }
        }
    } else if(type == "Point" && coords.size() >= 2) {
        auto extent = geo["extent"].toObject();
        double radius = extent["radius"].toDouble();
        if(extent["subType"].toString() == "Circle" && radius > 0) {
            path.addPolygon(circle(coords[1].toDouble(), coords[0].toDouble(), radius));
            path.closeSubpath();
        }
    }
    return path;
}

}

FlightZones::FlightZones(QGraphicsScene* scene, int tile_size, QObject *parent) : QObject(parent),
    scene(scene), tile_size(tile_size)
{
    root = new QGraphicsRectItem();
    root->setFlag(QGraphicsItem::ItemHasNoContents);
    root->setAcceptedMouseButtons(Qt::NoButton);
    root->setVisible(false);
    scene->addItem(root);
}

QColor FlightZones::color(ZoneType type) {
    switch (type) {
    case PROHIBITED: return QColor(229, 57, 53);
    case REQ_AUTHORIZATION: return QColor(251, 140, 0);
    case CONDITIONAL: return QColor(253, 216, 53);
    default: return QColor(120, 144, 156);
    }
}

QString FlightZones::typeName(ZoneType type) {
    switch (type) {
    case PROHIBITED: return "Prohibited";
    case REQ_AUTHORIZATION: return "Authorization required";
    case CONDITIONAL: return "Conditional";
    default: return "Other";
    }
}

void FlightZones::clear() {
    for(auto& z: zones) {
        delete z.item;
    }
    zones.clear();
    file_name.clear();
    valid_to = QDateTime();
}

bool FlightZones::load(QString path, QString* error) {
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) {
        if(error) *error = file.errorString();
        return false;
    }
    QJsonParseError perr;
    auto doc = QJsonDocument::fromJson(file.readAll(), &perr);
    if(doc.isNull()) {
        if(error) *error = perr.errorString();
        return false;
    }
    auto top = doc.object();
    if(top["type"].toString() != "FeatureCollection" || !top["features"].isArray()) {
        if(error) *error = "not a GeoJSON FeatureCollection (ED-318)";
        return false;
    }

    clear();
    file_name = QFileInfo(path).fileName();
    auto metadata = top["metadata"].toObject();
    valid_to = QDateTime::fromString(metadata["validTo"].toString(), Qt::ISODateWithMs);

    auto now = QDateTime::currentDateTimeUtc();
    struct Built { Zone zone; QPainterPath path; double area; bool limited; };
    QList<Built> built;
    for(const auto& f: top["features"].toArray()) {
        auto feature = f.toObject();
        auto props = feature["properties"].toObject();
        auto geo = feature["geometry"].toObject();
        QPainterPath path = geometryPath(geo);
        if(path.isEmpty()) {
            continue;
        }

        Zone z;
        QString type = props["type"].toString();
        z.type = type == "PROHIBITED" ? PROHIBITED :
                 type == "REQ_AUTHORIZATION" ? REQ_AUTHORIZATION :
                 type == "CONDITIONAL" ? CONDITIONAL : OTHER;
        z.identifier = props["identifier"].toString();
        z.name = localText(props["name"]);
        z.message = localText(props["message"]);
        z.altitudes = altitudeText(geo["layer"].toObject());
        z.conditions = props["restrictionConditions"].toString();

        // when the zone applies: none in force now is not shown; a schedule is told (dashed outline)
        bool limited = false;
        auto applicability = props["limitedApplicability"].toArray();
        if(!applicability.isEmpty()) {
            bool in_force = false;
            QStringList when;
            for(const auto& a: applicability) {
                auto o = a.toObject();
                auto start = QDateTime::fromString(o["startDateTime"].toString(), Qt::ISODateWithMs);
                auto end = QDateTime::fromString(o["endDateTime"].toString(), Qt::ISODateWithMs);
                if(end.isValid() && end < now) {
                    continue;
                }
                in_force = true;
                QString w;
                if(start.isValid() && start > now) {
                    w = "from " + start.toString("yyyy-MM-dd");
                    limited = true;
                }
                auto schedule = o["schedule"].toArray();
                if(!schedule.isEmpty()) {
                    w += (w.isEmpty() ? "" : ", ") + scheduleText(schedule) + " UTC";
                    limited = true;
                }
                if(!w.isEmpty()) {
                    when.append(w);
                }
            }
            if(!in_force) {
                continue;
            }
            z.schedule = when.join("; ");
        }

        auto r = path.boundingRect();
        built.append({z, path, r.width() * r.height(), limited});
    }

    // the larger zones below the smaller ones (a small zone in a large one is seen, and told first)
    std::sort(built.begin(), built.end(), [](const Built& a, const Built& b) {return a.area > b.area;});
    int i = 0;
    for(auto& b: built) {
        auto item = new QGraphicsPathItem(b.path, root);
        item->setAcceptedMouseButtons(Qt::NoButton);
        QColor c = color(b.zone.type);
        QPen pen(c, b.zone.type == PROHIBITED ? 2 : 1.5, b.limited ? Qt::DashLine : Qt::SolidLine);
        pen.setCosmetic(true);      // the same width at any zoom
        item->setPen(pen);
        QColor fill = c;
        fill.setAlpha(b.zone.type == PROHIBITED ? 80 : 50);
        item->setBrush(fill);
        // the prohibited zones above the others, then the smaller ones
        item->setZValue((b.zone.type == PROHIBITED ? 100000 : 0) + i++);
        item->setData(0, zones.size());
        b.zone.item = item;
        zones.append(b.zone);
    }
    return true;
}

void FlightZones::setZoomLevel(int zoom_level) {
    root->setScale(pow(2, zoom_level - REF_ZOOM) * tile_size / 256.);
}

void FlightZones::setVisible(bool v) {
    visible = v;
    root->setVisible(v);
}

void FlightZones::setOpacity(qreal opacity) {
    root->setOpacity(opacity);
}

void FlightZones::setZValue(int z) {
    root->setZValue(z);
}

QString FlightZones::title() {
    if(valid_to.isValid() && valid_to < QDateTime::currentDateTimeUtc()) {
        return _title + " (expired)";
    }
    return _title;
}

QStringList FlightZones::describeAt(QPointF scene_pos) {
    QStringList cards;
    if(!visible || zones.isEmpty()) {
        return cards;
    }
    for(auto item: scene->items(scene_pos)) {
        if(item->parentItem() != root) {
            continue;
        }
        const Zone& z = zones[item->data(0).toInt()];
        QColor c = color(z.type);
        // a card: its type (a badge of its color), the name, altitudes, when, message
        QString body = QString(
            "<span style='background-color:%1; color:#1a1a1a; font-weight:600; font-size:small'>&nbsp;%2&nbsp;</span>"
            "&nbsp; <span style='color:#888; font-size:small'>%3</span>"
            "<br><b>%4</b>")
            .arg(c.name(), typeName(z.type).toUpper().toHtmlEscaped(), z.identifier.toHtmlEscaped(),
                 z.name.toHtmlEscaped());
        if(!z.altitudes.isEmpty()) {
            body += "<br>&#8597; " + z.altitudes.toHtmlEscaped();
        }
        if(!z.schedule.isEmpty()) {
            body += "<br>&#9719; Only " + z.schedule.toHtmlEscaped();
        }
        if(!z.message.isEmpty()) {
            body += "<br><span style='font-size:small'><i>" + z.message.toHtmlEscaped() + "</i></span>";
        }
        cards.append(body);
    }
    return cards;
}
