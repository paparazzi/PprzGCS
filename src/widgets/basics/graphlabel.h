#ifndef GRAPHLABEL_H
#define GRAPHLABEL_H

#include <QWidget>
#include <QElapsedTimer>

class GraphLabel : public QWidget
{
    Q_OBJECT
public:
    explicit GraphLabel(QWidget *parent = nullptr);
    explicit GraphLabel(double min, double max, QWidget *parent = nullptr);

    void pushData(double value);
    void setDualText(bool d) {dual_text = d;}
    void setSecondayText(QString t) {secondary_text = t;}
    void setPrecision(int p) {precision = p;}
    void setUnit(QString u) {unit = u;}

    void setIndicator(bool i) {indicator = i;}
    void setIndicatorAngle(double angle) {indicator_angle = angle;}


    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;
    //void enterEvent(QEvent*) override;

signals:

public slots:

private:
    QBrush brushTop, brushBottom;
    double timespan;  // total time the graph represent (in seconds)
    double min, max;

    QElapsedTimer clock;  // monotonic: QTime wraps at midnight
    QList<std::tuple<qint64, double>> data;  // (clock ms, value)
    QString unit;

    int precision = 2;

    bool dual_text = false;
    QString secondary_text;

    bool indicator = false;
    double indicator_angle = 0.0;
};

#endif // GRAPHLABEL_H
