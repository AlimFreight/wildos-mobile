// The people starred in Contacts, for the home screen's Favourites widget:
// asked of wild-pim (org.wildos.Pim) at start and again whenever a contact
// changes. Only names and initials are read, never numbers.
#pragma once

#include <QObject>
#include <QVariantList>

class Favourites : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList people READ people NOTIFY peopleChanged)
public:
    explicit Favourites(QObject *parent = nullptr);

    QVariantList people() const { return m_people; }

signals:
    void peopleChanged();

private slots:
    void refresh();

private:
    QVariantList m_people;
};
