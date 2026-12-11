#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtGlobal>

#include "sentinelclient.h"

namespace RoControl {

struct AiRuntimeSnapshot;

struct ModelCompatibilityAssessment {
  QString providerId;
  QString modelId;
  QString displayName;
  qint64 modelFileSizeMiB = -1; // -1 when unknown
  qint64 estimatedWorkingMemoryMiB =
      -1;                        // Conservative file + KV/runtime estimate
  bool overheadEstimated = true; // Always true when KV/context unknown
  bool exactCompatibilityGuaranteed =
      false; // Never true without real inference
  bool inferenceVerified = false;
  QString quantization;

  // Canonical compatibility tiers:
  // "likely_fits_gpu", "tight_gpu_or_partial_offload",
  // "cpu_fallback_only", "insufficient_memory", "unknown"
  QString compatibilityTier = QStringLiteral("unknown");
  QString recommendedExecution =
      QStringLiteral("unknown"); // "gpu_single", "partial_offload",
                                 // "cpu_fallback", "insufficient", "unknown"
  QString targetGpuLabel;
  qint64 largestSingleGpuVramMiB = 0; // Never pooled across GPUs
  qint64 availableRamMiB = 0;
  bool availableRamKnown = false;
  bool singleGpuVramKnown = false;
  bool vramPooled = false; // Always false
  bool multiGpuLimitationApplies = false;

  QStringList reasons;
  QStringList caveats;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

class ModelCompatibilityEvaluator {
public:
  // Evaluates a single Sentinel model against the local AI hardware snapshot.
  static ModelCompatibilityAssessment evaluate(const SentinelModelInfo &model,
                                               const AiRuntimeSnapshot &hw);

  // Evaluates all models reported by Sentinel.
  static QList<ModelCompatibilityAssessment>
  evaluateAll(const QList<SentinelModelInfo> &models,
              const AiRuntimeSnapshot &hw);
};

} // namespace RoControl
