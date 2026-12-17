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

#include "rknnBackend.h"

namespace trikHal::trik {

/// RKNN inference context backed by an RknnBackend.
///
/// The default constructor uses the runtime backend when the real RKNN runtime
/// is built into this target (librknnrt.so is resolved through QLibrary), and
/// StubRknnBackend otherwise. A target image that does not ship librknnrt.so
/// still starts; createRknnSession() returns nullptr and the NPU is reported as
/// unavailable. The desktop stub returns a session whose load() fails.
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
	Q_DISABLE_COPY(TrikRknnSession)

public:
	TrikRknnSession();

	/// Creates a session over an injected backend (for example the stub backend
	/// used by the desktop HAL). The backend may be null.
	explicit TrikRknnSession(std::shared_ptr<RknnBackend> backend);

	~TrikRknnSession() override;

	/// True when the backend is present and librknnrt.so can be loaded with all
	/// required symbols resolved.
	[[nodiscard]] bool isAvailable() const;

	/// Loads @p modelPath (.rknn) and queries its input/output tensors.
	///
	/// Any previously loaded model is destroyed first, so the same session can
	/// be reused for another model. Only single-image-input models are accepted
	/// for now. Returns false on failure and logs the reason; in that case the
	/// session stays unloaded.
	bool load(const QString &modelPath) override;

	/// Description of the single image input as reported by the model.
	///
	/// The width/height come from the model itself (e.g. 224x224 or 640x640),
	/// together with the native element type, memory layout, tightly packed
	/// size, native buffer size with stride and row stride (wStride). The bound
	/// input dma-buf is always uint8 RGB NHWC; the worker uses these geometry
	/// fields to configure the RGA destination. The returned reference is only
	/// valid while the model is loaded.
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
	/// Returns false on failure and logs the reason.
	///
	/// @warning Do not replace this with rknn_run(non_block=1)/rknn_wait on
	/// RK3568: on RKNPU v0.9.8 / librknnrt 2.5.0 it wedges the NPU until reboot.
	/// Callers overlap CPU post-processing by calling this blocking run() from
	/// a dedicated thread.
	bool run() override;

	/// Output views of the last successful run(); empty before the first run.
	[[nodiscard]] const QVector<RknnOutputView> &views() const override;

	/// dma-buf descriptor of the NPU input buffer, or -1 when no model is loaded.
	[[nodiscard]] int inputBufferFd() const override;

	/// Creates a second context for the same model via `rknn_dup_context`
	/// (weights shared). Returns nullptr when duplication fails.
	std::unique_ptr<RknnSessionInterface> duplicate() override;

private:
	/// Owned RKNN context, tensor memory, cached metadata and output views.
	struct State;

	/// Queries the model tensors on @p state, allocates the input/output
	/// buffers and binds them. On failure the caller's State destroys everything.
	bool configure(State &state);

	/// RKNN backend shared with duplicate sessions; null when not built in.
	std::shared_ptr<RknnBackend> mBackend;

	/// Loaded session state; holds all RKNN resources via RAII.
	std::unique_ptr<State> mState;
};

} // namespace trikHal::trik
