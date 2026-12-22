#pragma once
#include <QObject>
#include <QUrl>
#include <QVariantMap>

class PerformanceModel final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap values READ values NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

  public:
    PerformanceModel();
    QVariantMap values() const { return settings; }
    QString error() const { return problem; }
    Q_INVOKABLE void setValue(const QString& key, int value);
    Q_INVOKABLE void choose(const QUrl& file, int index);
    Q_INVOKABLE void edit(int index, const QString& key, const QVariant& value);
    Q_INVOKABLE void moveUp(int index);
    Q_INVOKABLE void remove(int index);
    Q_INVOKABLE void reload();
  signals:
    void changed();

  private:
    void save(const QString& key, const QVariant& value);
    QVariantMap settings;
    QString filename, problem;
    QByteArray baseline;
};
