#pragma once

#include <QObject>
#include <QString>
#include <atomic>
#include <functional>
#include <memory>

class CommandRunner;

namespace RoControl {
class DriverTransactionManager;
}

// NvidiaInstaller manages NVIDIA driver install and removal flows via DNF.
// Privileged operations are routed through polkit-backed helper execution.
class NvidiaInstaller : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool proprietaryAgreementRequired READ proprietaryAgreementRequired
                 NOTIFY proprietaryAgreementChanged)
  Q_PROPERTY(QString proprietaryAgreementText READ proprietaryAgreementText
                 NOTIFY proprietaryAgreementChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
  Q_PROPERTY(QObject *transaction READ transaction CONSTANT)

public:
  explicit NvidiaInstaller(QObject *parent = nullptr);

  void setTransactionManager(RoControl::DriverTransactionManager *manager);
  RoControl::DriverTransactionManager *transactionManager() const {
    return m_transaction;
  }
  QObject *transaction() const;

  bool proprietaryAgreementRequired() const {
    return m_proprietaryAgreementRequired;
  }
  QString proprietaryAgreementText() const {
    return m_proprietaryAgreementText;
  }
  bool busy() const { return m_busy; }

  // Refresh the proprietary driver agreement state.
  Q_INVOKABLE void refreshProprietaryAgreement();

  // Install the driver branch this system's NVIDIA GPU needs, after the user
  // accepted the NVIDIA license.
  Q_INVOKABLE void install(bool agreementAccepted);

  // Remove installed NVIDIA packages.
  Q_INVOKABLE void remove();

  // Remove legacy NVIDIA leftovers.
  Q_INVOKABLE void deepClean();

  // Rebuild NVIDIA kernel modules via akmods and dracut.
  Q_INVOKABLE void rebuildKernelModules();

  // Retry the last failed or partial operation safely, respecting completed
  // stages (only invoked on explicit user confirmation).
  Q_INVOKABLE void retryLastOperation(bool agreementAccepted = false);

  // Install RPM Fusion's H.264/H.265 hardware decoding package for an "amd" or
  // "intel" GPU. Reports through installFinished.
  Q_INVOKABLE void installVideoCodecs(const QString &vendor);

  // Command that enrolls this system's driver signing key for Secure Boot.
  // mokutil asks for the passwords itself, so ro-Control never sees them.
  Q_INVOKABLE static QString secureBootEnrollCommand();
  Q_INVOKABLE static bool openSecureBootEnrollTerminal();

  // Best-effort cancellation for the active install or removal flow.
  Q_INVOKABLE void cancelOperation();

signals:
  // Progress updates surfaced to QML.
  void progressMessage(const QString &message);

  void proprietaryAgreementChanged();
  void busyChanged();

  // Completion signals for the top-level driver operations.
  void installFinished(bool success, const QString &message);
  void removeFinished(bool success, const QString &message);

private:
  void setBusy(bool busy);
  void runAsyncTask(const std::function<void()> &task);
  void setProprietaryAgreement(bool required, const QString &text);

  bool m_proprietaryAgreementRequired = false;
  QString m_proprietaryAgreementText;
  bool m_busy = false;
  std::shared_ptr<std::atomic_bool> m_cancelRequested;
  RoControl::DriverTransactionManager *m_transaction = nullptr;
};
