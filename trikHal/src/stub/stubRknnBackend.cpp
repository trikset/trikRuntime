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

#include "stubRknnBackend.h"

#include <QsLog.h>
#include <QtGlobal>

using namespace trikHal;
using namespace trikHal::stub;

bool StubRknnBackend::load()
{
	QLOG_ERROR() << "StubRknnBackend: NPU is not available in this build";
	return false;
}

bool StubRknnBackend::init(const QString &modelPath, uint64_t *context)
{
	Q_UNUSED(modelPath)
	Q_UNUSED(context)
	QLOG_ERROR() << "StubRknnBackend: NPU is not available in this build";
	return false;
}

void StubRknnBackend::destroy(uint64_t context)
{
	Q_UNUSED(context)
}

bool StubRknnBackend::queryIoCount(uint64_t context, uint32_t *inputs, uint32_t *outputs)
{
	Q_UNUSED(context)
	Q_UNUSED(inputs)
	Q_UNUSED(outputs)
	QLOG_ERROR() << "StubRknnBackend: NPU is not available in this build";
	return false;
}

bool StubRknnBackend::queryInputAttr(uint64_t context, uint32_t index, trikHal::trik::RknnBackendTensorAttr *attr)
{
	Q_UNUSED(context)
	Q_UNUSED(index)
	Q_UNUSED(attr)
	QLOG_ERROR() << "StubRknnBackend: NPU is not available in this build";
	return false;
}

bool StubRknnBackend::queryOutputAttr(uint64_t context, uint32_t index, trikHal::trik::RknnBackendTensorAttr *attr)
{
	Q_UNUSED(context)
	Q_UNUSED(index)
	Q_UNUSED(attr)
	QLOG_ERROR() << "StubRknnBackend: NPU is not available in this build";
	return false;
}

bool StubRknnBackend::createMem(uint64_t context, std::size_t bytes, trikHal::trik::RknnBackendMem *mem)
{
	Q_UNUSED(context)
	Q_UNUSED(bytes)
	Q_UNUSED(mem)
	QLOG_ERROR() << "StubRknnBackend: NPU is not available in this build";
	return false;
}

void StubRknnBackend::destroyMem(uint64_t context, const trikHal::trik::RknnBackendMem &mem)
{
	Q_UNUSED(context)
	Q_UNUSED(mem)
}

bool StubRknnBackend::setIoMem(uint64_t context, const trikHal::trik::RknnBackendMem &mem,
	const trikHal::trik::RknnBackendTensorAttr &attr)
{
	Q_UNUSED(context)
	Q_UNUSED(mem)
	Q_UNUSED(attr)
	QLOG_ERROR() << "StubRknnBackend: NPU is not available in this build";
	return false;
}

void StubRknnBackend::memSync(uint64_t context, const trikHal::trik::RknnBackendMem &mem,
	trikHal::trik::RknnBackendSync sync)
{
	Q_UNUSED(context)
	Q_UNUSED(mem)
	Q_UNUSED(sync)
}

bool StubRknnBackend::run(uint64_t context)
{
	Q_UNUSED(context)
	QLOG_ERROR() << "StubRknnBackend: NPU is not available in this build";
	return false;
}

bool StubRknnBackend::dupContext(uint64_t source, uint64_t *duplicate)
{
	Q_UNUSED(source)
	Q_UNUSED(duplicate)
	QLOG_ERROR() << "StubRknnBackend: NPU is not available in this build";
	return false;
}
