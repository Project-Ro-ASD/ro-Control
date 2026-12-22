#pragma once

#include <QString>
#include <QStringList>

// Which NVIDIA driver branch a GPU needs, decided by PCI device id.
//
// The current branch (590 and later) only supports Turing (GTX 16 / RTX 20)
// and newer, and only through the open kernel modules. Older GPUs need a
// legacy branch or stay on the in-kernel nouveau driver.
namespace NvidiaSupport {

enum class Branch {
  Unknown,     // no usable device id
  Current,     // GTX 16 / RTX 20 and newer
  Legacy580,   // GTX 700 (Maxwell) to GTX 10 and Volta
  Legacy470,   // Kepler: its driver has no GBM, so no Wayland desktop
  Legacy390,   // Fermi: same limit
  Unsupported, // older than any packaged driver
};

Branch branchForDeviceId(const QString &pciDeviceId);
// One driver serves every NVIDIA GPU in the system, so the oldest one decides.
Branch branchForSystem(const QStringList &pciDeviceIds);

QString branchId(Branch branch);
Branch branchFromId(const QString &id);

// NVIDIA publishes a driver that runs this GPU on a Wayland desktop.
bool hasInstallableDriver(Branch branch);
// Empty when there is no installable driver.
QString kernelPackage(Branch branch);
QString userspacePackage(Branch branch);
// Argument of the helper's nvidia-install-driver action.
QString helperBranchArgument(Branch branch);

// Branch a kernel package belongs to.
Branch branchForPackage(const QString &kernelPackage);

// Every akmod package ro-Control can find on a system, newest branch first.
QStringList kernelPackages();
QStringList userspacePackages();

// PCI device ids of the NVIDIA GPUs in this system.
QStringList systemDeviceIds();
Branch systemBranch();

} // namespace NvidiaSupport
