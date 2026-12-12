#include "services/servicemanager.h"

namespace RoControl {

namespace {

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
  return m_services.size();
}

QVariant ServiceListModel::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= m_services.size()) {
    return {};
  }
  const ServiceSummary &item = m_services.at(index.row());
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
      {LoadedRole, "loaded"},
  };
}

void ServiceListModel::setServices(const QVector<ServiceSummary> &services) {
  beginResetModel();
  m_services = services;
  endResetModel();
}

void ServiceListModel::clear() {
  if (m_services.isEmpty()) {
    return;
  }
  beginResetModel();
  m_services.clear();
  endResetModel();
}

const ServiceSummary *
ServiceListModel::findById(const QString &serviceId) const {
  for (const auto &item : m_services) {
    if (item.id == serviceId) {
      return &item;
    }
  }
  return nullptr;
}

// ─── ServiceFilterProxyModel ─────────────────────────────────────────────────

ServiceFilterProxyModel::ServiceFilterProxyModel(QObject *parent)
    : QSortFilterProxyModel(parent) {
  setDynamicSortFilter(true);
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
    const QString activeState =
        model->data(idx, ServiceListModel::ActiveStateRole).toString();
    const QString unitFileState =
        model->data(idx, ServiceListModel::UnitFileStateRole).toString();
    const bool loaded = model->data(idx, ServiceListModel::LoadedRole).toBool();

    if (m_statusFilter == QStringLiteral("active")) {
      if (activeState != QStringLiteral("active") &&
          activeState != QStringLiteral("reloading") &&
          activeState != QStringLiteral("activating")) {
        return false;
      }
    } else if (m_statusFilter == QStringLiteral("failed")) {
      if (activeState != QStringLiteral("failed")) {
        return false;
      }
    } else if (m_statusFilter == QStringLiteral("inactive")) {
      if (activeState != QStringLiteral("inactive") &&
          activeState != QStringLiteral("deactivating")) {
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

  const QString query = m_searchText.trimmed();
  if (!query.isEmpty()) {
    const QString name =
        model->data(idx, ServiceListModel::NameRole).toString();
    const QString description =
        model->data(idx, ServiceListModel::DescriptionRole).toString();
    if (!name.contains(query, Qt::CaseInsensitive) &&
        !description.contains(query, Qt::CaseInsensitive)) {
      return false;
    }
  }

  return true;
}

// ─── ServiceDetailModel ──────────────────────────────────────────────────────

ServiceDetailModel::ServiceDetailModel(QObject *parent) : QObject(parent) {}

void ServiceDetailModel::setIdle() {
  m_detail = ServiceDetail{};
  m_state = QStringLiteral("idle");
  m_errorMessage.clear();
  emit detailChanged();
}

void ServiceDetailModel::setLoading(const ServiceId &id,
                                    const ServiceSummary *cachedSummary) {
  m_detail = ServiceDetail{};
  if (cachedSummary) {
    m_detail.summary = *cachedSummary;
  } else {
    m_detail.summary.id = id.toKey();
    m_detail.summary.scope = id.scope;
    m_detail.summary.name = id.unitName;
  }
  m_state = QStringLiteral("loading");
  m_errorMessage.clear();
  emit detailChanged();
}

void ServiceDetailModel::setDetail(const ServiceDetail &detail) {
  m_detail = detail;
  m_state = QStringLiteral("ready");
  m_errorMessage.clear();
  emit detailChanged();
}

void ServiceDetailModel::setError(const ServiceId &id, const QString &state,
                                  const QString &errorMessage) {
  m_detail = ServiceDetail{};
  m_detail.summary.id = id.toKey();
  m_detail.summary.scope = id.scope;
  m_detail.summary.name = id.unitName;
  m_state = state;
  m_errorMessage = errorMessage;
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
  connect(
      m_provider, &SystemdProvider::serviceActionFinished, this,
      [this](const QString &key, const QString &action, const QString &result,
             const QString &jobResult, const QString &error) {
        m_serviceActions.insert(key, {{QStringLiteral("action"), action},
                                      {QStringLiteral("result"), result},
                                      {QStringLiteral("jobResult"), jobResult},
                                      {QStringLiteral("error"), error}});
        if (m_selectedServiceId == key) {
          emit selectedActionChanged();
          selectService(key);
        }
        if (ServiceId::fromKey(key).scope == m_activeScope)
          refresh();
      });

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
  m_serviceActions.insert(
      id.toKey(), {{QStringLiteral("action"), action},
                   {QStringLiteral("result"), QStringLiteral("pending")}});
  if (m_selectedServiceId == id.toKey())
    emit selectedActionChanged();
}

void ServiceManager::refresh() {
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

void ServiceManager::refreshDiagnostics() {
  if (!m_loading)
    refresh();
  const auto other = m_activeScope == ServiceScope::System
                         ? ServiceScope::User
                         : ServiceScope::System;
  if (!m_diagnosticRequests.values().contains(other)) {
    const auto request = ++m_backgroundRequestId;
    m_diagnosticRequests.insert(request, other);
    m_provider->fetchServices(other, request);
  }
}

void ServiceManager::selectService(const QString &serviceId) {
  const ServiceId parsed = ServiceId::fromKey(serviceId);
  const QString normalizedKey = parsed.toKey();

  if (m_selectedServiceId != normalizedKey) {
    m_selectedServiceId = normalizedKey;
    emit selectedServiceIdChanged();
  }

  if (!parsed.isValid()) {
    m_detailModel.setIdle();
    return;
  }

  ++m_detailRequestId;
  m_detailModel.setLoading(parsed, m_listModel.findById(normalizedKey));
  m_provider->fetchServiceDetail(parsed, m_detailRequestId);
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
    m_activeScope = parsed.scope;
    emit activeScopeChanged();
    m_listModel.clear();
    recomputeCounts();
    refresh();
  } else if (m_providerState == QStringLiteral("idle")) {
    refresh();
  }

  selectService(parsed.toKey());
}

void ServiceManager::openWithFilter(const QString &scope,
                                    const QString &statusFilter) {
  if (!scope.trimmed().isEmpty()) {
    bool ok = false;
    const ServiceScope parsedScope = serviceScopeFromString(scope, &ok);
    if (ok && parsedScope != m_activeScope) {
      m_activeScope = parsedScope;
      emit activeScopeChanged();
      clearSelection();
      m_listModel.clear();
      recomputeCounts();
      refresh();
    }
  }

  if (m_providerState == QStringLiteral("idle")) {
    refresh();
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
  m_activeScope = parsed;
  emit activeScopeChanged();
  clearSelection();
  m_listModel.clear();
  recomputeCounts();
  setProviderState(QStringLiteral("idle"), QString(), false);
  refresh();
}

void ServiceManager::setSearchText(const QString &text) {
  m_proxyModel.setSearchText(text);
}

void ServiceManager::setStatusFilter(const QString &filter) {
  m_proxyModel.setStatusFilter(filter);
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
      emit diagnosticSnapshot(result);
    }
    return;
  }
  if (requestId != m_listRequestId) {
    return;
  }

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
  m_listModel.setServices(result.services);
  recomputeCounts();

  if (result.services.isEmpty()) {
    setProviderState(QStringLiteral("empty"), QString(), false);
  } else {
    setProviderState(QStringLiteral("ready"), QString(), false);
  }
}

void ServiceManager::onServiceDetailFetched(quint64 requestId,
                                            const ServiceDetailResult &result) {
  if (requestId != m_detailRequestId) {
    return;
  }

  if (!result.ok) {
    m_detailModel.setError(result.serviceId,
                           errorKindToDetailState(result.errorKind),
                           result.errorMessage);
    return;
  }

  m_detailModel.setDetail(result.detail);
}

void ServiceManager::onConnectionStateChanged(ServiceScope scope,
                                              bool connected) {
  if (!connected) {
    m_diagnosticRequests.removeIf(
        [scope](QHash<quint64, ServiceScope>::iterator entry) {
          return entry.value() == scope;
        });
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
    setProviderState(QStringLiteral("disconnected"),
                     QStringLiteral("Connection to systemd (%1) was lost.")
                         .arg(serviceScopeToString(scope)),
                     false);
    if (!m_selectedServiceId.isEmpty()) {
      ++m_detailRequestId;
      m_detailModel.setError(
          ServiceId::fromKey(m_selectedServiceId),
          QStringLiteral("disconnected"),
          QStringLiteral("Connection to systemd (%1) was lost.")
              .arg(serviceScopeToString(scope)));
    }
    return;
  }

  // Verify the list again when a manager acquires the bus name.
  refresh();
  if (!m_selectedServiceId.isEmpty()) {
    selectService(m_selectedServiceId);
  }
}

void ServiceManager::recomputeCounts() {
  int total = 0;
  int active = 0;
  int failed = 0;
  int inactive = 0;

  for (const auto &svc : m_listModel.services()) {
    ++total;
    if (svc.activeState == QStringLiteral("active") ||
        svc.activeState == QStringLiteral("reloading") ||
        svc.activeState == QStringLiteral("activating")) {
      ++active;
    } else if (svc.activeState == QStringLiteral("failed")) {
      ++failed;
    } else {
      ++inactive;
    }
  }

  if (m_totalCount != total || m_activeCount != active ||
      m_failedCount != failed || m_inactiveCount != inactive) {
    m_totalCount = total;
    m_activeCount = active;
    m_failedCount = failed;
    m_inactiveCount = inactive;
    emit countsChanged();
  }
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
