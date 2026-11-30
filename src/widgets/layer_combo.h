#ifndef LAYER_COMBO_H
#define LAYER_COMBO_H

#include <QWidget>
#include <QtWidgets>
#include "maplayercontrol.h"

class LayerCombo : public QWidget
{
    Q_OBJECT
public:
    explicit LayerCombo(QWidget *parent = nullptr);

    void addLayerControl(MapLayerControl* mlc);
    /// above the layers (e.g. the map brightness)
    void addTopWidget(QWidget* w) {w->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed); content_layout->insertWidget(0, w);}
    /// (no thumbnail: the one of pictures/map_thumbnails/<name>.png)
    void makeLayerControl(QString name, bool initialState, int z, QString title = QString(), QPixmap thumbnail = QPixmap());
    bool eventFilter(QObject *object, QEvent *event);

    void setPopo(QPoint p) {_pos = p;}

signals:
    void showLayer(QString name, bool state, int zValue, qreal opacity);
    void layerOpacityChanged(QString name, qreal opacity);
    void zValueChanged(QString name, int z);

public slots:

protected:
    virtual void mouseMoveEvent(QMouseEvent* e);
    virtual void mousePressEvent(QMouseEvent* e);
    virtual void mouseReleaseEvent(QMouseEvent* e);

private:


    QScrollArea* scroll;
    QWidget* scroll_content;
    QVBoxLayout* content_layout;
    QVBoxLayout* main_layout;

    QPoint _pos;

    QList<MapLayerControl*> map_layer_controls;

    MapLayerControl* moved_layer_control;
    QPoint press_pos;
    QLabel* moved_thumbnail;
};

#endif // LAYER_COMBO_H
