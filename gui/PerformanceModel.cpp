#include "PerformanceModel.hpp"
#include <glyphfall/control.hpp>
#include <glyphfall/policy.hpp>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

namespace {
QByteArray readPreferences(const QString& name) {
    if (!QFileInfo::exists(name))
        return {};
    QFile file(name);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024)
        throw std::runtime_error("Cannot read performance.json (1 MiB limit).");
    auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError || bytes.isEmpty())
        throw std::runtime_error("Empty or unreadable performance.json.");
    return bytes;
}
QVariantMap asMap(const gf::Json& data) {
    return QJsonDocument::fromJson(QByteArray::fromStdString(data.dump())).toVariant().toMap();
}
} // namespace

PerformanceModel::PerformanceModel() : settings(asMap(gf::policyDefaults())) {
    reload();
}
void PerformanceModel::reload() {
    try {
        filename = QString::fromStdWString(
            (gf::xdgPath(false).parent_path() / "performance.json").wstring());
        auto bytes = readPreferences(filename);
        auto config = gf::policyDefaults();
        if (!bytes.isEmpty())
            config.update(gf::Json::parse(bytes.toStdString()));
        gf::parsePolicy(config);
        settings = asMap(config);
        baseline = bytes;
        problem.clear();
    } catch (const std::exception& ex) {
        problem = QString::fromUtf8(ex.what());
    }
    emit changed();
}
void PerformanceModel::save(const QString& key, const QVariant& value) {
    try {
        auto next = settings;
        next[key] = value;
        auto bytes = QJsonDocument::fromVariant(next).toJson();
        gf::parsePolicy(gf::Json::parse(bytes.toStdString()));
        if (filename.isEmpty() || bytes.size() > 1024 * 1024 ||
            !QDir().mkpath(QFileInfo(filename).absolutePath()))
            throw std::runtime_error("Cannot save performance.json (1 MiB limit).");
        if (readPreferences(filename) != baseline)
            throw std::runtime_error("Performance settings changed. Reload before editing.");
        QSaveFile file(filename);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
            throw std::runtime_error(file.errorString().toStdString());
        baseline = bytes;
        settings = next;
        problem.clear();
    } catch (const std::exception& ex) {
        problem = QString::fromUtf8(ex.what());
    }
    emit changed();
}
void PerformanceModel::setValue(const QString& key, int value) {
    save(key, value);
}
void PerformanceModel::choose(const QUrl& url, int index) {
    const QFileInfo file(url.toLocalFile());
    if (!url.isLocalFile() || !file.isFile() || file.suffix().compare("exe", Qt::CaseInsensitive)) {
        problem = "Select an executable (.exe).";
        emit changed();
        return;
    }
    const auto path = file.canonicalFilePath();
    if (index >= 0) {
        edit(index, "path", path);
        return;
    }
    auto rules = settings.value("rules").toList();
    rules.append(QVariantMap{{"path", path}, {"when", 3}, {"action", 1},
                             {"enabled", true}, {"filenameOnly", false}});
    save("rules", rules);
}
void PerformanceModel::edit(int index, const QString& key, const QVariant& value) {
    auto rules = settings.value("rules").toList();
    if (index < 0 || index >= rules.size())
        return;
    auto rule = rules.at(index).toMap();
    rule[key] = value;
    rules[index] = rule;
    save("rules", rules);
}
void PerformanceModel::moveUp(int index) {
    auto rules = settings.value("rules").toList();
    if (index > 0 && index < rules.size()) {
        rules.move(index, index - 1);
        save("rules", rules);
    }
}
void PerformanceModel::remove(int index) {
    auto rules = settings.value("rules").toList();
    if (index >= 0 && index < rules.size()) {
        rules.removeAt(index);
        save("rules", rules);
    }
}
