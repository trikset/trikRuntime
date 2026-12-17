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

#include <QtCore/QString>

#include <trikHal/rknnSessionInterface.h>

namespace trikHal::trik {

/// Backend-neutral tensor attributes exchanged with the RKNN runtime.
///
/// Extends the public tensor metadata with the RKNN io-binding and
/// quantization fields needed by the runtime adapter.
struct RknnBackendTensorAttr {
	/// Static tensor metadata (dims, layout, type, size and strides).
	RknnTensorInfo info;
	uint32_t index = 0;
	uint32_t nElems = 0;
	int32_t zeroPoint = 0;
	float scale = 1.0f;
	uint8_t passThrough = 0;
};

/// Backend-owned tensor memory descriptor.
struct RknnBackendMem {
	void *virtAddr = nullptr;
	int fd = -1;
	/// Backend-private handle used to destroy/sync/bind the memory.
	void *handle = nullptr;
};

/// Direction of a cache sync between CPU and NPU.
enum class RknnBackendSync { ToDevice, FromDevice };

/// Low-level RKNN API seam used by TrikRknnSession.
///
/// Production implementation wraps librknnrt.so loaded at runtime with QLibrary;
/// alternative implementations can be injected into TrikRknnSession.
///
/// Implementations are shared by duplicate sessions; individual methods must
/// only touch state private to the given context (except lazy library loading,
/// which is idempotent).
class RknnBackend
{
	Q_DISABLE_COPY(RknnBackend)

public:
	RknnBackend() = default;

	virtual ~RknnBackend() = default;

	/// Loads the RKNN runtime library. Idempotent. Returns false and logs the
	/// reason on failure.
	virtual bool load() = 0;

	/// Creates an RKNN context for the model at @p modelPath.
	virtual bool init(const QString &modelPath, uint64_t *context) = 0;

	/// Destroys an RKNN context.
	virtual void destroy(uint64_t context) = 0;

	/// Queries the number of model inputs and outputs.
	virtual bool queryIoCount(uint64_t context, uint32_t *inputs, uint32_t *outputs) = 0;

	/// Queries input tensor attributes at @p index.
	virtual bool queryInputAttr(uint64_t context, uint32_t index, RknnBackendTensorAttr *attr) = 0;

	/// Queries output tensor attributes at @p index.
	virtual bool queryOutputAttr(uint64_t context, uint32_t index, RknnBackendTensorAttr *attr) = 0;

	/// Allocates NPU-visible tensor memory.
	virtual bool createMem(uint64_t context, std::size_t bytes, RknnBackendMem *mem) = 0;

	/// Releases memory created by createMem().
	virtual void destroyMem(uint64_t context, const RknnBackendMem &mem) = 0;

	/// Binds @p mem to input/output tensor described by @p attr.
	virtual bool setIoMem(uint64_t context, const RknnBackendMem &mem, const RknnBackendTensorAttr &attr) = 0;

	/// Flushes caches between CPU and NPU for @p mem.
	virtual void memSync(uint64_t context, const RknnBackendMem &mem, RknnBackendSync sync) = 0;

	/// Runs the model synchronously, blocking until completion.
	virtual bool run(uint64_t context) = 0;

	/// Duplicates @p source context sharing model weights. Returns false when
	/// duplication fails.
	virtual bool dupContext(uint64_t source, uint64_t *duplicate) = 0;
};

/// Creates the runtime-library RKNN backend on target builds, or the stub
/// backend when the real RKNN runtime is not built into this target.
std::shared_ptr<RknnBackend> createRknnBackendLibrary();

} // namespace trikHal::trik
