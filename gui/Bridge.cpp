#include "Bridge.hpp"
#include <QTimer>
#include <QSocketNotifier>
#include <sys/socket.h>

void Bridge::finish(Reply response) {
    if (!callback)
        return;
    auto done = std::move(callback);
    callback = nullptr;
    socket.reset();
    deleteLater();
    done(std::move(response));
}
void Bridge::send(gf::Args args, std::function<void(Reply)> then) {
    callback = std::move(then);
    // Defer even immediate failures so that status never re-enters the UI.
    QTimer::singleShot(0, this, [this, args = std::move(args)] {
        try {
            socket = gf::openControl(true);
            auto bytes = gf::Json{{"version", 1}, {"args", args}}.dump();
            if (bytes.size() > 65536 ||
                ::send(socket->fd, bytes.data(), bytes.size(), MSG_NOSIGNAL) != ssize_t(bytes.size()))
                throw std::runtime_error("Cannot send Glyphfall control packet.");
            auto* notifier = new QSocketNotifier(socket->fd, QSocketNotifier::Read, this);
            connect(notifier, &QSocketNotifier::activated, this, [this, notifier] {
                notifier->setEnabled(false);
                if (!socket)
                    return;
                Reply r;
                try {
                    r.data = gf::readReply(socket->fd);
                    if (!r.data.is_object())
                        throw std::runtime_error("Malformed daemon reply.");
                    r.error = QString::fromStdString(r.data.value("error", std::string{}));
                } catch (const std::exception& e) {
                    r.error = QString::fromUtf8(e.what());
                }
                finish(std::move(r));
            });
            QTimer::singleShot(args[0] == "status" ? 1500 : 8000, this, [this, notifier] {
                notifier->setEnabled(false);
                finish({{}, "Daemon timed out.", false, true});
            });
        } catch (const std::system_error& e) {
            finish({{}, QString::fromUtf8(e.what()), !socket && e.code().value() == ENOENT});
        } catch (const std::exception& e) {
            finish({{}, QString::fromUtf8(e.what())});
        }
    });
}
