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

#include "npuAlgorithmWorker.h"

#include <utility>

#include <QtCore/qfloat16.h>

#include <QsLog.h>

using namespace trikControl;

namespace {

/// In-flight contexts per model: one runs on the NPU while the others hide the
/// CPU staging/decode jitter. Frames are dropped when all are busy.
constexpr auto contextCount = 2;

/// dst[i] = (src[i] - zp) * scale. Written as a plain loop on purpose: the
/// compiler (GCC -O3) auto-vectorizes it to NEON, so there is no hand-written
/// intrinsic code here.
template<typename T>
void dequant(const T *src, float *dst, int count, float scale, int32_t zeroPoint)
{
	for (auto i = 0; i < count; ++i) {
		dst[i] = static_cast<float>(static_cast<int32_t>(src[i]) - zeroPoint) * scale;
	}
}

} // namespace

NpuAlgorithmWorker::NpuAlgorithmWorker(QSharedPointer<CameraManager> camera, QString port,
	trikHal::HardwareAbstractionInterface &hal, std::shared_ptr<VideoPreviewSink> previewSink,
	int previewBufferCount, QObject *parent)
	: VideoAlgorithmWorker(std::move(camera), std::move(port), hal, std::move(previewSink), previewBufferCount,
		  parent)
	, mNpu(hal)
{
}

NpuAlgorithmWorker::~NpuAlgorithmWorker()
{
	// Join the capture thread before draining: the worker thread owns the
	// in-flight contexts. stop() also calls onStopped(), which drains them while
	// the executor is still alive.
	stop(StopAll);
}

bool NpuAlgorithmWorker::loadModel(const QString &modelPath)
{
	mLoaded = mNpu.load(modelPath, contextCount);
	return mLoaded;
}

const trikHal::RknnTensorInfo &NpuAlgorithmWorker::modelInput() const
{
	return mNpu.inputInfo();
}

const QVector<trikHal::RknnTensorInfo> &NpuAlgorithmWorker::modelOutputs() const
{
	return mNpu.outputInfo();
}

bool NpuAlgorithmWorker::isReadyToStart() const
{
	return mAvailable && mLoaded;
}

OverlayResult NpuAlgorithmWorker::buildOverlay(QSize previewSize)
{
	Q_UNUSED(previewSize)
	return OverlayResult {};
}

void NpuAlgorithmWorker::onStopped()
{
	mNpu.drain();
}

void NpuAlgorithmWorker::prepareOutputs(const QVector<trikHal::RknnOutputView> &views)
{
	mFloatViews.clear();
	mFloatViews.reserve(views.size());
	if (mDequantScratch.size() < views.size()) {
		mDequantScratch.resize(views.size());
	}

	for (int i = 0; i < views.size(); ++i) {
		const auto &view = views[i];
		auto out = view;

		// Float32 (or an empty/failed view) needs no conversion.
		if (view.type == trikHal::RknnDataType::Float32 || !view.data) {
			mFloatViews.append(out);
			continue;
		}

		const auto count = static_cast<int>(view.count);
		auto &scratch = mDequantScratch[i];
		if (scratch.size() != count) {
			scratch.resize(count);
		}

		switch (view.type) {
		case trikHal::RknnDataType::Int8:
			dequant(static_cast<const int8_t *>(view.data), scratch.data(), count, view.scale,
				view.zeroPoint);
			break;
		case trikHal::RknnDataType::Uint8:
			dequant(static_cast<const uint8_t *>(view.data), scratch.data(), count, view.scale,
				view.zeroPoint);
			break;
		case trikHal::RknnDataType::Float16:
			qFloatFromFloat16(scratch.data(), static_cast<const qfloat16 *>(view.data), count);
			break;
		case trikHal::RknnDataType::Float32:
		default:
			mFloatViews.append(out);
			continue;
		}

		out.type = trikHal::RknnDataType::Float32;
		out.data = scratch.constData();
		out.size = static_cast<std::size_t>(count) * sizeof(float);
		out.scale = 1.0f;
		out.zeroPoint = 0;
		mFloatViews.append(out);
	}
}

void NpuAlgorithmWorker::reapCompleted()
{
	while (auto *session = mNpu.tryReap()) {
		prepareOutputs(session->views());
		processOutputs(mFloatViews);
		mNpu.release(session);
	}
}

bool NpuAlgorithmWorker::prepareOutputGeometry()
{
	const auto &inputInfo = mNpu.inputInfo();

	// The target geometry comes from the model, never hardcoded here.
	auto modelWidth = 0;
	auto modelHeight = 0;
	const auto &dims = inputInfo.dims;
	if (dims.size() >= 4) {
		if (inputInfo.layout == trikHal::RknnLayout::Nhwc) {
			modelHeight = static_cast<int>(dims[1]);
			modelWidth = static_cast<int>(dims[2]);
		} else {
			modelHeight = static_cast<int>(dims[2]);
			modelWidth = static_cast<int>(dims[3]);
		}
	}

	if (modelWidth <= 0 || modelHeight <= 0) {
		if (!mGeometryWarned) {
			QLOG_ERROR() << "NpuAlgorithmWorker: model input is not usable on" << mPort;
			mGeometryWarned = true;
		}
		return false;
	}

	mPreparedModelWidth = modelWidth;
	mPreparedModelHeight = modelHeight;
	mPreparedDstStride = inputInfo.wStride > 0 ? static_cast<int>(inputInfo.wStride) : modelWidth;
	return true;
}

void NpuAlgorithmWorker::processPreparedFrame()
{
	// Reap anything the NPU finished while we waited for this frame; this runs
	// on the CPU in parallel with the current NPU job.
	reapCompleted();

	// Feed the NPU: if a context is free, scale into it and submit right away.
	auto *session = mNpu.acquire();
	if (!session) {
		// Every context is still busy; drop this frame (latest-frame policy).
		return;
	}

	const auto srcImage = trikHal::RgaImage {mScaleInput->fd(), mStaged.width, mStaged.height, mStaged.format,
		mStaged.stridePixels};
	const auto dstImage = trikHal::RgaImage {session->inputBufferFd(), mPreparedModelWidth, mPreparedModelHeight,
		trikHal::RgaFormat::Rgb888, mPreparedDstStride};

	auto error = QString {};
	if (!mRga->process(srcImage, dstImage, &error)) {
		if (!mRgaErrorLogged) {
			QLOG_ERROR() << "NpuAlgorithmWorker: RGA process failed on" << mPort << ":" << error;
			mRgaErrorLogged = true;
		}
		mNpu.release(session);
		return;
	}

	// Hand the filled input to the NPU thread before any display work so
	// inference starts as soon as possible; the frame returns immediately.
	mNpu.submit(session);

	// Optional display pass: RGA again, this time into a BGRA preview buffer.
	// Runs after submit so it overlaps with the NPU; the NPU input is RGB888, so
	// the same buffer cannot be shown on screen.
	if (previewOn()) {
		auto previewBuffer = acquirePreviewBuffer(previewFormat(mStaged.width, mStaged.height));
		if (previewBuffer) {
			const auto &previewFormat = previewBuffer->format();
			const auto previewImage =
				trikHal::RgaImage {previewBuffer->fd(), static_cast<int>(previewFormat.width),
					static_cast<int>(previewFormat.height), trikHal::RgaFormat::Bgra8888,
					static_cast<int>(previewFormat.stride / bgraBytesPerPixel)};
			auto previewError = QString {};
			const auto previewOk = mRga->process(srcImage, previewImage, &previewError);
			if (previewOk) {
				const auto previewSize = QSize(static_cast<int>(previewFormat.width),
					static_cast<int>(previewFormat.height));
				publishPreview(std::move(previewBuffer), buildOverlay(previewSize));
			} else {
				QLOG_WARN()
					<< "NpuAlgorithmWorker: RGA preview failed on" << mPort << ":" << previewError;
			}
		}
	}
}
