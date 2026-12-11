#pragma once

#include <QObject>
#include <QVariantMap>
#include <functional>

class DeviceManagement : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantMap desktop READ desktop NOTIFY desktopChanged)
  Q_PROPERTY(QVariantMap storage READ storage NOTIFY storageChanged)
  Q_PROPERTY(QVariantMap power READ power NOTIFY powerChanged)
  Q_PROPERTY(QVariantMap network READ network NOTIFY networkChanged)

public:
  explicit DeviceManagement(QObject *parent = nullptr) : QObject(parent) {}
  QVariantMap desktop() const { return m_desktop; }
  QVariantMap storage() const { return m_storage; }
  QVariantMap power() const { return m_power; }
  QVariantMap network() const { return m_network; }
  Q_INVOKABLE void refreshDesktop();
  Q_INVOKABLE void setDesktopBrightness(const QString &device, int percent);
  Q_INVOKABLE void setDesktopAudio(const QString &sink, const QString &action,
                                   int value);
  Q_INVOKABLE void refreshStorage();
  Q_INVOKABLE void refreshPower();
  static QVariantMap readSystemPowerProfile();
  static QVariantMap changeSystemPowerProfile(const QString &profile,
                                              bool desktopRequest);
  Q_INVOKABLE void setPowerProfile(const QString &profile);
  Q_INVOKABLE void refreshNetwork(bool scanWifi);
  Q_INVOKABLE void storageAction(const QString &id, const QString &action);
  Q_INVOKABLE void connectOpenWifi(const QString &bssid);
  Q_INVOKABLE void networkAction(const QString &uuid, bool connectProfile);

signals:
  void desktopChanged();
  void storageChanged();
  void networkChanged();
  void powerChanged();

private:
  void run(QVariantMap &snapshot, void (DeviceManagement::*changed)(),
           std::function<QVariantMap()> operation);
  QVariantMap m_desktop;
  QVariantMap m_storage;
  QVariantMap m_network;
  QVariantMap m_power;
  quint64 m_powerGeneration = 0;
};
