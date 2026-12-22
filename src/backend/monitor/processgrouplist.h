#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QVariantMap>
#include <QVector>

// The grouped process list as a flat model: every group is one row, followed
// by the rows of its processes while it is expanded. Rows keep their identity
// across refreshes, so a view keeps its position, focus and delegates.
class ProcessGroupList : public QAbstractListModel {
  Q_OBJECT

public:
  enum Role {
    RowRole = Qt::UserRole, // QVariantMap of the group or process
    IsGroupRole,
    SectionRole,
  };

  struct Row {
    QString id;
    QString section;
    bool group = false;
    QVariantMap data;
  };

  int rowCount(const QModelIndex &parent = {}) const override;
  QVariant data(const QModelIndex &index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;
  void updateRows(const QVector<Row> &rows);
  // The row of the group that a row belongs to.
  Q_INVOKABLE int groupRow(int row) const;

private:
  QVector<Row> m_rows;
};
