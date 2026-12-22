#include "processgrouplist.h"

#include <QSet>

int ProcessGroupList::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant ProcessGroupList::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid))
    return {};
  const Row &row = m_rows.at(index.row());
  switch (role) {
  case RowRole:
    return row.data;
  case IsGroupRole:
    return row.group;
  case SectionRole:
    return row.section;
  default:
    return {};
  }
}

QHash<int, QByteArray> ProcessGroupList::roleNames() const {
  return {
      {RowRole, "rowData"}, {IsGroupRole, "isGroup"}, {SectionRole, "section"}};
}

void ProcessGroupList::updateRows(const QVector<Row> &rows) {
  QSet<QString> retained;
  retained.reserve(rows.size());
  for (const Row &row : rows)
    retained.insert(row.id);
  for (int last = int(m_rows.size()) - 1; last >= 0; --last) {
    if (retained.contains(m_rows.at(last).id))
      continue;
    // Remove neighbours together: collapsing a group is one change.
    int first = last;
    while (first > 0 && !retained.contains(m_rows.at(first - 1).id))
      --first;
    beginRemoveRows({}, first, last);
    m_rows.remove(first, last - first + 1);
    endRemoveRows();
    last = first;
  }

  QSet<QString> present;
  present.reserve(m_rows.size());
  for (const Row &row : std::as_const(m_rows))
    present.insert(row.id);

  for (int i = 0; i < rows.size(); ++i) {
    if (!present.contains(rows.at(i).id)) {
      int last = i;
      while (last + 1 < rows.size() && !present.contains(rows.at(last + 1).id))
        ++last;
      beginInsertRows({}, i, last);
      m_rows.insert(i, last - i + 1, Row{});
      std::copy(rows.cbegin() + i, rows.cbegin() + last + 1,
                m_rows.begin() + i);
      endInsertRows();
      i = last;
      continue;
    }
    int previous = i;
    while (m_rows.at(previous).id != rows.at(i).id)
      ++previous;
    if (previous != i) {
      beginMoveRows({}, previous, previous, {}, i);
      m_rows.move(previous, i);
      endMoveRows();
    }
    if (m_rows.at(i).data != rows.at(i).data ||
        m_rows.at(i).section != rows.at(i).section) {
      m_rows[i] = rows.at(i);
      emit dataChanged(index(i), index(i));
    }
  }
}

int ProcessGroupList::groupRow(int row) const {
  row = qMin(row, int(m_rows.size()) - 1);
  while (row > 0 && !m_rows.at(row).group)
    --row;
  return qMax(row, 0);
}
