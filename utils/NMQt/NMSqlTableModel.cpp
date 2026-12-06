/******************************************************************************
 * Created by Alexander Herzig
 * Copyright 2015 Landcare Research New Zealand Ltd
 *
 * This file is part of 'LUMASS', which is free software: you can redistribute
 * it and/or modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation, either version 3 of the License,
 * or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 ******************************************************************************/
/*
 * NMSqlTableModel.h
 *
 *  Created on: 20/08/2015
 *      Author: Alexander Herzig
 */

#include "NMSqlTableModel.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlIndex>
#include <QSqlRecord>
#include <QSqlDatabase>
#include <QUuid>
#include <QIcon>


const std::string NMSqlTableModel::ctx = "NMSqlTableModel";

NMSqlTableModel::NMSqlTableModel(QObject *parent, QSqlDatabase db)
    : QSqlTableModel(parent, db), mDatabaseName(""),
      mConnectionName(db.connectionName()),
      mSortColumn(-1), mSortOrder(Qt::AscendingOrder)
{
    models().append(this);
}

NMSqlTableModel::~NMSqlTableModel()
{
    models().removeOne(this);
}

QList<NMSqlTableModel*>&
NMSqlTableModel::models()
{
    static QList<NMSqlTableModel*> lst;
    return lst;
}

int
NMSqlTableModel::countModels(const QString& connectionName)
{
    int cnt = 0;
    foreach(const NMSqlTableModel* m, models())
    {
        if (m->mConnectionName.compare(connectionName) == 0)
        {
            ++cnt;
        }
    }
    return cnt;
}

void
NMSqlTableModel::reloadModels(const QString& connectionName,
                              const NMSqlTableModel* except)
{
    // views may re-open the connection in response to a reload
    static bool bReloading = false;
    if (bReloading)
    {
        return;
    }
    bReloading = true;

    const QList<NMSqlTableModel*> lst = models();
    foreach(NMSqlTableModel* m, lst)
    {
        if (    m != except
            &&  models().contains(m)
            &&  m->mConnectionName.compare(connectionName) == 0
           )
        {
            m->reload();
        }
    }
    bReloading = false;
}

void
NMSqlTableModel::setSort(int column, Qt::SortOrder order)
{
    mSortColumn = column;
    mSortOrder = order;
    QSqlTableModel::setSort(column, order);
}

void
NMSqlTableModel::reload()
{
    const QString table = this->tableName();
    if (table.isEmpty() || this->isDirty())
    {
        return;
    }

    // only re-initialise the model if the table structure has changed,
    // otherwise views would forget about their hidden columns
    const QSqlRecord cur = this->record();
    const QSqlRecord now = this->database().record(table);
    if (now.isEmpty())
    {
        return;
    }

    bool bSame = cur.count() == now.count();
    for (int c=0; c < now.count() && bSame; ++c)
    {
        bSame = cur.fieldName(c).compare(now.fieldName(c)) == 0;
    }

    emit aboutToReload();
    if (!bSame)
    {
        const QString flt = this->filter();
        const QString sortName = mSortColumn >= 0 ? cur.fieldName(mSortColumn) : QString();
        const int sortCol = sortName.isEmpty() ? -1 : now.indexOf(sortName);
        this->setTable(table);
        this->setSort(sortCol, mSortOrder);
        this->setFilter(flt);
    }
    if (!this->select() && !this->filter().isEmpty())
    {
        // filter may refer to a column that's gone
        this->setFilter(QString());
        this->select();
    }
    emit reloaded();
}

bool
NMSqlTableModel::select()
{
    QString selSTmt = this->selectStatement();
    return QSqlTableModel::select();
}

QVariant
NMSqlTableModel::data(const QModelIndex &idx, int role) const
{
    QVariant var = QSqlTableModel::data(idx, role);
    QVariant value = QSqlTableModel::data(idx, Qt::DisplayRole);
    QString colname = QSqlTableModel::headerData(idx.column(), Qt::Horizontal).toString();

    if (idx.isValid())
    {
        switch(role)
        {
        case Qt::TextAlignmentRole:
            {
                switch(value.type())
                {
                case QVariant::Double:
                case QVariant::Int:
                case QVariant::UInt:
                case QVariant::LongLong:
                case QVariant::ULongLong:
                    return QVariant(Qt::AlignRight | Qt::AlignVCenter);
                    break;
                default:
                        return QVariant(Qt::AlignLeft | Qt::AlignVCenter);
                        break;
                }
            }
            break;

        case Qt::DecorationRole:
            {
                if (     value.type() == QVariant::ByteArray
                    &&   colname.compare("Geometry", Qt::CaseInsensitive) == 0
                   )
                {
                    QIcon icn = QIcon(":vector_layer.png");
                    QVariant retVar = QVariant::fromValue(icn);
                    return retVar;
                }
                else
                {
                    return QVariant();
                }

            }
            break;

        case Qt::DisplayRole:
            {
                if (     value.type() == QVariant::ByteArray
                    &&   colname.compare("Geometry", Qt::CaseInsensitive) != 0
                   )
                {
                    return QVariant("BLOB");
                }

            }
            break;

        default:
            break;
        }
    }

    return var;
}

QString
NMSqlTableModel::getNMPrimaryKey()
{
    QString primaryKey = "";

    QSqlIndex pk = this->primaryKey();
    if (!pk.isEmpty() && !pk.fieldName(0).isEmpty())
    {
        primaryKey = pk.fieldName(0);
    }
    else
    {
        primaryKey = this->headerData(0, Qt::Horizontal, Qt::DisplayRole).toString();
    }

    return primaryKey;
}
