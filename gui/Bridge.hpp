#pragma once
#include <glyphfall/control.hpp>
#include <QObject>
#include <functional>

struct Reply {
    gf::Json data;
    QString error;
    bool absent = false, timeout = false;
};
// One AF_UNIX SEQPACKET exchange. No blocking connection or shell process.
class Bridge final : public QObject {
    gf::Client socket;
    std::function<void(Reply)> callback;
    void finish(Reply response);

  public:
    explicit Bridge(QObject* parent) : QObject(parent) {}
    void send(gf::Args args, std::function<void(Reply)> then);
};
