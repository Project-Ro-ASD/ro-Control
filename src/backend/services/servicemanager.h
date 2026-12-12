#pragma once

#include <QSet>

#include <QAbstractListModel>
#include <QObject>
#include <QSortFilterProxyModel>
#include <QString>
#include <QVariantMap>
#include <QVector>

#include "services/servicetypes.h"
#include "services/systemdprovider.h"

namespace RoControl {

class ServiceListModel : public QAbstractListModel {
  Q_OBJECT

public:
  enum Roles {
    ServiceIdRole = Qt::UserRole + 1,
    ScopeRole,
    NameRole,
    DescriptionRole,
    LoadStateRole,
    ActiveStateRole,
    SubStateRole,
    UnitFileStateRole,
    LoadedRole,
  };
  Q_ENUM(Roles)

  explicit ServiceListModel(QObject *parent = nullptr);

  int rowCount(const QModelIndex &parent = QModelIndex()) const override;
  QVariant data(const QModelIndex &index,
                int role = Qt::DisplayRole) const override;
  QHash<int, QByteArray> roleNames() const override;

  void setServices(const QVector<ServiceSummary> &services);
  void clear();
  const ServiceSummary *findById(const QString &serviceId) const;
  const QVector<ServiceSummary> &services() const { return m_services; }

private:
  QVector<ServiceSummary> m_services;
};

class ServiceFilterProxyModel : public QSortFilterProxyModel {
  Q_OBJECT
  Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY
                 searchTextChanged)
  Q_PROPERTY(QString statusFilter READ statusFilter WRITE setStatusFilter NOTIFY
                 statusFilterChanged)
  Q_PROPERTY(QString scopeFilter READ scopeFilter WRITE setScopeFilter NOTIFY
                 scopeFilterChanged)
  Q_PROPERTY(int filteredCount READ filteredCount NOTIFY filteredCountChanged)

public:
  explicit ServiceFilterProxyModel(QObject *parent = nullptr);

  QString searchText() const { return m_searchText; }
  void setSearchText(const QString &text);

  QString statusFilter() const { return m_statusFilter; }
  void setStatusFilter(const QString &filter);

  QString scopeFilter() const { return m_scopeFilter; }
  void setScopeFilter(const QString &scope);

  int filteredCount() const { return rowCount(); }

signals:
  void searchTextChanged();
  void statusFilterChanged();
  void scopeFilterChanged();
  void filteredCountChanged();

protected:
  bool filterAcceptsRow(int sourceRow,
                        const QModelIndex &sourceParent) const override;

private:
  QString m_searchText;
  QString m_statusFilter = QStringLiteral("all");
  QString m_scopeFilter = QStringLiteral("all");
};

class ServiceDetailModel : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString serviceId READ serviceId NOTIFY detailChanged)
  Q_PROPERTY(QString scope READ scope NOTIFY detailChanged)
  Q_PROPERTY(QString name READ name NOTIFY detailChanged)
  Q_PROPERTY(QString description READ description NOTIFY detailChanged)
  Q_PROPERTY(QString loadState READ loadState NOTIFY detailChanged)
  Q_PROPERTY(QString activeState READ activeState NOTIFY detailChanged)
  Q_PROPERTY(QString subState READ subState NOTIFY detailChanged)
  Q_PROPERTY(QString unitFileState READ unitFileState NOTIFY detailChanged)
  Q_PROPERTY(QString unitFilePreset READ unitFilePreset NOTIFY detailChanged)
  Q_PROPERTY(QString fragmentPath READ fragmentPath NOTIFY detailChanged)
  Q_PROPERTY(QString result READ result NOTIFY detailChanged)
  Q_PROPERTY(quint32 mainPid READ mainPid NOTIFY detailChanged)
  Q_PROPERTY(bool hasMainPid READ hasMainPid NOTIFY detailChanged)
  Q_PROPERTY(QString activeEnterTime READ activeEnterTime NOTIFY detailChanged)
  Q_PROPERTY(bool loaded READ loaded NOTIFY detailChanged)
  Q_PROPERTY(QString state READ state NOTIFY detailChanged)
  Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY detailChanged)

public:
  explicit ServiceDetailModel(QObject *parent = nullptr);

  QString serviceId() const { return m_detail.summary.id; }
  QString scope() const { return serviceScopeToString(m_detail.summary.scope); }
  QString name() const { return m_detail.summary.name; }
  QString description() const { return m_detail.summary.description; }
  QString loadState() const { return m_detail.summary.loadState; }
  QString activeState() const { return m_detail.summary.activeState; }
  QString subState() const { return m_detail.summary.subState; }
  QString unitFileState() const { return m_detail.summary.unitFileState; }
  QString unitFilePreset() const { return m_detail.unitFilePreset; }
  QString fragmentPath() const { return m_detail.fragmentPath; }
  QString result() const { return m_detail.result; }
  quint32 mainPid() const { return m_detail.mainPid; }
  bool hasMainPid() const { return m_detail.mainPid > 0; }
  QString activeEnterTime() const { return m_detail.activeEnterTime; }
  bool loaded() const { return m_detail.summary.loaded; }
  QString state() const { return m_state; }
  QString errorMessage() const { return m_errorMessage; }

  void setIdle();
  void setLoading(const ServiceId &id, const ServiceSummary *cachedSummary);
  void setDetail(const ServiceDetail &detail);
  void setError(const ServiceId &id, const QString &state,
                const QString &errorMessage);

signals:
  void detailChanged();

private:
  ServiceDetail m_detail;
  QString m_state = QStringLiteral("idle");
  QString m_errorMessage;
};

class ServiceManager : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantMap selectedAction READ selectedAction NOTIFY
                 selectedActionChanged)
  Q_PROPERTY(QAbstractItemModel *servicesModel READ servicesModel CONSTANT)
  Q_PROPERTY(RoControl::ServiceDetailModel *detail READ detail CONSTANT)
  Q_PROPERTY(QString providerState READ providerState NOTIFY stateChanged)
  Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY stateChanged)
  Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
  Q_PROPERTY(QString activeScope READ activeScope WRITE setActiveScope NOTIFY
                 activeScopeChanged)
  Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY
                 searchTextChanged)
  Q_PROPERTY(QString statusFilter READ statusFilter WRITE setStatusFilter NOTIFY
                 statusFilterChanged)
  Q_PROPERTY(int totalCount READ totalCount NOTIFY countsChanged)
  Q_PROPERTY(int activeCount READ activeCount NOTIFY countsChanged)
  Q_PROPERTY(int failedCount READ failedCount NOTIFY countsChanged)
  Q_PROPERTY(int inactiveCount READ inactiveCount NOTIFY countsChanged)
  Q_PROPERTY(int filteredCount READ filteredCount NOTIFY countsChanged)
  Q_PROPERTY(QString selectedServiceId READ selectedServiceId NOTIFY
                 selectedServiceIdChanged)

public:
  explicit ServiceManager(SystemdProvider *provider = nullptr,
                          QObject *parent = nullptr);
  ~ServiceManager() override = default;

  QAbstractItemModel *servicesModel() { return &m_proxyModel; }
  ServiceDetailModel *detail() { return &m_detailModel; }
  SystemdProvider *provider() const { return m_provider; }
  QString providerState() const { return m_providerState; }
  QString errorMessage() const { return m_errorMessage; }
  bool loading() const { return m_loading; }
  QString activeScope() const { return serviceScopeToString(m_activeScope); }
  QString searchText() const { return m_proxyModel.searchText(); }
  QString statusFilter() const { return m_proxyModel.statusFilter(); }
  int totalCount() const { return m_totalCount; }
  int activeCount() const { return m_activeCount; }
  int failedCount() const { return m_failedCount; }
  int inactiveCount() const { return m_inactiveCount; }
  int filteredCount() const { return m_proxyModel.filteredCount(); }
  QString selectedServiceId() const { return m_selectedServiceId; }

  QVariantMap selectedAction() const;
  void refreshDiagnostics();
  Q_INVOKABLE bool canManageService(const QString &serviceId) const;
  Q_INVOKABLE void runServiceAction(const QString &serviceId,
                                    const QString &action);
  Q_INVOKABLE void refresh();
  Q_INVOKABLE void selectService(const QString &serviceId);
  Q_INVOKABLE void openService(const QString &serviceId);
  Q_INVOKABLE void openWithFilter(const QString &scope,
                                  const QString &statusFilter);
  Q_INVOKABLE void clearSelection();
  Q_INVOKABLE void setActiveScope(const QString &scope);
  Q_INVOKABLE void setSearchText(const QString &text);
  Q_INVOKABLE void setStatusFilter(const QString &filter);

signals:
  void stateChanged();
  void activeScopeChanged();
  void searchTextChanged();
  void statusFilterChanged();
  void countsChanged();
  void diagnosticSnapshot(const RoControl::ServiceListResult &result);
  void selectedServiceIdChanged();
  void selectedActionChanged();

private slots:
  void onServicesFetched(quint64 requestId,
                         const RoControl::ServiceListResult &result);
  void onServiceDetailFetched(quint64 requestId,
                              const RoControl::ServiceDetailResult &result);
  void onConnectionStateChanged(RoControl::ServiceScope scope, bool connected);

private:
  void recomputeCounts();
  void setProviderState(const QString &state, const QString &errorMsg,
                        bool loading);

  SystemdProvider *m_provider = nullptr;
  ServiceListModel m_listModel;
  ServiceFilterProxyModel m_proxyModel;
  ServiceDetailModel m_detailModel;

  ServiceScope m_activeScope = ServiceScope::System;
  QSet<ServiceScope> m_verifiedScopes;
  QSet<ServiceScope> m_recoveringScopes;
  QString m_providerState = QStringLiteral("idle");
  QString m_errorMessage;
  bool m_loading = false;

  quint64 m_listRequestId = 0;
  quint64 m_backgroundRequestId = (quint64{1} << 63);
  QHash<quint64, ServiceScope> m_diagnosticRequests;
  quint64 m_detailRequestId = 0;
  QString m_selectedServiceId;
  QHash<QString, QVariantMap> m_serviceActions;

  int m_totalCount = 0;
  int m_activeCount = 0;
  int m_failedCount = 0;
  int m_inactiveCount = 0;
};

} // namespace RoControl
