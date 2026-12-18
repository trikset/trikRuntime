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
#include <cstddef>
#include <memory>

#include <QtCore/QSharedPointer>
#include <QtCore/QString>
#include <QtCore/QThread>

#include <trikControl/videoPreviewSink.h>
#include <trikControl/videoPreviewTypes.h>
#include <trikControl/videoSensorStopFlags.h>
#include <trikHal/dmaHeapInterface.h>
#include <trikHal/frameBuffer.h>
#include <trikHal/frameFormat.h>
#include <trikHal/hardwareAbstractionInterface.h>
#include <trikHal/rgaInterface.h>
#include <trikKernel/videoUtils.h>

#include "cameraManager.h"

namespace trikControl {

/// Bytes per pixel in a BGRA8888 frame (B, G, R, X).
constexpr int bgraBytesPerPixel = 4;

/// Overlay produced by an algorithm after processing a frame.
struct OverlayResult {
	/// Drawing commands in preview-frame pixel coordinates.
	PreviewOverlay overlay;
	/// Version of @c overlay; consumers repaint only when it changes.
	quint32 generation = 0;
};

/// Writable buffer for one algorithm frame.
struct WorkBuffer {
	/// Pooled preview buffer or private scratch buffer; null on allocation
	/// failure.
	trikHal::FrameBufferPtr buffer;
	/// True when @c buffer came from the preview pool and may be published.
	bool isPreview = false;
};

/// Geometry and RGA format of the staged camera frame.
struct StagedFrame {
	int width = 0;
	int height = 0;
	int stridePixels = 0;
	trikHal::RgaFormat format = trikHal::RgaFormat::Unknown;
};

/// Common plumbing for camera-based video-algorithm workers.
///
/// This class owns everything a video sensor needs except the algorithm itself:
///
/// - the camera lifetime (`CameraManager::acquire()` / `release()` /
///   `stopStreaming()` / `abortFrameWaits()`);
/// - the worker thread and the capture loop (`start()` / `stop()` / `run()`);
/// - the RGA scaler and a staging dma-buf that holds the camera frame as an
///   RGA-readable input (`stageSource()`);
/// - the preview sink lifetime and publishing (`previewOn()`,
///   `acquirePreviewBuffer()`, `publishPreview()`).
///
/// A concrete worker implements prepareFrame() to copy/stage what it needs
/// from the camera frame and processPreparedFrame() to do the actual work. The
/// base loop owns every captured Frame and releases it after prepareFrame()
/// returns; derived workers must not call frame.release(). The base never
/// hardcodes a resolution or a pixel format for the algorithm.
///
/// @section threading Threading
///
/// `start()` / `stop()` are called from the control thread; `prepareFrame()`
/// and `processPreparedFrame()` run on the worker thread. Shared state that
/// readers poll (algorithm results) must be guarded by the concrete worker.
/// `mPreviewId` and the camera handle are only touched by start()/stop()
/// (control thread) and by the base.
///
/// @section preview Preview
///
/// The preview sink is optional: when `start(false)` is used no preview is
/// registered and `previewOn()` stays false, so derived workers skip all
/// preview work. When the preview is on, the derived worker acquires a pooled
/// BGRA frame, fills it (usually with the RGA) and calls publishPreview().
class VideoAlgorithmWorker : public QThread
{
	Q_OBJECT

public:
	/// @param camera shared camera manager (may be null for a headless worker);
	/// @param port camera port name (e.g. "usb-camera-1");
	/// @param hal hardware abstraction used to create RGA/DMA/preview backends;
	/// @param previewSink optional display sink; when null no preview can be shown;
	/// @param previewBufferCount number of pooled preview buffers to request.
	VideoAlgorithmWorker(QSharedPointer<CameraManager> camera, QString port,
		trikHal::HardwareAbstractionInterface &hal, std::shared_ptr<VideoPreviewSink> previewSink,
		int previewBufferCount = 4, QObject *parent = nullptr);
	~VideoAlgorithmWorker() override;

	/// Acquires the camera, activates the preview when @p showOnDisplay is true
	/// and starts the capture loop.
	///
	/// Does nothing until isReadyToStart() returns true and a camera manager is
	/// present. A second call while the loop is running is ignored.
	void start(bool showOnDisplay);

	/// Stops the capture loop and deactivates the preview.
	///
	/// @param flags StopNone keeps the camera streaming and acquired;
	///              StopStream stops streaming but keeps the device open for a
	///              quick re-acquire; StopAll (default) releases the camera.
	void stop(int flags = StopAll);

protected:
	/// True when the worker has everything it needs to start. The default is
	/// "RGA and DMA heap are available". Subclasses with extra prerequisites
	/// (for example a loaded model) override this.
	[[nodiscard]] virtual bool isReadyToStart() const;

	/// Validates and stages @p frame, then calls prepareOutputGeometry(). The
	/// base loop owns @p frame and releases it immediately after this returns,
	/// so implementations must not keep pointers or references into it. Returns
	/// false to skip processPreparedFrame() for this frame.
	bool prepareFrame(const Frame &frame);

	/// Validates the algorithm-specific output geometry for the frame just
	/// staged into mStaged and saves the state needed by
	/// processPreparedFrame(). Returns false to skip this frame.
	[[nodiscard]] virtual bool prepareOutputGeometry() = 0;

	/// Processes the state saved by prepareFrame(). Called on the worker thread
	/// only when prepareFrame() returned true; the camera frame is already
	/// released.
	virtual void processPreparedFrame() = 0;

	/// Called on the control thread right after the worker thread has stopped.
	/// Derived workers release any asynchronous resources (for example a leased
	/// NPU inference) here, because prepareFrame()/processPreparedFrame() no
	/// longer run.
	virtual void onStopped();

	/// Output format/size a preview frame should have for a source geometry.
	///
	/// The default clamps the source size to the display size and uses BGRA
	/// (`trikHal::PixelFormat::Bgra8888`) with a tightly packed stride.
	[[nodiscard]] virtual trikHal::FrameFormat previewFormat(int srcWidth, int srcHeight) const;

	/// Validates @p frame, maps its capture format for the RGA and copies it into
	/// mScaleInput. Saves the staged geometry in mStaged and logs invalid frame,
	/// unsupported format and staging failures once. Returns false when the
	/// frame cannot be staged.
	bool stageFrame(const Frame &frame);

	/// True when a preview is active and frames can be published.
	[[nodiscard]] bool previewOn() const;

	/// Acquires a writable pooled preview frame of @p format, or nullptr when
	/// preview is off or every pooled buffer is currently held by a consumer.
	trikHal::FrameBufferPtr acquirePreviewBuffer(trikHal::FrameFormat format);

	/// Returns a writable buffer of @p format: a pooled preview buffer when the
	/// preview is on and one is free, otherwise the reusable private scratch
	/// buffer. WorkBuffer::isPreview tells whether the result may be published.
	/// Returns a null buffer when no backing allocation is available.
	[[nodiscard]] WorkBuffer acquireWorkBuffer(trikHal::FrameFormat format);

	/// Publishes @p buffer as the newest preview frame with @p overlay.
	///
	/// The sink is latest-wins, so a slow display consumer only loses
	/// intermediate frames. No-op when preview is off.
	void publishPreview(trikHal::FrameBufferPtr buffer, const OverlayResult &overlay);

	void run() override;

	/// Camera manager shared with the camera device; may be null.
	QSharedPointer<CameraManager> mCamera;
	/// Camera port id resolved from mPort; -1 when the port is unknown.
	const int mPortId = -1;
	/// Camera port name.
	const QString mPort;

	/// Hardware backend used to create the RGA, DMA heap and preview buffers.
	trikHal::HardwareAbstractionInterface &mHal;
	/// Display sink; may be null.
	std::shared_ptr<VideoPreviewSink> mSink;

	/// RGA scaler/color converter.
	std::unique_ptr<trikHal::RgaInterface> mRga;
	/// DMA heap for the staging buffer and camera-independent allocations.
	std::unique_ptr<trikHal::DmaHeapInterface> mDmaHeap;
	/// Staging dma-buf that holds the current camera frame for the RGA.
	std::unique_ptr<trikHal::DmaBufferInterface> mScaleInput;
	/// Geometry and RGA format of the frame staged by stageFrame().
	StagedFrame mStaged;
	/// Private fallback buffer used when no pooled preview buffer is available.
	trikHal::FrameBufferPtr mScratch;

	/// Number of pooled preview buffers requested per acquirePreviewBuffer().
	const int mPreviewBufferCount;

	/// Opaque handle returned by VideoPreviewSink::openPreview(); valid only
	/// while mPreviewEnabled is true; -1 when no preview is registered.
	int mPreviewId = -1;
	/// True while a preview is registered with the sink.
	bool mPreviewEnabled = false;
	/// True while the camera is acquired.
	bool mCameraAcquired = false;
	/// True when the RGA and the DMA heap are usable.
	bool mAvailable = false;
	/// Guards the "RGA failure" log message so it is printed once.
	bool mRgaErrorLogged = false;
	/// Guards the "invalid frame geometry" log message so it is printed once.
	bool mGeometryWarned = false;

	/// Set to false by stop() to end the capture loop.
	std::atomic<bool> mRunning {false};
	/// Set to true by stop() to interrupt a blocking getFrame().
	std::atomic<bool> mAbort {false};
};

} // namespace trikControl
