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

#include <cstdint>
#include <memory>

#include <trikHal/frameFormat.h>

#include "videoAlgorithmWorker.h"

namespace trikControl {

/// A scaled BGRA frame handed to the algorithm.
struct BgraFrameView {
	/// First byte of the top-left pixel.
	uint8_t *data = nullptr;
	int width = 0;
	int height = 0;
	/// Bytes per row (may be larger than width * 4).
	int stride = 0;
};

/// CPU video-algorithm worker, built on VideoAlgorithmWorker.
///
/// Adds a raster algorithm on top of the shared capture/RGA/preview plumbing:
///
/// 1. prepareFrame() validates the capture geometry, stages the camera frame
///    and saves the destination format and source geometry;
/// 2. processPreparedFrame() obtains a work buffer via acquireWorkBuffer(),
///    scales the staged frame into it and runs the algorithm;
/// 3. processFrame() runs the algorithm on the scaled BGRA frame;
/// 4. buildOverlay() optionally produces drawing commands for the preview;
/// 5. the frame is published to the preview sink.
///
/// A concrete sensor (color/line/object) only implements processFrame(),
/// buildOverlay(), and optionally modifiesOutputFrame().
///
/// @section threading Threading
///
/// processFrame() and buildOverlay() run on the worker thread; results that are
/// read from the control thread must be guarded by the concrete worker.
class CpuAlgorithmWorker : public VideoAlgorithmWorker
{
	Q_OBJECT

public:
	CpuAlgorithmWorker(QSharedPointer<CameraManager> camera, QString port,
		trikHal::HardwareAbstractionInterface &hal, std::shared_ptr<VideoPreviewSink> previewSink,
		int previewBufferCount = 4, QObject *parent = nullptr);
	~CpuAlgorithmWorker() override;

protected:
	/// Whether processFrame() may write into the frame buffer. When true the
	/// buffer is flushed for the display after processFrame().
	[[nodiscard]] virtual bool modifiesOutputFrame() const
	{
		return false;
	}

	/// Runs the algorithm on the scaled BGRA frame.
	///
	/// Returning false skips the overlay build and the preview publish for this
	/// frame (the buffer is still synced and recycled).
	virtual bool processFrame(const BgraFrameView &frame) = 0;

	/// Builds the preview overlay after a successful processFrame().
	virtual OverlayResult buildOverlay(const BgraFrameView &frame) = 0;

	/// VideoAlgorithmWorker hook: chooses and validates the RGA destination
	/// format for the staged frame.
	bool prepareOutputGeometry() override;

	/// VideoAlgorithmWorker hook: scales the staged frame and drives the
	/// algorithm/preview steps described in the class documentation.
	void processPreparedFrame() override;

private:
	/// Scales and color-converts the staged camera frame into @p dst with the
	/// RGA and fills @p out with a view of the result.
	bool scalePreparedWithRga(trikHal::FrameBuffer &dst, BgraFrameView *out);

	/// Destination format requested from the RGA for the prepared frame.
	trikHal::FrameFormat mPreparedDstFormat;
};

} // namespace trikControl
