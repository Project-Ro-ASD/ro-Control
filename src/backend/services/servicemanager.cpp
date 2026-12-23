#include "services/servicemanager.h"

#include <QTimer>
#include <algorithm>

namespace RoControl {

namespace {

// A service can stop with an error right after its start succeeded.
constexpr int kSettleTimeMs = 3000;

// Finds "Yazıcılar" for "yazici" and "Geräte" for "gerate".
QString searchKey(const QString &text) {
  const QString plain = text.normalized(QString::NormalizationForm_KD);
  QString key;
  key.reserve(plain.size());
  for (const QChar c : plain) {
    if (c.category() != QChar::Mark_NonSpacing)
      key.append(c.unicode() == 0x0131 ? QLatin1Char('i') : c.toLower());
  }
  return key;
}

int sectionRank(const QString &section) {
  static const QStringList order{
      QStringLiteral("failed"), QStringLiteral("running"),
      QStringLiteral("finished"), QStringLiteral("stopped")};
  return int(order.indexOf(section));
}

QString errorKindToListState(ProviderErrorKind kind) {
  switch (kind) {
  case ProviderErrorKind::AccessDenied:
    return QStringLiteral("access_denied");
  case ProviderErrorKind::Disconnected:
    return QStringLiteral("disconnected");
  case ProviderErrorKind::NotFound:
    return QStringLiteral("error");
  case ProviderErrorKind::Other:
    return QStringLiteral("error");
  case ProviderErrorKind::None:
    return QStringLiteral("ready");
  }
  return QStringLiteral("error");
}

QString errorKindToDetailState(ProviderErrorKind kind) {
  switch (kind) {
  case ProviderErrorKind::NotFound:
    return QStringLiteral("not_found");
  case ProviderErrorKind::AccessDenied:
    return QStringLiteral("access_denied");
  case ProviderErrorKind::Disconnected:
    return QStringLiteral("disconnected");
  case ProviderErrorKind::Other:
    return QStringLiteral("error");
  case ProviderErrorKind::None:
    return QStringLiteral("ready");
  }
  return QStringLiteral("error");
}

} // namespace

// ─── ServiceListModel ────────────────────────────────────────────────────────

ServiceListModel::ServiceListModel(QObject *parent)
    : QAbstractListModel(parent) {}

int ServiceListModel::rowCount(const QModelIndex &parent) const {
  if (parent.isValid()) {
    return 0;
  }
  return m_rows.size();
}

QVariant ServiceListModel::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size()) {
    return {};
  }
  const Row &row = m_rows.at(index.row());
  const ServiceSummary &item = row.service;
  switch (role) {
  case ServiceIdRole:
    return item.id;
  case ScopeRole:
    return serviceScopeToString(item.scope);
  case NameRole:
    return item.name;
  case DescriptionRole:
    return item.description;
  case LoadStateRole:
    return item.loadState;
  case ActiveStateRole:
    return item.activeState;
  case SubStateRole:
    return item.subState;
  case UnitFileStateRole:
    return item.unitFileState;
  case LoadedRole:
    return item.loaded;
  case TitleRole:
    return row.text.title;
  case PurposeRole:
    return row.text.purpose;
  case KnownRole:
    return row.text.known;
  case SectionRole:
    return row.section;
  case SearchKeyRole:
    return row.searchKey;
  default:
    return {};
  }
}

QHash<int, QByteArray> ServiceListModel::roleNames() const {
  return {
      {ServiceIdRole, "serviceId"}, {ScopeRole, "scope"},
      {NameRole, "name"},           {DescriptionRole, "description"},
      {LoadStateRole, "loadState"}, {ActiveStateRole, "activeState"},
      {SubStateRole, "subState"},   {UnitFileStateRole, "unitFileState"},
      {LoadedRole, "loaded"},       {TitleRole, "title"},
      {PurposeRole, "purpose"},     {KnownRole, "known"},
      {SectionRole, "section"},
  };
}

ServiceListModel::Row
ServiceListModel::makeRow(const ServiceSummary &service) const {
  Row row{service, m_guide.describe(service), serviceSection(service), {}};
  row.searchKey =
      searchKey(row.text.title + QLatin1Char('\n') + row.text.purpose +
                QLatin1Char('\n') + service.name + QLatin1Char('\n') +
                service.description);
  return row;
}

void ServiceListModel::setServices(const QVector<ServiceSummary> &services) {
  QHash<QString, Row> incoming;
  for (const ServiceSummary &service : services)
    incoming.insert(service.id, makeRow(service));

  // A service that belongs elsewhere now leaves and comes back, which a view
  // follows better than rows that change places.
  const auto stays = [&](int row) {
    const auto next = incoming.constFind(m_rows.at(row).service.id);
    return next != incoming.cend() && next->section == m_rows.at(row).section &&
           next->text.known == m_rows.at(row).text.known &&
           next->text.title == m_rows.at(row).text.title;
  };
  for (int last = int(m_rows.size()) - 1; last >= 0; --last) {
    if (stays(last))
      continue;
    int first = last;
    while (first > 0 && !stays(first - 1))
      --first;
    beginRemoveRows({}, first, last);
    m_rows.remove(first, last - first + 1);
    endRemoveRows();
    last = first;
  }

  for (int row = 0; row < m_rows.size(); ++row) {
    const Row next = incoming.take(m_rows.at(row).service.id);
    if (next.service == m_rows.at(row).service)
      continue;
    m_rows[row] = next;
    emit dataChanged(index(row), index(row));
  }

  if (incoming.isEmpty())
    return;
  const int first = int(m_rows.size());
  beginInsertRows({}, first, first + int(incoming.size()) - 1);
  for (const Row &row : std::as_const(incoming))
    m_rows.append(row);
  endInsertRows();
}

void ServiceListModel::clear() {
  if (m_rows.isEmpty()) {
    return;
  }
  beginResetModel();
  m_rows.clear();
  endResetModel();
}

void ServiceListModel::retranslate() {
  beginResetModel();
  m_guide = ServiceGuide();
  for (Row &row : m_rows)
    row = makeRow(row.service);
  endResetModel();
}

const ServiceSummary *
ServiceListModel::findById(const QString &serviceId) const {
  for (const auto &row : m_rows) {
    if (row.service.id == serviceId) {
      return &row.service;
    }
  }
  return nullptr;
}

// ─── ServiceFilterProxyModel ─────────────────────────────────────────────────

ServiceFilterProxyModel::ServiceFilterProxyModel(QObject *parent)
    : QSortFilterProxyModel(parent) {
  m_collator.setCaseSensitivity(Qt::CaseInsensitive);
  setDynamicSortFilter(true);
  sort(0);
  connect(this, &QAbstractItemModel::rowsInserted, this,
          &ServiceFilterProxyModel::filteredCountChanged);
  connect(this, &QAbstractItemModel::rowsRemoved, this,
          &ServiceFilterProxyModel::filteredCountChanged);
  connect(this, &QAbstractItemModel::modelReset, this,
          &ServiceFilterProxyModel::filteredCountChanged);
  connect(this, &QAbstractItemModel::layoutChanged, this,
          &ServiceFilterProxyModel::filteredCountChanged);
}

void ServiceFilterProxyModel::setSearchText(const QString &text) {
  if (m_searchText == text) {
    return;
  }
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
  beginFilterChange();
  m_searchText = text;
  endFilterChange(Direction::Rows);
#else
  m_searchText = text;
  invalidateFilter();
#endif
  emit searchTextChanged();
  emit filteredCountChanged();
}

void ServiceFilterProxyModel::setStatusFilter(const QString &filter) {
  const QString normalized = filter.trimmed().toLower();
  const QString next =
      normalized.isEmpty() ? QStringLiteral("all") : normalized;
  if (m_statusFilter == next) {
    return;
  }
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
  beginFilterChange();
  m_statusFilter = next;
  endFilterChange(Direction::Rows);
#else
  m_statusFilter = next;
  invalidateFilter();
#endif
  emit statusFilterChanged();
  emit filteredCountChanged();
}

void ServiceFilterProxyModel::setScopeFilter(const QString &scope) {
  const QString normalized = scope.trimmed().toLower();
  const QString next =
      normalized.isEmpty() ? QStringLiteral("all") : normalized;
  if (m_scopeFilter == next) {
    return;
  }
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
  beginFilterChange();
  m_scopeFilter = next;
  endFilterChange(Direction::Rows);
#else
  m_scopeFilter = next;
  invalidateFilter();
#endif
  emit scopeFilterChanged();
  emit filteredCountChanged();
}

bool ServiceFilterProxyModel::filterAcceptsRow(
    int sourceRow, const QModelIndex &sourceParent) const {
  const QAbstractItemModel *model = sourceModel();
  if (!model) {
    return false;
  }

  const QModelIndex idx = model->index(sourceRow, 0, sourceParent);

  if (m_scopeFilter != QStringLiteral("all")) {
    const QString scope =
        model->data(idx, ServiceListModel::ScopeRole).toString();
    if (scope != m_scopeFilter) {
      return false;
    }
  }

  if (m_statusFilter != QStringLiteral("all")) {
    const QString section =
        model->data(idx, ServiceListModel::SectionRole).toString();
    const QString unitFileState =
        model->data(idx, ServiceListModel::UnitFileStateRole).toString();
    const bool loaded = model->data(idx, ServiceListModel::LoadedRole).toBool();

    if (m_statusFilter == QStringLiteral("active")) {
      if (section != QStringLiteral("running")) {
        return false;
      }
    } else if (m_statusFilter == QStringLiteral("failed")) {
      if (section != QStringLiteral("failed")) {
        return false;
      }
    } else if (m_statusFilter == QStringLiteral("finished")) {
      if (section != QStringLiteral("finished")) {
        return false;
      }
    } else if (m_statusFilter == QStringLiteral("inactive")) {
      if (section != QStringLiteral("stopped")) {
        return false;
      }
    } else if (m_statusFilter == QStringLiteral("enabled")) {
      if (unitFileState != QStringLiteral("enabled") &&
          unitFileState != QStringLiteral("enabled-runtime")) {
        return false;
      }
    } else if (m_statusFilter == QStringLiteral("disabled")) {
      if (unitFileState != QStringLiteral("disabled")) {
        return false;
      }
    } else if (m_statusFilter == QStringLiteral("static")) {
      if (unitFileState != QStringLiteral("static")) {
        return false;
      }
    } else if (m_statusFilter == QStringLiteral("masked")) {
      if (unitFileState != QStringLiteral("masked") &&
          unitFileState != QStringLiteral("masked-runtime")) {
        return false;
      }
    } else if (m_statusFilter == QStringLiteral("unloaded")) {
      if (loaded) {
        return false;
      }
    }
  }

  const auto words =
      searchKey(m_searchText.simplified()).split(u' ', Qt::SkipEmptyParts);
  const QString text =
      model->data(idx, ServiceListModel::SearchKeyRole).toString();
  return std::all_of(words.cbegin(), words.cend(),
                     [&](const QString &word) { return text.contains(word); });
}

bool ServiceFilterProxyModel::lessThan(const QModelIndex &left,
                                       const QModelIndex &right) const {
  const int leftRank =
      sectionRank(left.data(ServiceListModel::SectionRole).toString());
  const int rightRank =
      sectionRank(right.data(ServiceListModel::SectionRole).toString());
  if (leftRank != rightRank)
    return leftRank < rightRank;
  const auto place = [](const QModelIndex &index) {
    return Place{index.data(ServiceListModel::KnownRole).toBool(),
                 index.data(ServiceListModel::TitleRole).toString(),
                 index.data(ServiceListModel::ServiceIdRole).toString()};
  };
  return isBefore(place(left), place(right));
}

bool ServiceFilterProxyModel::isBefore(const Place &left,
                                       const Place &right) const {
  if (left.known != right.known)
    return left.known;
  const int order = m_collator.compare(left.title, right.title);
  return order != 0 ? order < 0 : left.id < right.id;
}

void ServiceFilterProxyModel::setLocale(const QLocale &locale) {
  m_collator.setLocale(locale);
}

// ─── ServiceDetailModel ──────────────────────────────────────────────────────

ServiceDetailModel::ServiceDetailModel(QObject *parent) : QObject(parent) {}

void ServiceDetailModel::setIdle() {
  m_detail = ServiceDetail{};
  m_text = ServiceDescription{};
  m_state = QStringLiteral("idle");
  m_errorMessage.clear();
  emit detailChanged();
}

void ServiceDetailModel::setLoading(const ServiceSummary &summary,
                                    const ServiceDescription &text) {
  m_detail = ServiceDetail{};
  m_detail.summary = summary;
  m_text = text;
  m_state = QStringLiteral("loading");
  m_errorMessage.clear();
  emit detailChanged();
}

void ServiceDetailModel::setDetail(const ServiceDetail &detail,
                                   const ServiceDescription &text) {
  m_detail = detail;
  m_text = text;
  m_state = QStringLiteral("ready");
  m_errorMessage.clear();
  emit detailChanged();
}

void ServiceDetailModel::setError(const ServiceSummary &summary,
                                  const ServiceDescription &text,
                                  const QString &state,
                                  const QString &errorMessage) {
  m_detail = ServiceDetail{};
  m_detail.summary = summary;
  m_text = text;
  m_state = state;
  m_errorMessage = errorMessage;
  emit detailChanged();
}

void ServiceDetailModel::setText(const ServiceDescription &text) {
  m_text = text;
  emit detailChanged();
}

// ─── ServiceManager ──────────────────────────────────────────────────────────

ServiceManager::ServiceManager(SystemdProvider *provider, QObject *parent)
    : QObject(parent),
      m_provider(provider ? provider : new SystemdProvider(this)) {
  qRegisterMetaType<RoControl::ServiceDetailModel *>();
  m_proxyModel.setSourceModel(&m_listModel);

  connect(m_provider, &SystemdProvider::servicesFetched, this,
          &ServiceManager::onServicesFetched);
  connect(m_provider, &SystemdProvider::serviceDetailFetched, this,
          &ServiceManager::onServiceDetailFetched);
  connect(m_provider, &SystemdProvider::connectionStateChanged, this,
          &ServiceManager::onConnectionStateChanged);

  connect(this, &ServiceManager::selectedServiceIdChanged, this,
          &ServiceManager::selectedActionChanged);
  connect(m_provider, &SystemdProvider::serviceActionFinished, this,
          &ServiceManager::onActionFinished);

  connect(&m_proxyModel, &ServiceFilterProxyModel::searchTextChanged, this,
          &ServiceManager::searchTextChanged);
  connect(&m_proxyModel, &ServiceFilterProxyModel::statusFilterChanged, this,
          &ServiceManager::statusFilterChanged);
  connect(&m_proxyModel, &ServiceFilterProxyModel::filteredCountChanged, this,
          &ServiceManager::countsChanged);
}

QVariantMap ServiceManager::selectedAction() const {
  return m_serviceActions.value(m_selectedServiceId);
}

bool ServiceManager::canManageService(const QString &serviceId) const {
  return SystemdProvider::canManage(ServiceId::fromKey(serviceId));
}

void ServiceManager::runServiceAction(const QString &serviceId,
                                      const QString &action) {
  const auto id = ServiceId::fromKey(serviceId);
  if (!m_provider->runServiceAction(id, action, true))
    return;
  // For the user, starting a service that has failed is starting it again.
  const auto services = m_latest.value(id.scope);
  const bool again = std::any_of(
      services.cbegin(), services.cend(), [&](const ServiceSummary &service) {
        return service.id == id.toKey() &&
               serviceSection(service) == QStringLiteral("failed");
      });
  setAction(id.toKey(),
            {{QStringLiteral("action"), action},
             {QStringLiteral("again"), again},
             {QStringLiteral("result"), QStringLiteral("pending")}});
}

void ServiceManager::setAction(const QString &key, const QVariantMap &state) {
  if (m_serviceActions.value(key) == state)
    return;
  m_serviceActions.insert(key, state);
  if (m_selectedServiceId == key)
    emit selectedActionChanged();
  updateFailures();
}

// What an action led to is news only while its service is open.
void ServiceManager::forgetAction(const QString &key) {
  const auto result =
      m_serviceActions.value(key).value(QStringLiteral("result"));
  if (result == QStringLiteral("pending") ||
      result == QStringLiteral("settling"))
    return;
  m_serviceActions.remove(key);
  updateFailures();
}

void ServiceManager::onActionFinished(const QString &key, const QString &action,
                                      const QString &result,
                                      const QString &jobResult,
                                      const QString &error) {
  const ServiceScope scope = ServiceId::fromKey(key).scope;
  const quint64 serial = ++m_actionSerial;
  // Success shows in what the service does from now on. The action stays open
  // until that has been read.
  const bool done = result == QStringLiteral("ok");
  const auto again = m_serviceActions.value(key).value(QStringLiteral("again"));
  setAction(key, {{QStringLiteral("action"), action},
                  {QStringLiteral("again"), again},
                  {QStringLiteral("result"),
                   done ? QStringLiteral("pending") : result},
                  {QStringLiteral("jobResult"), jobResult},
                  {QStringLiteral("error"), error},
                  {QStringLiteral("done"), done},
                  {QStringLiteral("serial"), serial}});
  if (done) {
    QTimer::singleShot(kSettleTimeMs, this, [this, key, scope, serial] {
      QVariantMap state = m_serviceActions.value(key);
      if (!state.value(QStringLiteral("done")).toBool() ||
          state.value(QStringLiteral("serial")).toULongLong() != serial)
        return;
      state.insert(QStringLiteral("due"), true);
      m_serviceActions.insert(key, state);
      refreshScope(scope);
    });
  }
  refreshScope(scope);
}

void ServiceManager::settleAction(const QString &key,
                                  const ServiceSummary &service) {
  QVariantMap state = m_serviceActions.value(key);
  if (!state.value(QStringLiteral("done")).toBool())
    return;
  const auto action = state.value(QStringLiteral("action")).toString();
  const bool started =
      action == QStringLiteral("start") || action == QStringLiteral("restart");
  const QString section = serviceSection(service);
  if (started && section == QStringLiteral("running") &&
      !state.value(QStringLiteral("due")).toBool()) {
    state.insert(QStringLiteral("result"), QStringLiteral("settling"));
  } else {
    state.insert(QStringLiteral("result"),
                 started && section == QStringLiteral("failed")
                     ? QStringLiteral("crashed")
                     : QStringLiteral("ok"));
    state.remove(QStringLiteral("done"));
  }
  setAction(key, state);
}

void ServiceManager::refresh() {
  fetchList();
  const auto selected = ServiceId::fromKey(m_selectedServiceId);
  if (selected.isValid())
    fetchDetail(selected);
}

void ServiceManager::refreshScope(ServiceScope scope) {
  if (scope == m_activeScope)
    refresh();
  else
    fetchInBackground(scope);
}

void ServiceManager::refreshAll() {
  if (!m_loading)
    refresh();
  const auto other = m_activeScope == ServiceScope::System
                         ? ServiceScope::User
                         : ServiceScope::System;
  if (!m_diagnosticRequests.values().contains(other))
    fetchInBackground(other);
}

void ServiceManager::fetchList() {
  ++m_listRequestId;
  const QString nextState =
      (m_providerState == QStringLiteral("ready") && m_totalCount > 0)
          ? m_providerState
      : m_recoveringScopes.contains(m_activeScope)
          ? QStringLiteral("reconnecting")
      : m_verifiedScopes.contains(m_activeScope) ? QStringLiteral("loading")
                                                 : QStringLiteral("connecting");
  setProviderState(nextState, QString(), true);
  m_provider->fetchServices(m_activeScope, m_listRequestId);
}

void ServiceManager::fetchInBackground(ServiceScope scope) {
  // An answer to an earlier question would tell what is no longer true.
  m_diagnosticRequests.removeIf(
      [scope](QHash<quint64, ServiceScope>::iterator entry) {
        return entry.value() == scope;
      });
  const auto request = ++m_backgroundRequestId;
  m_diagnosticRequests.insert(request, scope);
  m_provider->fetchServices(scope, request);
}

void ServiceManager::fetchDetail(const ServiceId &id) {
  ++m_detailRequestId;
  // What is known about the service stays until the new answer is here.
  if (m_detailModel.serviceId() != id.toKey() ||
      m_detailModel.state() != QStringLiteral("ready")) {
    ServiceSummary summary;
    if (const auto *listed = m_listModel.findById(id.toKey())) {
      summary = *listed;
    } else {
      summary.id = id.toKey();
      summary.scope = id.scope;
      summary.name = id.unitName;
    }
    m_detailModel.setLoading(summary, m_listModel.guide().describe(summary));
  }
  m_provider->fetchServiceDetail(id, m_detailRequestId);
}

void ServiceManager::selectService(const QString &serviceId) {
  const ServiceId parsed = ServiceId::fromKey(serviceId);
  const QString normalizedKey = parsed.toKey();

  if (m_selectedServiceId != normalizedKey) {
    forgetAction(m_selectedServiceId);
    m_selectedServiceId = normalizedKey;
    emit selectedServiceIdChanged();
  }

  if (!parsed.isValid()) {
    m_detailModel.setIdle();
    return;
  }
  fetchDetail(parsed);
}

void ServiceManager::showScope(ServiceScope scope) {
  m_activeScope = scope;
  // The services that were read last are shown until the new list is here.
  m_listModel.clear();
  m_listModel.setServices(m_latest.value(scope));
  recomputeCounts();
  setProviderState(m_totalCount > 0 ? QStringLiteral("ready")
                                    : QStringLiteral("idle"),
                   QString(), false);
  emit activeScopeChanged();
  fetchList();
}

void ServiceManager::openService(const QString &serviceId) {
  const ServiceId parsed = ServiceId::fromKey(serviceId);
  if (!parsed.isValid()) {
    return;
  }

  // Clear filters that could hide the target service in the list.
  m_proxyModel.setSearchText(QString());
  m_proxyModel.setStatusFilter(QStringLiteral("all"));

  if (m_activeScope != parsed.scope) {
    showScope(parsed.scope);
  } else if (m_providerState == QStringLiteral("idle")) {
    fetchList();
  }

  selectService(parsed.toKey());
  emit serviceOpened(parsed.toKey());
}

void ServiceManager::openWithFilter(const QString &scope,
                                    const QString &statusFilter) {
  if (!scope.trimmed().isEmpty()) {
    bool ok = false;
    const ServiceScope parsedScope = serviceScopeFromString(scope, &ok);
    if (ok && parsedScope != m_activeScope) {
      clearSelection();
      showScope(parsedScope);
    }
  }

  if (m_providerState == QStringLiteral("idle")) {
    fetchList();
  }

  m_proxyModel.setSearchText(QString());
  m_proxyModel.setStatusFilter(statusFilter);
}

void ServiceManager::clearSelection() {
  if (m_selectedServiceId.isEmpty() &&
      m_detailModel.state() == QStringLiteral("idle")) {
    return;
  }
  ++m_detailRequestId;
  forgetAction(m_selectedServiceId);
  m_selectedServiceId.clear();
  m_detailModel.setIdle();
  emit selectedServiceIdChanged();
}

void ServiceManager::setActiveScope(const QString &scope) {
  bool ok = false;
  const ServiceScope parsed = serviceScopeFromString(scope, &ok);
  if (!ok || parsed == m_activeScope) {
    return;
  }
  clearSelection();
  showScope(parsed);
}

int ServiceManager::rowOf(const QString &serviceId) const {
  for (int row = 0; row < m_proxyModel.rowCount(); ++row) {
    if (m_proxyModel.index(row, 0).data(ServiceListModel::ServiceIdRole) ==
        serviceId)
      return row;
  }
  return -1;
}

void ServiceManager::retranslate() {
  // The rows come back in the order of the new language.
  m_proxyModel.setLocale(QLocale());
  m_listModel.retranslate();
  if (m_detailModel.state() != QStringLiteral("idle"))
    m_detailModel.setText(
        m_listModel.guide().describe(m_detailModel.summary()));
  updateFailures();
}

void ServiceManager::setSearchText(const QString &text) {
  m_proxyModel.setSearchText(text);
}

void ServiceManager::setStatusFilter(const QString &filter) {
  m_proxyModel.setStatusFilter(filter);
}

void ServiceManager::rememberServices(const ServiceListResult &result) {
  if (result.ok) {
    QVector<ServiceSummary> services;
    std::copy_if(result.services.cbegin(), result.services.cend(),
                 std::back_inserter(services), isUsableService);
    m_latest.insert(result.scope, services);
  } else {
    m_latest.remove(result.scope);
  }
  updateFailures();

  const auto services = m_latest.value(result.scope);
  const auto keys = m_serviceActions.keys();
  for (const QString &key : keys) {
    // The details tell more about the selected service. They come separately.
    if (key == m_selectedServiceId ||
        ServiceId::fromKey(key).scope != result.scope)
      continue;
    const auto service =
        std::find_if(services.cbegin(), services.cend(),
                     [&](const auto &item) { return item.id == key; });
    settleAction(key, service == services.cend() ? ServiceSummary{} : *service);
    // Once it works again, nobody needs to know what was tried before.
    if (service == services.cend() ||
        serviceSection(*service) != QStringLiteral("failed"))
      forgetAction(key);
  }
}

void ServiceManager::onServicesFetched(quint64 requestId,
                                       const ServiceListResult &result) {
  if (m_diagnosticRequests.contains(requestId)) {
    const auto scope = m_diagnosticRequests.take(requestId);
    if (scope == result.scope) {
      if (result.ok) {
        m_verifiedScopes.insert(scope);
        m_recoveringScopes.remove(scope);
      }
      // Its list may be on screen by now, with an answer of its own to come.
      if (scope != m_activeScope)
        rememberServices(result);
      emit diagnosticSnapshot(result);
    }
    return;
  }
  if (requestId != m_listRequestId) {
    return;
  }

  rememberServices(result);
  emit diagnosticSnapshot(result);
  if (!result.ok) {
    m_listModel.clear();
    recomputeCounts();
    QString state = errorKindToListState(result.errorKind);
    if (result.errorKind == ProviderErrorKind::Disconnected) {
      if (m_verifiedScopes.contains(result.scope)) {
        m_recoveringScopes.insert(result.scope);
      } else {
        state = result.providerMissing ? QStringLiteral("not_found")
                                       : QStringLiteral("unavailable");
      }
    }
    setProviderState(state, result.errorMessage, false);
    return;
  }

  m_verifiedScopes.insert(result.scope);
  m_recoveringScopes.remove(result.scope);
  m_listModel.setServices(m_latest.value(result.scope));
  recomputeCounts();
  m_lastChecked = QDateTime::currentDateTime();
  setProviderState(m_totalCount == 0 ? QStringLiteral("empty")
                                     : QStringLiteral("ready"),
                   QString(), false);
}

void ServiceManager::onServiceDetailFetched(quint64 requestId,
                                            const ServiceDetailResult &result) {
  if (requestId != m_detailRequestId) {
    return;
  }

  if (result.ok) {
    m_detailModel.setDetail(
        result.detail, m_listModel.guide().describe(result.detail.summary));
  } else {
    const ServiceSummary summary = m_detailModel.summary();
    m_detailModel.setError(summary, m_listModel.guide().describe(summary),
                           errorKindToDetailState(result.errorKind),
                           result.errorMessage);
  }
  settleAction(m_selectedServiceId, result.detail.summary);
}

void ServiceManager::onConnectionStateChanged(ServiceScope scope,
                                              bool connected) {
  if (!connected) {
    m_diagnosticRequests.removeIf(
        [scope](QHash<quint64, ServiceScope>::iterator entry) {
          return entry.value() == scope;
        });
    m_latest.remove(scope);
    updateFailures();
  }
  if (!connected && m_verifiedScopes.contains(scope))
    m_recoveringScopes.insert(scope);

  if (scope != m_activeScope)
    return;

  if (!connected) {
    if (!m_verifiedScopes.contains(scope))
      return;
    ++m_listRequestId;
    m_listModel.clear();
    recomputeCounts();
    const QString message =
        QStringLiteral("Connection to systemd (%1) was lost.")
            .arg(serviceScopeToString(scope));
    setProviderState(QStringLiteral("disconnected"), message, false);
    if (!m_selectedServiceId.isEmpty()) {
      ++m_detailRequestId;
      const ServiceSummary summary = m_detailModel.summary();
      m_detailModel.setError(summary, m_listModel.guide().describe(summary),
                             QStringLiteral("disconnected"), message);
    }
    return;
  }

  // Verify the list again when a manager acquires the bus name.
  refresh();
}

void ServiceManager::recomputeCounts() {
  int running = 0;
  int failed = 0;
  const auto services = m_latest.value(m_activeScope);
  for (const auto &service : services) {
    if (serviceSection(service) == QStringLiteral("running"))
      ++running;
    if (service.activeState == QStringLiteral("failed"))
      ++failed;
  }

  if (m_totalCount != services.size() || m_runningCount != running ||
      m_failedCount != failed) {
    m_totalCount = int(services.size());
    m_runningCount = running;
    m_failedCount = failed;
    emit countsChanged();
  }
}

QVariantMap ServiceManager::sectionCounts() const {
  QVariantMap counts;
  for (int row = 0; row < m_proxyModel.rowCount(); ++row) {
    const QString section = m_proxyModel.index(row, 0)
                                .data(ServiceListModel::SectionRole)
                                .toString();
    counts.insert(section, counts.value(section).toInt() + 1);
  }
  return counts;
}

void ServiceManager::updateFailures() {
  QStringList shown;
  for (const QVariant &failure : std::as_const(m_failures))
    shown.append(failure.toMap().value(QStringLiteral("serviceId")).toString());

  QVariantList failures;
  for (const auto scope : {ServiceScope::System, ServiceScope::User}) {
    const auto services = m_latest.value(scope);
    const auto first = failures.size();
    for (const auto &service : services) {
      const auto action = m_serviceActions.value(service.id);
      const auto result = action.value(QStringLiteral("result")).toString();
      // A service that is being started again stays until it is clear that it
      // keeps running.
      const bool starting =
          shown.contains(service.id) && (result == QStringLiteral("pending") ||
                                         result == QStringLiteral("settling"));
      if (serviceSection(service) != QStringLiteral("failed") && !starting)
        continue;
      const auto text = m_listModel.guide().describe(service);
      failures.append(QVariantMap{
          {QStringLiteral("serviceId"), service.id},
          {QStringLiteral("title"), text.title},
          {QStringLiteral("purpose"), text.purpose},
          {QStringLiteral("startEffect"), text.startEffect},
          {QStringLiteral("known"), text.known},
          {QStringLiteral("program"), text.program},
          {QStringLiteral("holdsSession"), text.holdsSession},
          {QStringLiteral("restarting"), isRestartLoop(service)},
          {QStringLiteral("action"), action.value(QStringLiteral("action"))},
          {QStringLiteral("result"), result},
          {QStringLiteral("jobResult"),
           action.value(QStringLiteral("jobResult"))},
          {QStringLiteral("error"), action.value(QStringLiteral("error"))}});
    }
    // The same order as in the list
    const auto place = [](const QVariant &failure) {
      const auto service = failure.toMap();
      return ServiceFilterProxyModel::Place{
          service.value(QStringLiteral("known")).toBool(),
          service.value(QStringLiteral("title")).toString(),
          service.value(QStringLiteral("serviceId")).toString()};
    };
    std::sort(failures.begin() + first, failures.end(),
              [&](const QVariant &left, const QVariant &right) {
                return m_proxyModel.isBefore(place(left), place(right));
              });
  }
  if (failures == m_failures)
    return;
  m_failures = failures;
  emit failuresChanged();
}

void ServiceManager::setProviderState(const QString &state,
                                      const QString &errorMsg, bool loading) {
  if (m_providerState == state && m_errorMessage == errorMsg &&
      m_loading == loading) {
    return;
  }
  m_providerState = state;
  m_errorMessage = errorMsg;
  m_loading = loading;
  emit stateChanged();
}

} // namespace RoControl
