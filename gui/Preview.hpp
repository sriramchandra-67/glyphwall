#pragma once
#include <glyphfall/core.hpp>
#include <QObject>
#include <QImage>

// One immutable copy per start. Empty outgoing selects a neutral background.
struct PreviewRequest {
    quint64 id = 0;
    gf::Path root, source, outgoing;
    double oldTime = 0;
    gf::Settings settings, oldSettings;
    gf::Size size;
};
class Preview : public QObject {
    Q_OBJECT
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    explicit Preview(QObject* parent = nullptr);
    ~Preview() override;
    void start(PreviewRequest request);
    void cancel();
  signals:
    void frame(quint64 id, QImage image, double progress, QString note);
    void finished(quint64 id, QString error);
};
