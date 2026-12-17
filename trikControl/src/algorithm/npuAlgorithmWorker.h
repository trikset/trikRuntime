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

#include <cstddef>
#include <memory>

#include <QtCore/QSize>
#include <QtCore/QVector>

#include <trikHal/rknnSessionInterface.h>

#include "npuExecutor.h"
#include "videoAlgorithmWorker.h"

namespace trikControl {

/// Common NPU video-algorithm worker, built on VideoAlgorithmWorker.
///
/// The base owns the camera, capture loop, RGA staging and preview publishing.
/// This worker adds an NpuExecutor and the following per-frame pipeline:
///
/// 1. prepareFrame() reads the model input geometry from the executor and stages
///    the camera frame into the base staging buffer;
/// 2. the base loop releases the camera frame, then processPreparedFrame()
///    reaps finished outputs and acquires a free context;
/// 3. the RGA scales the staged camera frame into RGB888 directly into the
///    context's input dma-buf (zero-copy);
/// 4. the context is submitted to the NPU thread, so the CPU decodes the
///    previous inference while the NPU runs the new one;
/// 5. the preview (when on) is a second RGA pass into a pooled BGRA buffer;
/// 6. processOutputs() receives the finished views on the next frame.
///
/// The target resolution is never hardcoded: it comes from the loaded model,
/// which is what makes the worker reusable for MobileNet, YOLO, etc.
///
/// @section threading Threading
///
/// loadModel() must be called once before start(). prepareFrame() and
/// processPreparedFrame() run on the worker thread; processOutputs() must
/// consume the views before returning (they are valid until that context runs
/// again).
class NpuAlgorithmWorker : public VideoAlgorithmWorker
{
	Q_OBJECT

public:
	NpuAlgorithmWorker(QSharedPointer<CameraManager> camera, QString port,
		trikHal::HardwareAbstractionInterface &hal, std::shared_ptr<VideoPreviewSink> previewSink,
		int previewBufferCount = 4, QObject *parent = nullptr);
	~NpuAlgorithmWorker() override;

	/// Loads the .rknn model. Must be called before start().
	///
	/// The model is queried immediately: its input geometry is cached and used
	/// to program the RGA on every frame. Returns false on failure, in which
	/// case the worker stays not-ready; the failing layer logs the reason.
	bool loadModel(const QString &modelPath);

	/// Model input geometry as reported by the loaded model. Only meaningful
	/// after a successful loadModel().
	[[nodiscard]] const trikHal::RknnTensorInfo &modelInput() const;

protected:
	/// VideoAlgorithmWorker hook: validates the model geometry and saves the
	/// input/destination strides needed by processPreparedFrame().
	bool prepareOutputGeometry() override;

	/// VideoAlgorithmWorker hook: reaps finished outputs, runs the RGA->NPU
	/// pipeline and publishes the optional display pass.
	void processPreparedFrame() override;

	/// Processes the NPU output views after a successful inference.
	///
	/// Views point into the context's output buffers (float32) and are valid only
	/// for the duration of this call. Classification/detection post-processing
	/// (argmax, DFL decode, NMS, ...) belongs here.
	virtual void processOutputs(const QVector<trikHal::RknnOutputView> &outputs) = 0;

	/// Overlay drawn on top of the preview, in @p previewSize pixel coordinates.
	///
	/// Called on the worker thread when the preview is on (never when it is
	/// off). The default returns an empty overlay (video-only). Derived workers
	/// use it for on-screen diagnostics such as top-k labels or boxes.
	virtual OverlayResult buildOverlay(QSize previewSize);

	/// Output tensor descriptions of the loaded model.
	[[nodiscard]] const QVector<trikHal::RknnTensorInfo> &modelOutputs() const;

	/// Ready only when the base resources and a loaded model are all present.
	[[nodiscard]] bool isReadyToStart() const override;

private:
	/// Decodes, without blocking, every finished context the executor has.
	void reapCompleted();

	/// Converts native (INT8/UINT8/FP16/Float32) output views into reusable
	/// float buffers and fills mFloatViews, so processOutputs() always sees
	/// float32. Runs on the worker thread, overlapped with the NPU run of the
	/// next frame.
	void prepareOutputs(const QVector<trikHal::RknnOutputView> &views);

	/// Drains in-flight inferences on stop so the model can be destroyed.
	void onStopped() override;

	/// NPU executor (own thread; serializes rknn_run and overlaps CPU decode).
	NpuExecutor mNpu;

	/// Reusable per-output float scratch and the float views handed to
	/// processOutputs(); the NPU reports native (quantized) outputs, so they are
	/// dequantized here on the worker thread while the NPU runs the next frame.
	QVector<QVector<float>> mDequantScratch;
	QVector<trikHal::RknnOutputView> mFloatViews;

	/// True after a successful loadModel().
	bool mLoaded = false;

	/// Model input geometry and RGA destination stride for the prepared frame.
	int mPreparedModelWidth = 0;
	int mPreparedModelHeight = 0;
	int mPreparedDstStride = 0;
};

} // namespace trikControl
