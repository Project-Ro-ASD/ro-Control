#include "modelcompatibility.h"

#include "airuntimecenter.h"

#include <QDateTime>
#include <QJsonArray>
#include <QSet>
#include <algorithm>

namespace RoControl {

namespace {

QJsonArray toJsonArray(const QStringList &items) {
  QJsonArray out;
  for (const auto &item : items) {
    out.append(item);
  }
  return out;
}

bool runtimeAvailable(const AiRuntimeStatus &runtime) {
  return runtime.status == QStringLiteral("available") ||
         runtime.status == QStringLiteral("verified_ready");
}

bool freshMeasurement(qint64 measuredAt, qint64 now) {
  return measuredAt > 0 && measuredAt <= now &&
         now - measuredAt <= AiRuntimeCenter::kDefaultCacheTtlMs;
}

} // namespace

QJsonObject ModelCompatibilityAssessment::toJson() const {
  return {
      {QStringLiteral("providerId"), providerId},
      {QStringLiteral("modelId"), modelId},
      {QStringLiteral("displayName"),
       displayName.isEmpty() ? modelId : displayName},
      {QStringLiteral("modelFileSizeMiB"), modelFileSizeMiB},
      {QStringLiteral("estimatedWorkingMemoryMiB"), estimatedWorkingMemoryMiB},
      {QStringLiteral("overheadEstimated"), overheadEstimated},
      {QStringLiteral("exactCompatibilityGuaranteed"),
       exactCompatibilityGuaranteed},
      {QStringLiteral("inferenceVerified"), inferenceVerified},
      {QStringLiteral("quantization"), quantization},
      {QStringLiteral("compatibilityTier"), compatibilityTier},
      {QStringLiteral("assessmentState"),
       compatibilityTier == QStringLiteral("unknown")
           ? QStringLiteral("unknown")
           : QStringLiteral("conditional")},
      {QStringLiteral("estimateSource"), QStringLiteral("file_size_heuristic")},
      {QStringLiteral("recommendedExecution"), recommendedExecution},
      {QStringLiteral("targetGpuLabel"), targetGpuLabel},
      {QStringLiteral("largestSingleGpuVramMiB"), largestSingleGpuVramMiB},
      {QStringLiteral("availableRamMiB"), availableRamMiB},
      {QStringLiteral("availableRamKnown"), availableRamKnown},
      {QStringLiteral("singleGpuVramKnown"), singleGpuVramKnown},
      {QStringLiteral("vramPooled"), vramPooled},
      {QStringLiteral("multiGpuLimitationApplies"), multiGpuLimitationApplies},
      {QStringLiteral("reasons"), toJsonArray(reasons)},
      {QStringLiteral("caveats"), toJsonArray(caveats)},
  };
}

QVariantMap ModelCompatibilityAssessment::toVariantMap() const {
  return toJson().toVariantMap();
}

ModelCompatibilityAssessment
ModelCompatibilityEvaluator::evaluate(const SentinelModelInfo &model,
                                      const AiRuntimeSnapshot &hw) {
  ModelCompatibilityAssessment out;
  out.providerId = model.providerId;
  out.modelId = model.modelId;
  out.displayName =
      model.displayName.isEmpty() ? model.modelId : model.displayName;
  out.quantization = model.quantization;
  out.vramPooled = false;
  out.overheadEstimated = true;
  out.exactCompatibilityGuaranteed = false;
  out.inferenceVerified = false;
  if (hw.executionEnvironment == QStringLiteral("container")) {
    out.reasons.append(
        QStringLiteral("Container-visible resources do not establish the model "
                       "process allocation."));
    return out;
  }
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  const bool ramKnown = hw.memory.valid && hw.memory.totalRamMiB > 0 &&
                        hw.memory.availableRamMiB >= 0 &&
                        hw.memory.availableRamMiB <= hw.memory.totalRamMiB &&
                        freshMeasurement(hw.memory.measuredAtUtcMs, now);
  out.availableRamKnown = ramKnown;
  out.availableRamMiB = ramKnown ? hw.memory.availableRamMiB : 0;
  // Keep a policy reserve independently of the model working-set estimate.
  constexpr qint64 systemReserveMiB = 1024;
  const auto ramBudgetMiB =
      std::max<qint64>(0, out.availableRamMiB - systemReserveMiB);
  out.multiGpuLimitationApplies = hw.multiGpu;

  out.caveats.append(QStringLiteral(
      "Model file size does not equal total working memory; KV cache, context "
      "length, and runtime buffers add overhead."));
  out.caveats.append(QStringLiteral(
      "Compatibility is an estimate and not a guarantee; real inference has "
      "not been verified by ro-Control."));

  if (hw.multiGpu) {
    out.caveats.append(QStringLiteral(
        "Multi-GPU system detected: dedicated VRAM is never pooled across "
        "GPUs; assessment uses the most free memory on one compatible GPU."));
  }

  const QString engine =
      model.runtimeBackend.isEmpty() ? model.providerId : model.runtimeBackend;
  QSet<QString> eligibleGpuIds;
  bool cpuRuntimeReady = false;
  bool gpuMemoryUnknown = false;
  for (const auto &runtime : hw.runtimes) {
    if (!runtimeAvailable(runtime) || !runtime.sentinelEngines.contains(engine))
      continue;
    if (runtime.id == QStringLiteral("cpu_fallback")) {
      cpuRuntimeReady = true;
    } else if (runtime.category == QStringLiteral("gpu_compute")) {
      gpuMemoryUnknown |= runtime.matchingGpuIds.isEmpty();
      for (const auto &id : runtime.matchingGpuIds)
        eligibleGpuIds.insert(id);
    }
  }

  for (const auto &gpu : hw.gpus) {
    if (!eligibleGpuIds.contains(gpu.hardwareId))
      continue;
    if (!gpu.measurementValid || !gpu.dedicatedVramAvailableKnown ||
        !freshMeasurement(gpu.measuredAtUtcMs, now) ||
        gpu.dedicatedVramAvailableMiB < 0 ||
        gpu.dedicatedVramAvailableMiB > gpu.dedicatedVramTotalMiB) {
      gpuMemoryUnknown = true;
      continue;
    }
    out.singleGpuVramKnown = true;
    if (gpu.dedicatedVramAvailableMiB > out.largestSingleGpuVramMiB) {
      out.largestSingleGpuVramMiB = gpu.dedicatedVramAvailableMiB;
      out.targetGpuLabel = gpu.model.isEmpty() ? gpu.vendor : gpu.model;
    }
  }
  if (gpuMemoryUnknown) {
    out.caveats.append(QStringLiteral(
        "Current free VRAM is unavailable for at least one compatible GPU."));
  }

  // Compute model file size and conservative working memory estimate.
  if (model.sizeBytes > 0) {
    constexpr qint64 bytesPerMiB = 1024 * 1024;
    out.modelFileSizeMiB = 1 + (model.sizeBytes - 1) / bytesPerMiB;
    // Allow for KV cache, context window, and runtime workspace.
    const qint64 overheadMiB =
        std::max<qint64>(512, (out.modelFileSizeMiB + 3) / 4);
    out.estimatedWorkingMemoryMiB = out.modelFileSizeMiB + overheadMiB;
  } else {
    out.compatibilityTier = QStringLiteral("unknown");
    out.recommendedExecution = QStringLiteral("unknown");
    out.reasons.append(QStringLiteral(
        "Sentinel model metadata did not report model size; memory fit cannot "
        "be estimated."));
    return out;
  }

  if (out.largestSingleGpuVramMiB > 0) {
    if (out.estimatedWorkingMemoryMiB <= out.largestSingleGpuVramMiB) {
      out.compatibilityTier = QStringLiteral("likely_fits_gpu");
      out.recommendedExecution = QStringLiteral("gpu_single");
      out.reasons.append(
          QStringLiteral("Estimated working memory (%1 MiB) fits within single "
                         "GPU '%2' VRAM (%3 MiB).")
              .arg(out.estimatedWorkingMemoryMiB)
              .arg(out.targetGpuLabel)
              .arg(out.largestSingleGpuVramMiB));
      return out;
    }
    if (out.modelFileSizeMiB <= out.largestSingleGpuVramMiB &&
        cpuRuntimeReady && ramBudgetMiB >= out.estimatedWorkingMemoryMiB) {
      out.compatibilityTier = QStringLiteral("tight_gpu_or_partial_offload");
      out.recommendedExecution = QStringLiteral("partial_offload");
      out.reasons.append(
          QStringLiteral("Model file (%1 MiB) fits in single GPU VRAM (%2 MiB) "
                         "but estimated working memory (%3 MiB) exceeds VRAM; "
                         "partial CPU offload or reduced context is likely.")
              .arg(out.modelFileSizeMiB)
              .arg(out.largestSingleGpuVramMiB)
              .arg(out.estimatedWorkingMemoryMiB));
      return out;
    }
  }

  if (cpuRuntimeReady && ramBudgetMiB >= out.estimatedWorkingMemoryMiB) {
    out.compatibilityTier = QStringLiteral("cpu_fallback_only");
    out.recommendedExecution = QStringLiteral("cpu_fallback");
    out.reasons.append(
        QStringLiteral("Estimated working memory (%1 MiB) fits in available "
                       "system RAM budget (%2 MiB) for CPU fallback execution.")
            .arg(out.estimatedWorkingMemoryMiB)
            .arg(ramBudgetMiB));
    return out;
  }

  if (cpuRuntimeReady && ramKnown && !gpuMemoryUnknown) {
    out.compatibilityTier = QStringLiteral("insufficient_memory");
    out.recommendedExecution = QStringLiteral("insufficient");
    out.reasons.append(
        QStringLiteral("Estimated working memory (%1 MiB) exceeds single GPU "
                       "VRAM (%2 MiB) and the RAM budget (%3 MiB).")
            .arg(out.estimatedWorkingMemoryMiB)
            .arg(out.largestSingleGpuVramMiB)
            .arg(ramBudgetMiB));
    return out;
  }

  out.compatibilityTier = QStringLiteral("unknown");
  out.recommendedExecution = QStringLiteral("unknown");
  out.reasons.append(
      QStringLiteral("Fresh memory measurements and compatible runtime "
                     "evidence are required to estimate fit."));
  return out;
}

QList<ModelCompatibilityAssessment>
ModelCompatibilityEvaluator::evaluateAll(const QList<SentinelModelInfo> &models,
                                         const AiRuntimeSnapshot &hw) {
  QList<ModelCompatibilityAssessment> out;
  out.reserve(models.size());
  for (const auto &model : models) {
    out.append(evaluate(model, hw));
  }
  return out;
}

} // namespace RoControl
