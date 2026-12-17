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

#include <QtCore/QString>

#include "trik/rknnBackend.h"

namespace trikHal::stub {

/// Stub RKNN backend for builds without the NPU runtime.
///
/// Fallible calls fail with "NPU is not available in this build"; teardown and
/// sync calls are no-ops. Subclasses can override individual calls.
class StubRknnBackend : public trikHal::trik::RknnBackend
{
	Q_DISABLE_COPY(StubRknnBackend)

public:
	StubRknnBackend() = default;

	bool load() override;
	bool init(const QString &modelPath, uint64_t *context) override;
	void destroy(uint64_t context) override;
	bool queryIoCount(uint64_t context, uint32_t *inputs, uint32_t *outputs) override;
	bool queryInputAttr(uint64_t context, uint32_t index, trikHal::trik::RknnBackendTensorAttr *attr) override;
	bool queryOutputAttr(uint64_t context, uint32_t index, trikHal::trik::RknnBackendTensorAttr *attr) override;
	bool createMem(uint64_t context, std::size_t bytes, trikHal::trik::RknnBackendMem *mem) override;
	void destroyMem(uint64_t context, const trikHal::trik::RknnBackendMem &mem) override;
	bool setIoMem(uint64_t context, const trikHal::trik::RknnBackendMem &mem,
		const trikHal::trik::RknnBackendTensorAttr &attr) override;
	void memSync(uint64_t context, const trikHal::trik::RknnBackendMem &mem,
		trikHal::trik::RknnBackendSync sync) override;
	bool run(uint64_t context) override;
	bool dupContext(uint64_t source, uint64_t *duplicate) override;
};

} // namespace trikHal::stub
