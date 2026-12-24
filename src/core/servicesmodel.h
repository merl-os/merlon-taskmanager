#pragma once

#include "services.h"
#include "tablemodel.h"

/** The table of the "Services" page. */
class ServicesModel : public TableModel
{
    Q_OBJECT
public:
    enum Column {
        Name,
        Pid,
        Description,
        Status,
        Group,
    };
    Q_ENUM(Column)
    enum Role {
        KeyRole = Qt::UserRole + 1,
        ServiceRole,
        NameRole,
        PidRole,
        DescriptionRole,
        StatusRole,
        GroupRole,
    };

    using TableModel::TableModel;

    void setServices(const QList<Service> &services);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /** key, name, pid, file, canStart, canStop, critical */
    QVariantMap selection() const override;

protected:
    void rebuild() override;
    QString keyAt(int row) const override;

private:
    struct Row {
        QString key;
        Service service;
        QString name;
        qint64 pid = 0;
    };
    bool isLess(const Row &a, const Row &b) const;
    static QString status(Service::State state);
    static QString group(const Service &service);
    /** Without it, the session ends or the computer stops answering. */
    static bool isCritical(const Service &service);

    QList<Service> m_services;
    QList<Row> m_rows;
};
