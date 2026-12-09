#include "modelcompatibility.h"

#include "airuntimecenter.h"

#include <QJsonArray>
#include <algorithm>
#include <cmath>

namespace RoControl {

namespace {

QJsonArray toJsonArray(const QStringList &items) {
  QJsonArray out;
  for (const auto &item : items) {
    out.append(item);
  }
  return out;
}

bool hasUsableGpuRuntime(const AiRuntimeSnapshot &hw) {
  for (const auto &rt : hw.runtimes) {
    if (rt.category == QStringLiteral("gpu_compute") &&
        (rt.status == QStringLiteral("available") ||
         rt.status == QStringLiteral("verified_ready"))) {
      return true;
    }
  }
  return false;
}

bool hasUsableCpuRuntime(const AiRuntimeSnapshot &hw) {
  for (const auto &rt : hw.runtimes) {
    if (rt.id == QStringLiteral("cpu_fallback") &&
        (rt.status == QStringLiteral("available") ||
         rt.status == QStringLiteral("verified_ready"))) {
      return true;
    }
  }
  return hw.memory.valid && hw.memory.availableRamMiB > 0;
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
      {QStringLiteral("recommendedExecution"), recommendedExecution},
      {QStringLiteral("targetGpuLabel"), targetGpuLabel},
      {QStringLiteral("largestSingleGpuVramMiB"), largestSingleGpuVramMiB},
      {QStringLiteral("availableRamMiB"), availableRamMiB},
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
  out.availableRamMiB = hw.memory.valid ? hw.memory.availableRamMiB : 0;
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
        "GPUs; assessment uses the single largest dedicated GPU."));
  }

  // Find single largest dedicated GPU VRAM (never sum across GPUs).
  bool usedTotalVramFallback = false;
  for (const auto &gpu : hw.gpus) {
    if (gpu.memoryKind != QStringLiteral("dedicated") &&
        !gpu.dedicatedVramKnown) {
      continue;
    }
    qint64 candidateMiB = 0;
    bool fellBackToTotal = false;
    if (gpu.dedicatedVramAvailableMiB > 0) {
      candidateMiB = gpu.dedicatedVramAvailableMiB;
    } else if (gpu.dedicatedVramTotalMiB > 0) {
      candidateMiB = gpu.dedicatedVramTotalMiB;
      fellBackToTotal = true;
    }
    if (candidateMiB > out.largestSingleGpuVramMiB) {
      out.largestSingleGpuVramMiB = candidateMiB;
      out.targetGpuLabel =
          gpu.model.isEmpty() ? gpu.vendor : gpu.model;
      usedTotalVramFallback = fellBackToTotal;
    }
  }

  if (usedTotalVramFallback && out.largestSingleGpuVramMiB > 0) {
    out.caveats.append(QStringLiteral(
        "Free VRAM was unavailable; single-GPU total dedicated VRAM was used "
        "as an upper bound."));
  }

  // Compute model file size and conservative working memory estimate.
  if (model.sizeBytes > 0) {
    out.modelFileSizeMiB =
        std::max<qint64>(1, (model.sizeBytes + (1024LL * 1024LL - 1)) /
                                (1024LL * 1024LL));
    // Conservative estimate: file size + max(512 MiB, 25% of file size) for
    // KV cache, context window, and runtime workspace.
    const qint64 overheadMiB =
        std::max<qint64>(512, static_cast<qint64>(std::ceil(
                                  out.modelFileSizeMiB * 0.25)));
    out.estimatedWorkingMemoryMiB = out.modelFileSizeMiB + overheadMiB;
  } else {
    out.compatibilityTier = QStringLiteral("unknown");
    out.recommendedExecution = QStringLiteral("unknown");
    out.reasons.append(QStringLiteral(
        "Sentinel model metadata did not report model size; memory fit cannot "
        "be estimated."));
    return out;
  }

  const bool gpuRuntimeReady = hasUsableGpuRuntime(hw);
  const bool cpuRuntimeReady = hasUsableCpuRuntime(hw);

  if (gpuRuntimeReady && out.largestSingleGpuVramMiB > 0) {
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
        out.availableRamMiB >= out.estimatedWorkingMemoryMiB) {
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
  } else if (out.largestSingleGpuVramMiB > 0 && !gpuRuntimeReady) {
    out.reasons.append(QStringLiteral(
        "Dedicated GPU VRAM was detected, but no compatible GPU compute "
        "runtime is currently available."));
  }

  if (cpuRuntimeReady && out.availableRamMiB >= out.estimatedWorkingMemoryMiB) {
    out.compatibilityTier = QStringLiteral("cpu_fallback_only");
    out.recommendedExecution = QStringLiteral("cpu_fallback");
    out.reasons.append(
        QStringLiteral("Estimated working memory (%1 MiB) fits in available "
                       "system RAM (%2 MiB) for CPU fallback execution.")
            .arg(out.estimatedWorkingMemoryMiB)
            .arg(out.availableRamMiB));
    return out;
  }

  if (out.availableRamMiB > 0 || out.largestSingleGpuVramMiB > 0) {
    out.compatibilityTier = QStringLiteral("insufficient_memory");
    out.recommendedExecution = QStringLiteral("insufficient");
    out.reasons.append(
        QStringLiteral("Estimated working memory (%1 MiB) exceeds single GPU "
                       "VRAM (%2 MiB) and available RAM (%3 MiB).")
            .arg(out.estimatedWorkingMemoryMiB)
            .arg(out.largestSingleGpuVramMiB)
            .arg(out.availableRamMiB));
    return out;
  }

  out.compatibilityTier = QStringLiteral("unknown");
  out.recommendedExecution = QStringLiteral("unknown");
  out.reasons.append(QStringLiteral(
      "System RAM and GPU VRAM measurements are unavailable."));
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
