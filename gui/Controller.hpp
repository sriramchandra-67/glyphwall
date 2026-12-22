#pragma once
#include <QObject>
#include <QVariantMap>
#include <memory>

class QQmlEngine;
class Controller final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString source READ source NOTIFY changed)
    Q_PROPERTY(QString sourceName READ sourceName NOTIFY changed)
    Q_PROPERTY(QString performanceReason READ performanceReason NOTIFY changed)
    Q_PROPERTY(QString liveStatus READ liveStatus NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString frameUrl READ frameUrl NOTIFY changed)
    Q_PROPERTY(QString note READ note NOTIFY changed)
    Q_PROPERTY(QString reference READ reference NOTIFY changed)
    Q_PROPERTY(int intervalMinutes READ intervalMinutes NOTIFY changed)
    Q_PROPERTY(int playlistCount READ playlistCount NOTIFY changed)
    Q_PROPERTY(QString activePath READ activePath NOTIFY changed)
    Q_PROPERTY(QString activeName READ activeName NOTIFY changed)
    Q_PROPERTY(QString target READ target NOTIFY changed)
    Q_PROPERTY(QStringList outputs READ outputs NOTIFY changed)
    Q_PROPERTY(int autoCols READ autoCols NOTIFY changed)
    Q_PROPERTY(bool online READ online NOTIFY changed)
    Q_PROPERTY(bool paused READ paused NOTIFY changed)
    Q_PROPERTY(bool rendering READ rendering NOTIFY changed)
    Q_PROPERTY(bool stale READ stale NOTIFY changed)
    Q_PROPERTY(bool canApply READ canApply NOTIFY changed)
    Q_PROPERTY(bool canReplay READ canReplay NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool error READ error NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY changed)
  public:
    explicit Controller(QObject* parent = nullptr);
    ~Controller() override;
    void install(QQmlEngine*);
    QString source() const;
    QString sourceName() const;
    QString performanceReason() const;
    QString liveStatus() const;
    QString message() const;
    QString frameUrl() const;
    QString note() const;
    QString reference() const;
    int intervalMinutes() const;
    int playlistCount() const;
    QString activePath() const;
    QString activeName() const;
    QString target() const;
    QStringList outputs() const;
    int autoCols() const;
    bool online() const;
    bool paused() const;
    bool rendering() const;
    bool stale() const;
    bool canApply() const;
    bool canReplay() const;
    bool busy() const;
    bool error() const;
    double progress() const;
    QVariantMap settings() const;
    Q_INVOKABLE void choose(QString path);
    Q_INVOKABLE void edit(QString key, QVariant value);
    Q_INVOKABLE void setTarget(QString name);
    Q_INVOKABLE void saveDefaults();
    Q_INVOKABLE void preview();
    Q_INVOKABLE void replay();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void apply(bool fromFolder = true);
    Q_INVOKABLE void setIntervalMinutes(int minutes);
    Q_INVOKABLE void playback(QString command);
    Q_INVOKABLE void playlist(QString path);
    Q_INVOKABLE void refresh();
  signals:
    void statusReceived(QString playlist, QString file);
    void followPlayback(QString file);
    void changed();

  private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
