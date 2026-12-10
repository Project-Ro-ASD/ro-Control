#pragma once

#include <QString>
#include <QVariantList>

namespace RoControl {

// Explicit settings from local .repo files. Missing or ambiguous settings use
// "unknown" because DNF defaults and overrides are applied separately.
QVariantList readRoRepoConfiguration(const QString &directory);
QVariantList cachedRoRepoConfiguration();

} // namespace RoControl
