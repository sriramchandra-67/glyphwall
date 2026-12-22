#pragma once
#include <glyphfall/control.hpp>
#include <QObject>
#include <functional>

struct Reply {
    gf::Json data;
    QString error;
    bool absent = false, timeout = false;
};
// One asynchronous v1 exchange. The controller owns the pending callback.
class Bridge final : public QObject {
    gf::Client socket;
    std::function<void(Reply)> callback;
    void finish(Reply response);

  public:
    explicit Bridge(QObject* parent) : QObject(parent) {}
    void send(gf::Args args, std::function<void(Reply)> then);
};
