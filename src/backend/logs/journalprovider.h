#pragma once

#include <QObject>

#include "logs/journaltypes.h"

namespace RoControl {

class JournalProvider : public QObject {
  Q_OBJECT

public:
  explicit JournalProvider(QObject *parent = nullptr);
  ~JournalProvider() override = default;

  virtual void fetchPage(const JournalQuery &query, quint64 generation);

  static JournalPageResult executeQuerySync(const JournalQuery &query);

signals:
  void pageFetched(quint64 generation,
                   const RoControl::JournalPageResult &result);
};

} // namespace RoControl
