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

#include <QString>
#include <QVector>
#include <QtGlobal>

#include "trikHal/trikHalDeclSpec.h"

namespace trikHal {

/// Element data type of a model tensor, mirroring the RKNN tensor types.
enum class RknnDataType { Uint8, Int8, Float16, Float32 };

/// Memory layout of a tensor: NCHW (channel-first) or NHWC (channel-last).
enum class RknnLayout { Nchw, Nhwc };

/// Minimal description of one model tensor, as reported by the RKNN runtime.
struct RknnTensorInfo {
	/// Tensor shape, e.g. [1, 224, 224, 3] for a NHWC image input.
	QVector<uint32_t> dims;
	/// Memory layout; selects how dims map to width/height/channels.
	RknnLayout layout = RknnLayout::Nhwc;
	/// Native element type of the model tensor.
	RknnDataType type = RknnDataType::Uint8;
	/// Tightly packed size in bytes.
	std::size_t size = 0;
	/// Real buffer size including row alignment/padding, for DMA / zero-copy.
	std::size_t sizeWithStride = 0;
	/// Row stride in elements (width rounded up to the hardware alignment).
	uint32_t wStride = 0;
};

/// Borrowed view of one output tensor.
///
/// @c data points directly into the session's NPU output buffer in its native
/// element type (@c type), so it is valid only until the next run()/load(). The
/// caller must consume the data before running again. For quantized outputs use
/// @c scale/@c zeroPoint to convert to real values: `real = (value - zp) *
/// scale`.
struct RknnOutputView {
	int index = 0;
	RknnDataType type = RknnDataType::Float32;
	const void *data = nullptr;
	std::size_t size = 0; ///< Size in bytes.
	std::size_t count = 0; ///< Number of elements.
	/// Affine dequantization parameters of a quantized tensor (ignored for
	/// float types).
	float scale = 1.0f;
	int32_t zeroPoint = 0;
};

/// One RKNN inference context owning a loaded .rknn model.
///
/// The session is task-agnostic: it exposes the model input/output tensor
/// descriptions and a single synchronous run() over a uint8 RGB NHWC buffer.
/// Task-specific post-processing (argmax for classification, box decoding and
/// NMS for detection, ...) is done by the caller.
///
/// Thread-safety: a context must not run() on two threads at once. Separate
/// contexts (including duplicate()) are independent and may run concurrently.
class TRIKHAL_EXPORT RknnSessionInterface
{
	Q_DISABLE_COPY(RknnSessionInterface)

public:
	RknnSessionInterface() = default;

	virtual ~RknnSessionInterface() = default;

	/// Loads a .rknn model. Returns false on failure and logs the reason.
	virtual bool load(const QString &modelPath) = 0;

	/// Description of the single image input (width/height come from the model).
	[[nodiscard]] virtual const RknnTensorInfo &input() const = 0;

	/// Descriptions of the model outputs (one or more tensors).
	[[nodiscard]] virtual const QVector<RknnTensorInfo> &outputs() const = 0;

	/// Runs the loaded model synchronously (blocking) on the calling thread,
	/// using the session-owned input buffer.
	///
	/// The producer (for example the RGA scaler) must first write one uint8 RGB
	/// NHWC image into the buffer returned by inputBufferFd(), using the geometry
	/// from input(). This call is zero-copy on the input side and reads outputs
	/// directly from preallocated NPU buffers.
	///
	/// Outputs are exposed in their native type via views() (INT8 quantized for
	/// the production models), so the runtime does no per-run float conversion;
	/// the caller dequantizes while consuming. Returns false on failure and
	/// logs the reason.
	virtual bool run() = 0;

	/// Output views of the last successful run(); empty before the first run.
	///
	/// The views point into the session output buffers (native element type) and
	/// stay valid only until the next run()/load().
	[[nodiscard]] virtual const QVector<RknnOutputView> &views() const = 0;

	/// dma-buf descriptor of the NPU input buffer (uint8 RGB NHWC).
	///
	/// Pass it to the RGA (or another producer) as the destination, then call
	/// run(). The buffer is sized for one uint8 RGB NHWC image with the geometry
	/// from input(), regardless of the model's native input type. Returns -1 when
	/// no model is loaded.
	[[nodiscard]] virtual int inputBufferFd() const = 0;

	/// Creates another session for the same loaded model, sharing its weights
	/// (RKNN `rknn_dup_context`). The duplicate owns independent input/output
	/// buffers so several inferences can be in flight. Returns nullptr when the
	/// backend cannot duplicate (the caller then falls back to a separate
	/// load).
	virtual std::unique_ptr<RknnSessionInterface> duplicate() = 0;
};

} // namespace trikHal
