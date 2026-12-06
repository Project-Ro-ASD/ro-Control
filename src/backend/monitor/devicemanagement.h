#pragma once

#include <QObject>
#include <QVariantMap>
#include <functional>

class DeviceManagement : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantMap storage READ storage NOTIFY storageChanged)
  Q_PROPERTY(QVariantMap power READ power NOTIFY powerChanged)
  Q_PROPERTY(QVariantMap network READ network NOTIFY networkChanged)

public:
  explicit DeviceManagement(QObject *parent = nullptr) : QObject(parent) {}
  QVariantMap storage() const { return m_storage; }
  QVariantMap power() const { return m_power; }
  QVariantMap network() const { return m_network; }
  Q_INVOKABLE void refreshStorage();
  Q_INVOKABLE void refreshPower();
  Q_INVOKABLE void setPowerProfile(const QString &profile);
  Q_INVOKABLE void refreshNetwork(bool scanWifi);
  Q_INVOKABLE void storageAction(const QString &id, const QString &action);
  Q_INVOKABLE void connectOpenWifi(const QString &bssid);
  Q_INVOKABLE void networkAction(const QString &uuid, bool connectProfile);

signals:
  void storageChanged();
  void networkChanged();
  void powerChanged();

private:
  void run(QVariantMap &snapshot, void (DeviceManagement::*changed)(),
           std::function<QVariantMap()> operation);
  QVariantMap m_storage;
  QVariantMap m_network;
  QVariantMap m_power;
};
