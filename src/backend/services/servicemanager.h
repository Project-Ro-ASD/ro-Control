#pragma once

#include <QSet>

#include <QAbstractListModel>
#include <QCollator>
#include <QDateTime>
#include <QHash>
#include <QLocale>
#include <QObject>
#include <QSortFilterProxyModel>
#include <QString>
#include <QVariantMap>
#include <QVector>

#include "services/serviceguide.h"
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
    TitleRole,
    PurposeRole,
    KnownRole,
    SectionRole,
    SearchKeyRole,
  };
  Q_ENUM(Roles)

  explicit ServiceListModel(QObject *parent = nullptr);

  int rowCount(const QModelIndex &parent = QModelIndex()) const override;
  QVariant data(const QModelIndex &index,
                int role = Qt::DisplayRole) const override;
  QHash<int, QByteArray> roleNames() const override;

  // Changes only the rows that differ, so that a view keeps its place.
  void setServices(const QVector<ServiceSummary> &services);
  void clear();
  // Describes all services again in the language that is set now.
  void retranslate();
  const ServiceSummary *findById(const QString &serviceId) const;
  const ServiceGuide &guide() const { return m_guide; }

private:
  struct Row {
    ServiceSummary service;
    ServiceDescription text;
    QString section;
    QString searchKey;
  };
  Row makeRow(const ServiceSummary &service) const;

  ServiceGuide m_guide;
  QVector<Row> m_rows;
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

  // Applies to the rows that are sorted from now on.
  void setLocale(const QLocale &locale);

  // What the order of the services within a section depends on
  struct Place {
    bool known;
    QString title;
    QString id;
  };
  bool isBefore(const Place &left, const Place &right) const;

signals:
  void searchTextChanged();
  void statusFilterChanged();
  void scopeFilterChanged();
  void filteredCountChanged();

protected:
  bool filterAcceptsRow(int sourceRow,
                        const QModelIndex &sourceParent) const override;
  bool lessThan(const QModelIndex &left,
                const QModelIndex &right) const override;

private:
  QCollator m_collator;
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
  Q_PROPERTY(QDateTime activeSince READ activeSince NOTIFY detailChanged)
  Q_PROPERTY(bool canStart READ canStart NOTIFY detailChanged)
  Q_PROPERTY(bool canStop READ canStop NOTIFY detailChanged)
  Q_PROPERTY(bool startsOnDemand READ startsOnDemand NOTIFY detailChanged)
  Q_PROPERTY(bool skipped READ skipped NOTIFY detailChanged)
  Q_PROPERTY(QString section READ section NOTIFY detailChanged)
  Q_PROPERTY(QString title READ title NOTIFY detailChanged)
  Q_PROPERTY(QString purpose READ purpose NOTIFY detailChanged)
  Q_PROPERTY(QString stopEffect READ stopEffect NOTIFY detailChanged)
  Q_PROPERTY(QString startEffect READ startEffect NOTIFY detailChanged)
  Q_PROPERTY(bool known READ known NOTIFY detailChanged)
  Q_PROPERTY(bool program READ program NOTIFY detailChanged)
  Q_PROPERTY(bool holdsSession READ holdsSession NOTIFY detailChanged)
  Q_PROPERTY(bool delicate READ delicate NOTIFY detailChanged)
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
  QDateTime activeSince() const { return m_detail.activeSince; }
  bool canStart() const { return m_detail.canStart; }
  bool canStop() const { return m_detail.canStop; }
  bool startsOnDemand() const { return m_detail.startsOnDemand; }
  bool skipped() const { return m_detail.skipped; }
  QString section() const { return serviceSection(m_detail.summary); }
  QString title() const { return m_text.title; }
  QString purpose() const { return m_text.purpose; }
  QString stopEffect() const { return m_text.stopEffect; }
  QString startEffect() const { return m_text.startEffect; }
  bool known() const { return m_text.known; }
  bool program() const { return m_text.program; }
  bool holdsSession() const { return m_text.holdsSession; }
  bool delicate() const { return m_text.delicate; }
  QString state() const { return m_state; }
  QString errorMessage() const { return m_errorMessage; }
  const ServiceSummary &summary() const { return m_detail.summary; }

  void setIdle();
  void setLoading(const ServiceSummary &summary,
                  const ServiceDescription &text);
  void setDetail(const ServiceDetail &detail, const ServiceDescription &text);
  void setError(const ServiceSummary &summary, const ServiceDescription &text,
                const QString &state, const QString &errorMessage);
  void setText(const ServiceDescription &text);

signals:
  void detailChanged();

private:
  ServiceDetail m_detail;
  ServiceDescription m_text;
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
  Q_PROPERTY(int runningCount READ runningCount NOTIFY countsChanged)
  Q_PROPERTY(int failedCount READ failedCount NOTIFY countsChanged)
  Q_PROPERTY(int filteredCount READ filteredCount NOTIFY countsChanged)
  // How many of the listed services each section of the list holds
  Q_PROPERTY(QVariantMap sectionCounts READ sectionCounts NOTIFY countsChanged)
  // The services of both scopes that need attention, whichever list is shown
  Q_PROPERTY(QVariantList failures READ failures NOTIFY failuresChanged)
  Q_PROPERTY(QDateTime lastChecked READ lastChecked NOTIFY stateChanged)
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
  int runningCount() const { return m_runningCount; }
  int failedCount() const { return m_failedCount; }
  int filteredCount() const { return m_proxyModel.filteredCount(); }
  QVariantMap sectionCounts() const;
  QVariantList failures() const { return m_failures; }
  QDateTime lastChecked() const { return m_lastChecked; }
  QString selectedServiceId() const { return m_selectedServiceId; }

  QVariantMap selectedAction() const;
  void retranslate();
  // Reads the services of the system and those of the session again.
  Q_INVOKABLE void refreshAll();
  // The row of a service in servicesModel, or -1 if it is not listed
  Q_INVOKABLE int rowOf(const QString &serviceId) const;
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
  void failuresChanged();
  // Another page asked for this service: bring it into view.
  void serviceOpened(const QString &serviceId);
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
  void fetchList();
  void fetchDetail(const ServiceId &id);
  void fetchInBackground(ServiceScope scope);
  void refreshScope(ServiceScope scope);
  void showScope(ServiceScope scope);
  void rememberServices(const ServiceListResult &result);
  void recomputeCounts();
  void updateFailures();
  void onActionFinished(const QString &key, const QString &action,
                        const QString &result, const QString &jobResult,
                        const QString &error);
  void setAction(const QString &key, const QVariantMap &state);
  void forgetAction(const QString &key);
  void settleAction(const QString &key, const ServiceSummary &service);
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
  quint64 m_actionSerial = 0;
  // What each scope reported last
  QHash<ServiceScope, QVector<ServiceSummary>> m_latest;
  QVariantList m_failures;
  QDateTime m_lastChecked;

  int m_totalCount = 0;
  int m_runningCount = 0;
  int m_failedCount = 0;
};

} // namespace RoControl
