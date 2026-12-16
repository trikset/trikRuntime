/* Copyright 2026 CyberTech Labs Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License. */

#pragma once

#include <atomic>
#include <memory>

#include <QtCore/QMutex>
#include <QtCore/QSize>
#include <QtCore/QStringList>
#include <QtCore/QVariantList>
#include <QtCore/QVector>

#include "detection/detectionDecoder.h"
#include "detection/detectionTypes.h"
#include "npuAlgorithmWorker.h"

namespace trikControl {

/// Continuous object detection on the NPU.
///
/// The worker consumes camera frames through NpuAlgorithmWorker and delegates
/// model-specific post-processing to a DetectionDecoder. The latest detections
/// are exposed through a thread-safe API and can be drawn over the preview.
///
/// The model and labels are runtime values: call loadDetector() before start(),
/// or load again to swap the model (the sensor is restarted when it was
/// running). The output format is an explicit contract passed by the caller.
class DetectionSensorWorker : public NpuAlgorithmWorker
{
public:
	DetectionSensorWorker(QSharedPointer<CameraManager> camera, QString port,
		trikHal::HardwareAbstractionInterface &hal, std::shared_ptr<VideoPreviewSink> previewSink,
		int previewBufferCount = 4, QObject *parent = nullptr);

	/// Loads or replaces the detection model and its labels.
	///
	/// Must be called while the worker is not running. @p modelPath and
	/// @p labelsPath are resolved with resolvePath(); when @p labelsPath is
	/// empty, labels.txt next to the resolved model is used. Returns false and
	/// fills @p error when the model cannot be loaded or the format does not
	/// match the model output signature.
	bool loadDetector(const QString &modelPath, const QString &labelsPath, DetectionModelFormat format,
		QString *error);

	/// Latest detected objects as API maps with labels and source-frame boxes.
	QVariantList detections() const;

	/// Number of objects in the latest result.
	int objectCount() const;

	/// Enables or disables the bounding-box overlay on the preview.
	void showBoxes(bool show);

	/// Hides the bounding-box overlay.
	void hideBoxes();

protected:
	/// Runs the decoder on the NPU output views and publishes the latest result.
	void processOutputs(const QVector<trikHal::RknnOutputView> &outputs) override;

	/// Draws the latest detections over the preview frame.
	OverlayResult buildOverlay(const QSize &previewSize) override;

private:
	/// Loads labels from @p labelsPath, or from labels.txt next to
	/// @p modelPath when @p labelsPath is empty.
	void loadLabels(const QString &modelPath, const QString &labelsPath);

	/// Human-readable label for @p index, or its decimal form when the index is
	/// outside mLabels.
	QString labelFor(int index) const;

	/// Resolves a model/labels path like playSound resolves media paths.
	QString resolvePath(const QString &path) const;

	/// Model input size in pixels, extracted from the model metadata.
	QSize modelInputSize() const;

	/// Source camera frame size, falling back to the configured port size.
	QSize sourceSize() const;

	/// Takes a copy of the latest detections for readers outside the worker.
	DetectionList snapshot() const;

	/// Advances the overlay generation, skipping the reserved zero value.
	quint32 nextOverlayGeneration();

	/// Returns an empty overlay that clears the previous one.
	OverlayResult clearedOverlay();

	/// Model and its post-processing; valid only while loaded.
	std::unique_ptr<DetectionDecoder> mDecoder;

	/// Class names loaded from the labels file.
	QStringList mLabels;

	/// Guards mDetections between the worker thread and readers.
	mutable QMutex mResultLock;

	/// Latest detections in model input coordinates.
	DetectionList mDetections;

	/// Set after a decode failure has been logged once for the current model.
	bool mDecodeErrorLogged = false;

	/// Whether the bounding-box overlay is requested.
	std::atomic<bool> mShowBoxes {false};

	/// True while an overlay is (or just was) visible.
	bool mOverlayVisible = false;

	/// Overlay generation counter; zero means "no overlay".
	quint32 mOverlayGeneration = 0;

	/// Detections and preview size the cached overlay was built from. The
	/// overlay is rebuilt every preview frame unless these are unchanged, in
	/// which case the cached overlay (and its generation) is reused so the
	/// consumer does not re-upload identical drawing commands.
	DetectionList mOverlayDetections;
	QSize mOverlaySize;

	/// Cached overlay for the last built detections/size.
	OverlayResult mOverlayCache;
};

} // namespace trikControl
