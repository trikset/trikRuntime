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

#include <cstring>
#include <utility>

#include <QsLog.h>

using namespace trikControl;

namespace {

/// BGRA bytes per pixel, used to convert the preview line stride to pixels.
constexpr int previewBgraBytesPerPixel = 4;
/// In-flight contexts per model: one runs on the NPU while the others hide the
/// CPU staging/decode jitter. Frames are dropped when all are busy.
constexpr auto contextCount = 3;

/// IEEE-754 half -> float, for models that report FP16 outputs. Cold path only:
/// every production model reports INT8 outputs.
float halfToFloat(uint16_t h)
{
	const uint32_t sign = static_cast<uint32_t>(h & 0x8000u) << 16;
	uint32_t exp = (h >> 10) & 0x1fu;
	uint32_t mant = h & 0x3ffu;
	uint32_t bits;
	if (exp == 0) {
		if (mant == 0) {
			bits = sign;
		} else {
			exp = 127 - 15 + 1;
			while ((mant & 0x400u) == 0) {
				mant <<= 1;
				--exp;
			}
			mant &= 0x3ffu;
			bits = sign | (exp << 23) | (mant << 13);
		}
	} else if (exp == 31) {
		bits = sign | 0x7f800000u | (mant << 13);
	} else {
		bits = sign | ((exp - 15 + 127) << 23) | (mant << 13);
	}
	float out;
	std::memcpy(&out, &bits, sizeof(out));
	return out;
}

/// dst[i] = (src[i] - zp) * scale for signed int8 source. Written as a plain
/// loop on purpose: the compiler (GCC -O3) auto-vectorizes it to NEON, so there
/// is no hand-written intrinsic code here.
void dequantInt8(const int8_t *src, float *dst, int count, float scale, int32_t zeroPoint)
{
	for (auto i = 0; i < count; ++i) {
		dst[i] = static_cast<float>(static_cast<int32_t>(src[i]) - zeroPoint) * scale;
	}
}

/// dst[i] = (src[i] - zp) * scale for unsigned uint8 source.
void dequantUint8(const uint8_t *src, float *dst, int count, float scale, int32_t zeroPoint)
{
	for (auto i = 0; i < count; ++i) {
		dst[i] = static_cast<float>(static_cast<int32_t>(src[i]) - zeroPoint) * scale;
	}
}

/// dst[i] = halfToFloat(src[i]) for FP16 source.
void convertFloat16(const uint16_t *src, float *dst, int count)
{
	for (auto i = 0; i < count; ++i) {
		dst[i] = halfToFloat(src[i]);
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

bool NpuAlgorithmWorker::loadModel(const QString &modelPath, QString *error)
{
	mLoaded = mNpu.load(modelPath, contextCount, error);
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

OverlayResult NpuAlgorithmWorker::buildOverlay(const QSize &previewSize)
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

	for (int i = 0; i < views.size(); ++i) {
		const auto &view = views[i];
		auto out = view;

		// Float32 (or an empty/failed view) needs no conversion.
		if (view.type == trikHal::RknnDataType::Float32 || !view.data) {
			mFloatViews.append(out);
			continue;
		}

		const auto count = static_cast<int>(view.count);
		if (i >= mDequantScratch.size()) {
			mDequantScratch.resize(views.size());
		}
		auto &scratch = mDequantScratch[i];
		if (scratch.size() != count) {
			scratch.resize(count);
		}

		switch (view.type) {
		case trikHal::RknnDataType::Int8:
			dequantInt8(static_cast<const int8_t *>(view.data), scratch.data(), count, view.scale,
				view.zeroPoint);
			break;
		case trikHal::RknnDataType::Uint8:
			dequantUint8(static_cast<const uint8_t *>(view.data), scratch.data(), count, view.scale,
				view.zeroPoint);
			break;
		case trikHal::RknnDataType::Float16:
			convertFloat16(static_cast<const uint16_t *>(view.data), scratch.data(), count);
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

void NpuAlgorithmWorker::handleFrame(Frame &frame)
{
	const auto info = mCamera->info(mPortId);
	const auto &inputInfo = mNpu.inputInfo();
	auto srcWidth = uint32_t {0};
	auto srcHeight = uint32_t {0};
	auto srcStride = uint32_t {0};
	if (!frame.data() || !info.captureGeometry(frame.size(), &srcWidth, &srcHeight, &srcStride)) {
		if (!mGeometryWarned) {
			QLOG_ERROR() << "NpuAlgorithmWorker: invalid capture frame on" << mPort << "(" << frame.size()
				     << "bytes)";
			mGeometryWarned = true;
		}
		frame.release();
		return;
	}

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

	const auto format = rgaFormat(info.format);
	if (modelWidth <= 0 || modelHeight <= 0 || format == trikHal::RgaFormat::Unknown) {
		if (!mGeometryWarned) {
			QLOG_ERROR() << "NpuAlgorithmWorker: model input is not usable on" << mPort;
			mGeometryWarned = true;
		}
		frame.release();
		return;
	}

	// Reap anything the NPU finished while we waited for this frame; this runs
	// on the CPU in parallel with the current NPU job.
	reapCompleted();

	// Feed the NPU: if a context is free, stage and submit right away.
	auto *session = mNpu.acquire();
	if (!session) {
		// Every context is still busy; drop this frame (latest-frame policy).
		frame.release();
		return;
	}

	auto srcStridePixels = 0;
	if (!stageSource(frame, srcStride, srcHeight, info.format, &srcStridePixels)) {
		if (!mRgaErrorLogged) {
			QLOG_ERROR() << "NpuAlgorithmWorker: failed to stage the camera frame on" << mPort;
			mRgaErrorLogged = true;
		}
		mNpu.release(session);
		frame.release();
		return;
	}

	frame.release();

	const auto dstStride = inputInfo.wStride > 0 ? static_cast<int>(inputInfo.wStride) : modelWidth;
	const auto srcImage = trikHal::RgaImage {mScaleInput->fd(), static_cast<int>(srcWidth),
		static_cast<int>(srcHeight), format, srcStridePixels};
	const auto dstImage = trikHal::RgaImage {session->inputBufferFd(), modelWidth, modelHeight,
		trikHal::RgaFormat::Rgb888, dstStride};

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
		auto previewBuffer = acquirePreviewBufferFor(static_cast<int>(srcWidth), static_cast<int>(srcHeight));
		if (previewBuffer) {
			const auto &previewFormat = previewBuffer->format();
			const auto previewImage =
				trikHal::RgaImage {previewBuffer->fd(), static_cast<int>(previewFormat.width),
					static_cast<int>(previewFormat.height), trikHal::RgaFormat::Bgra8888,
					static_cast<int>(previewFormat.stride / previewBgraBytesPerPixel)};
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
