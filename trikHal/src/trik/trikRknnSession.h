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
#include <cstdint>
#include <memory>

#include <QVector>

#include <trikHal/rknnSessionInterface.h>

// The RKNN API header must be available at build time (for example from the
// Rockchip SDK). The runtime library itself is loaded dynamically in
// trikRknnSession.cpp and is not linked into trikHal.
#include "rknn_api.h"

namespace trikHal {
namespace trik {

struct RknnApi;

/// RKNN inference context backed by librknnrt, loaded dynamically at runtime.
///
/// The class does not link against librknnrt: the library is resolved with
/// QLibrary when the first session is created. A target image that does not
/// ship librknnrt.so still starts; createRknnSession() returns nullptr and the
/// NPU is reported as unavailable.
///
/// Owns one rknn_context for a single loaded .rknn model. Typical lifetime:
/// load() once, then run() as often as needed, then the destructor destroys the
/// context. The class is not internally serialized: callers must not call
/// run() concurrently on the same instance, but separate instances (including
/// duplicate() of one model) may run concurrently.
///
/// The session is task-agnostic. It only moves tensors in and out of the NPU;
/// classification/detection/... post-processing is done by the caller.
class TrikRknnSession : public RknnSessionInterface
{
public:
	TrikRknnSession();
	~TrikRknnSession() override;

	/// True when librknnrt.so can be loaded and all required symbols resolve.
	bool isAvailable() const;

	/// Loads @p modelPath (.rknn) and queries its input/output tensors.
	///
	/// Any previously loaded model is destroyed first, so the same session can
	/// be reused for another model. Only single-image-input models are accepted
	/// for now. Returns false and fills @p error (when non-null) on failure; in
	/// that case the session stays unloaded.
	bool load(const QString &modelPath, QString *error) override;

	/// Description of the single image input as reported by the model.
	///
	/// The width/height come from the model itself (e.g. 224x224 or 640x640),
	/// together with the native element type, memory layout, tightly packed
	/// size, DMA buffer size (sizeWithStride) and row stride (wStride). This is
	/// what a video worker uses to configure the RGA destination and the input
	/// dma-buf. The returned reference is only valid while the model is loaded.
	[[nodiscard]] const RknnTensorInfo &input() const override;

	/// Descriptions of the model outputs (one or more tensors).
	///
	/// Same lifetime rules as input(). The count and shapes depend on the model
	/// (e.g. a single [1, 1000] vector for classification, several tensors for
	/// detection).
	[[nodiscard]] const QVector<RknnTensorInfo> &outputs() const override;

	/// Runs inference synchronously on the calling thread.
	///
	/// The producer (RGA, via inputBufferFd()) must have written one uint8 RGB
	/// NHWC image, sized by input(). This is zero-copy on the input side;
	/// outputs are read straight from preallocated NPU buffers in their native
	/// (quantized) type to keep rknn_run cheap. This call blocks until the NPU
	/// finishes, so a worker that wants to overlap CPU post-processing with the
	/// NPU must run() on a separate thread and dequantize in views() while the
	/// NPU runs the next frame.
	///
	/// On success views() returns one borrowed view per output tensor in its
	/// native type (with scale/zeroPoint), valid until the next run()/load().
	/// Returns false and fills @p error on failure.
	bool run(QString *error) override;

	/// Output views of the last successful run(); empty before the first run.
	[[nodiscard]] const QVector<RknnOutputView> &views() const override;

	/// dma-buf descriptor of the NPU input buffer, or -1 when no model is loaded.
	[[nodiscard]] int inputBufferFd() const override;

	/// Creates a second context for the same model via `rknn_dup_context`
	/// (weights shared). Returns nullptr when the runtime does not export the
	/// symbol or duplication fails.
	std::unique_ptr<RknnSessionInterface> duplicate() override;

private:
	/// Loads librknnrt.so and resolves the RKNN entry points on first use.
	bool ensureApi(QString *error) const;

	/// Queries the model tensors on @c mCtx, allocates the input/output
	/// buffers and binds them. Shared by load() and duplicate().
	bool configure(QString *error);

	/// Destroys the RKNN context (if any) and resets all cached model data.
	void reset();

	/// Dynamically loaded RKNN runtime; null until the first lookup.
	mutable std::unique_ptr<RknnApi> mApi;

	/// librknnrt context; 0 when no model is loaded.
	rknn_context mCtx = 0;
	/// True only between a successful load() and reset()/destruction.
	bool mLoaded = false;
	/// Cached input tensor description of the loaded model.
	RknnTensorInfo mInput;
	/// Cached output tensor descriptions of the loaded model.
	QVector<RknnTensorInfo> mOutputs;

	/// Input tensor attributes (forced to uint8 NHWC) bound to mInputMem.
	rknn_tensor_attr mInputAttr {};
	/// NPU input buffer written by RGA/CPU and consumed by the model.
	rknn_tensor_mem *mInputMem = nullptr;
	/// Output tensor attributes, each forced to float32.
	QVector<rknn_tensor_attr> mOutputAttrs;
	/// Preallocated NPU output buffers, read directly after each run.
	QVector<rknn_tensor_mem *> mOutputMems;
	/// Borrowed views into mOutputMems, refreshed by every run().
	QVector<RknnOutputView> mViews;
};

} // namespace trik
} // namespace trikHal
