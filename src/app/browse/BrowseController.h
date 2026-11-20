#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class BrowseController final : public QObject {
    Q_OBJECT

  public:
    explicit BrowseController(QObject* parent = nullptr);

    Q_INVOKABLE QString homePath() const;
    Q_INVOKABLE QVariantList entries(const QString& path) const;
    Q_INVOKABLE QString parentPath(const QString& path) const;
    Q_INVOKABLE bool isDirectory(const QString& path) const;
    Q_INVOKABLE QVariantMap readTextFile(const QString& path) const;
};
