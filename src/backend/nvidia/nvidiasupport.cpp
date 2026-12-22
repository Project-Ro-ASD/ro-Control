#include "nvidiasupport.h"

#include "nvidiasupporttable.h"
#include "system/hardwareprobe.h"

#include <algorithm>

namespace NvidiaSupport {
namespace {

// Maxwell, Pascal and Volta ids: an unlisted card here belongs to 580.xx.
constexpr quint16 kFirstMaxwellId = 0x1340;

template <typename Table> bool listed(const Table &table, quint16 id) {
  return std::binary_search(table.begin(), table.end(), id);
}

int age(Branch branch) {
  switch (branch) {
  case Branch::Current:
    return 1;
  case Branch::Legacy580:
    return 2;
  case Branch::Legacy470:
    return 3;
  case Branch::Legacy390:
    return 4;
  case Branch::Unsupported:
    return 5;
  case Branch::Unknown:
    break;
  }
  return 0;
}

} // namespace

Branch branchForDeviceId(const QString &pciDeviceId) {
  QString text = pciDeviceId.trimmed();
  if (text.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive))
    text = text.mid(2);
  bool ok = false;
  const quint16 id = text.toUShort(&ok, 16);
  if (!ok || id == 0)
    return Branch::Unknown;
  // Cards newer than the bundled list also need the newest branch.
  if (id >= Table::kFirstCurrentId)
    return Branch::Current;
  if (listed(Table::k580xx, id))
    return Branch::Legacy580;
  if (listed(Table::k470xx, id))
    return Branch::Legacy470;
  if (listed(Table::k390xx, id))
    return Branch::Legacy390;
  if (listed(Table::kOlder, id))
    return Branch::Unsupported;
  return id >= kFirstMaxwellId ? Branch::Legacy580 : Branch::Unsupported;
}

Branch branchForSystem(const QStringList &pciDeviceIds) {
  Branch result = Branch::Unknown;
  for (const QString &id : pciDeviceIds) {
    const Branch branch = branchForDeviceId(id);
    if (age(branch) > age(result))
      result = branch;
  }
  return result;
}

QString branchId(Branch branch) {
  switch (branch) {
  case Branch::Current:
    return QStringLiteral("current");
  case Branch::Legacy580:
    return QStringLiteral("580xx");
  case Branch::Legacy470:
    return QStringLiteral("470xx");
  case Branch::Legacy390:
    return QStringLiteral("390xx");
  case Branch::Unsupported:
    return QStringLiteral("unsupported");
  case Branch::Unknown:
    break;
  }
  return QStringLiteral("unknown");
}

Branch branchFromId(const QString &id) {
  for (const Branch branch :
       {Branch::Current, Branch::Legacy580, Branch::Legacy470,
        Branch::Legacy390, Branch::Unsupported}) {
    if (branchId(branch) == id)
      return branch;
  }
  return Branch::Unknown;
}

bool hasInstallableDriver(Branch branch) {
  return branch == Branch::Current || branch == Branch::Legacy580;
}

QString kernelPackage(Branch branch) {
  if (branch == Branch::Current)
    return QStringLiteral("akmod-nvidia");
  if (branch == Branch::Legacy580)
    return QStringLiteral("akmod-nvidia-580xx");
  return {};
}

QString userspacePackage(Branch branch) {
  if (branch == Branch::Current)
    return QStringLiteral("xorg-x11-drv-nvidia");
  if (branch == Branch::Legacy580)
    return QStringLiteral("xorg-x11-drv-nvidia-580xx");
  return {};
}

QString helperBranchArgument(Branch branch) {
  return hasInstallableDriver(branch) ? branchId(branch) : QString();
}

Branch branchForPackage(const QString &kernelPackage) {
  const QString suffix = kernelPackage.section(QLatin1Char('-'), -1);
  if (suffix.endsWith(QStringLiteral("xx")))
    return branchFromId(suffix);
  return kernelPackage.isEmpty() ? Branch::Unknown : Branch::Current;
}

QStringList kernelPackages() {
  return {QStringLiteral("akmod-nvidia"), QStringLiteral("akmod-nvidia-580xx"),
          QStringLiteral("akmod-nvidia-470xx"),
          QStringLiteral("akmod-nvidia-390xx"),
          QStringLiteral("akmod-nvidia-open")};
}

QStringList userspacePackages() {
  return {QStringLiteral("xorg-x11-drv-nvidia"),
          QStringLiteral("xorg-x11-drv-nvidia-580xx"),
          QStringLiteral("xorg-x11-drv-nvidia-470xx"),
          QStringLiteral("xorg-x11-drv-nvidia-390xx")};
}

QStringList systemDeviceIds() {
  QStringList ids;
  const auto gpus = RoControl::HardwareProbe::queryGpuIdentities();
  for (const auto &gpu : gpus) {
    if (gpu.vendorId.compare(QStringLiteral("0x10de"), Qt::CaseInsensitive) ==
            0 &&
        !gpu.deviceId.isEmpty())
      ids.append(gpu.deviceId);
  }
  return ids;
}

Branch systemBranch() { return branchForSystem(systemDeviceIds()); }

} // namespace NvidiaSupport
