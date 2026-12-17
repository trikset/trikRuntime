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

#include "cpuAlgorithmWorker.h"

#include <algorithm>
#include <utility>

#include <QsLog.h>

using namespace trikControl;

CpuAlgorithmWorker::CpuAlgorithmWorker(QSharedPointer<CameraManager> camera, QString port,
	trikHal::HardwareAbstractionInterface &hal, std::shared_ptr<VideoPreviewSink> previewSink,
	int previewBufferCount, QObject *parent)
	: VideoAlgorithmWorker(std::move(camera), std::move(port), hal, std::move(previewSink), previewBufferCount,
		  parent)
{
}

CpuAlgorithmWorker::~CpuAlgorithmWorker() = default;

bool CpuAlgorithmWorker::prepareOutputGeometry()
{
	const auto dstFormat = previewFormat(mStaged.width, mStaged.height);
	if (!dstFormat.isValid()) {
		return false;
	}

	mPreparedDstFormat = dstFormat;
	return true;
}

void CpuAlgorithmWorker::processPreparedFrame()
{
	auto work = acquireWorkBuffer(mPreparedDstFormat);
	if (!work.buffer) {
		return;
	}

	auto view = BgraFrameView {};
	if (!scalePreparedWithRga(*work.buffer, &view)) {
		return;
	}

	const auto writeSync = modifiesOutputFrame();

	if (!processFrame(view)) {
		work.buffer->syncEnd(writeSync);
		return;
	}

	auto overlay = OverlayResult {};
	if (work.isPreview) {
		overlay = buildOverlay(view);
	}

	work.buffer->syncEnd(writeSync);

	if (work.isPreview) {
		publishPreview(std::move(work.buffer), overlay);
	}
}

bool CpuAlgorithmWorker::scalePreparedWithRga(trikHal::FrameBuffer &dst, BgraFrameView *out)
{
	const auto &dstFormat = mPreparedDstFormat;
	if (dst.size() < dstFormat.byteSize()) {
		if (!mRgaErrorLogged) {
			QLOG_ERROR() << "CpuAlgorithmWorker: RGA output buffer too small on" << mPort << "("
				     << dst.size() << "<" << dstFormat.byteSize() << ")";
			mRgaErrorLogged = true;
		}
		return false;
	}

	const auto srcImage = trikHal::RgaImage {mScaleInput->fd(), mStaged.width, mStaged.height, mStaged.format,
		mStaged.stridePixels};
	const auto dstImage =
		trikHal::RgaImage {dst.fd(), static_cast<int>(dstFormat.width), static_cast<int>(dstFormat.height),
			trikHal::RgaFormat::Bgra8888, static_cast<int>(dstFormat.stride / bgraBytesPerPixel)};

	auto error = QString {};
	if (!mRga->process(srcImage, dstImage, &error)) {
		if (!mRgaErrorLogged) {
			QLOG_ERROR() << "CpuAlgorithmWorker: RGA process failed on" << mPort << ":" << error;
			mRgaErrorLogged = true;
		}
		return false;
	}

	dst.syncStart(false);

	out->data = static_cast<uint8_t *>(dst.data());
	out->width = static_cast<int>(dstFormat.width);
	out->height = static_cast<int>(dstFormat.height);
	out->stride = static_cast<int>(dstFormat.stride);
	return true;
}
