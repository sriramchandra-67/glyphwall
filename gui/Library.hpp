#pragma once

#include <QAbstractListModel>
#include <QUrl>
#include <memory>

class QQmlEngine;

// A source browser only. Selection is a candidate edit, never a playlist command.
class Library final : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    Q_PROPERTY(QString notice READ notice NOTIFY changed)
    Q_PROPERTY(bool scanning READ scanning NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int directoryCount READ directoryCount NOTIFY changed)
    Q_PROPERTY(int current READ current NOTIFY changed)

  public:
    enum class Mode { Sources, Browser };
    explicit Library(QObject* parent = nullptr, Mode mode = Mode::Sources);
    ~Library() override;
    void install(QQmlEngine* engine);
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    QString folder() const;
    QString notice() const;
    bool scanning() const;
    int count() const { return rowCount(); }
    int current() const;
    int directoryCount() const;

    Q_INVOKABLE void openFile(QUrl file);
    Q_INVOKABLE void openFolder(QUrl directory, QString preferredFile = {});
    Q_INVOKABLE void browse(QString path);
    Q_INVOKABLE void filter(QString text);
    Q_INVOKABLE void dismiss();
    Q_INVOKABLE void useFolder();
    Q_INVOKABLE void select(int row);
    void follow(const QString& file);
    Q_INVOKABLE void step(int direction);
    Q_INVOKABLE void viewport(int first, int last);

  signals:
    void changed();
    void cleared();
    void selected(QString absolutePath);
    void folderSelection(QString directory, QString selected);
    void folderChosen(QUrl directory, QString preferredFile);

  private:
    void reset();
    void applyFilter();
    void startScan();
    void nextThumbnail();
    struct Impl;
    std::unique_ptr<Impl> p;
};
