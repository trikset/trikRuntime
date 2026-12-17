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

#include "rknnBackend.h"

#include <QsLog.h>

#ifdef TRIK_HAS_RKNN
#	include <vector>

#	include <QtCore/QByteArray>
#	include <QtCore/QLibrary>

#	include "rknn_api.h"
#else
#	include "stub/stubRknnBackend.h"
#endif

using namespace trikHal;
using namespace trikHal::trik;

namespace {

#ifdef TRIK_HAS_RKNN

QString errorText(const char *what, int code)
{
	return QStringLiteral("%1 failed: %2").arg(QString::fromLatin1(what)).arg(code);
}

template<typename T>
bool resolve(QLibrary &library, T &function, const char *name)
{
	function = reinterpret_cast<T>(library.resolve(name));
	return function != nullptr;
}

RknnDataType mapType(rknn_tensor_type type)
{
	switch (type) {
	case RKNN_TENSOR_INT8:
		return RknnDataType::Int8;
	case RKNN_TENSOR_FLOAT16:
		return RknnDataType::Float16;
	case RKNN_TENSOR_FLOAT32:
		return RknnDataType::Float32;
	case RKNN_TENSOR_UINT8:
	default:
		return RknnDataType::Uint8;
	}
}

RknnLayout mapLayout(rknn_tensor_format format)
{
	return format == RKNN_TENSOR_NCHW ? RknnLayout::Nchw : RknnLayout::Nhwc;
}

rknn_tensor_type toRknnType(RknnDataType type)
{
	switch (type) {
	case RknnDataType::Int8:
		return RKNN_TENSOR_INT8;
	case RknnDataType::Float16:
		return RKNN_TENSOR_FLOAT16;
	case RknnDataType::Float32:
		return RKNN_TENSOR_FLOAT32;
	case RknnDataType::Uint8:
	default:
		return RKNN_TENSOR_UINT8;
	}
}

rknn_tensor_format toRknnFormat(RknnLayout layout)
{
	return layout == RknnLayout::Nchw ? RKNN_TENSOR_NCHW : RKNN_TENSOR_NHWC;
}

RknnBackendTensorAttr fromRknnAttr(const rknn_tensor_attr &attr)
{
	auto result = RknnBackendTensorAttr {};
	result.index = attr.index;
	result.info.dims.reserve(static_cast<int>(attr.n_dims));
	for (uint32_t i = 0; i < attr.n_dims; ++i) {
		result.info.dims.append(attr.dims[i]);
	}
	result.info.layout = mapLayout(attr.fmt);
	result.info.type = mapType(attr.type);
	result.info.size = attr.size;
	result.info.wStride = attr.w_stride;
	result.info.sizeWithStride = attr.size_with_stride;
	result.nElems = attr.n_elems;
	result.zeroPoint = attr.zp;
	result.scale = attr.scale;
	result.passThrough = attr.pass_through;
	return result;
}

rknn_tensor_attr toRknnAttr(const RknnBackendTensorAttr &attr)
{
	auto result = rknn_tensor_attr {};
	result.index = attr.index;
	const auto dimCount = static_cast<uint32_t>(
		std::min<qsizetype>(attr.info.dims.size(), static_cast<qsizetype>(RKNN_MAX_DIMS)));
	result.n_dims = dimCount;
	for (uint32_t i = 0; i < dimCount; ++i) {
		result.dims[i] = attr.info.dims.at(static_cast<int>(i));
	}
	result.n_elems = attr.nElems;
	result.size = attr.info.size;
	result.fmt = toRknnFormat(attr.info.layout);
	result.type = toRknnType(attr.info.type);
	result.zp = attr.zeroPoint;
	result.scale = attr.scale;
	result.w_stride = attr.info.wStride;
	result.size_with_stride = attr.info.sizeWithStride;
	result.pass_through = attr.passThrough;
	return result;
}

/// RKNN backend backed by librknnrt.so loaded dynamically with QLibrary.
///
/// The entry points are resolved at runtime, so libtrikHal has no DT_NEEDED
/// dependency on the runtime. QLibrary/dlopen reference-count the shared
/// object: the first session loads it, later sessions reuse the same mapping.
class LibraryRknnBackend : public RknnBackend
{
public:
	bool load() override
	{
		if (mLoaded) {
			return true;
		}

		library.setFileName(QStringLiteral("librknnrt.so"));
		if (!library.load()) {
			QLOG_ERROR() << "LibraryRknnBackend: librknnrt.so is not available:" << library.errorString();
			return false;
		}

		if (!resolve(library, initFn, "rknn_init") || !resolve(library, destroyFn, "rknn_destroy")
			|| !resolve(library, queryFn, "rknn_query") || !resolve(library, createMemFn, "rknn_create_mem")
			|| !resolve(library, destroyMemFn, "rknn_destroy_mem")
			|| !resolve(library, setIoMemFn, "rknn_set_io_mem")
			|| !resolve(library, memSyncFn, "rknn_mem_sync") || !resolve(library, runFn, "rknn_run")
			|| !resolve(library, dupContextFn, "rknn_dup_context")) {
			QLOG_ERROR() << "LibraryRknnBackend: librknnrt.so does not export the required RKNN API";
			library.unload();
			return false;
		}

		mLoaded = true;
		return true;
	}

	bool init(const QString &modelPath, uint64_t *context) override
	{
		if (!mLoaded && !load()) {
			return false;
		}

		auto path = modelPath.toLocal8Bit();
		// With size == 0 the second argument is a file path to the .rknn model.
		rknn_context ctx = 0;
		const auto ret = initFn(&ctx, path.data(), 0, 0, nullptr);
		if (ret != RKNN_SUCC) {
			QLOG_ERROR() << "LibraryRknnBackend:" << errorText("rknn_init", ret);
			return false;
		}

		*context = ctx;
		return true;
	}

	void destroy(uint64_t context) override
	{
		destroyFn(static_cast<rknn_context>(context));
	}

	bool queryIoCount(uint64_t context, uint32_t *inputs, uint32_t *outputs) override
	{
		auto ioNum = rknn_input_output_num {};
		const auto ret =
			queryFn(static_cast<rknn_context>(context), RKNN_QUERY_IN_OUT_NUM, &ioNum, sizeof(ioNum));
		if (ret != RKNN_SUCC) {
			QLOG_ERROR() << "LibraryRknnBackend:" << errorText("rknn_query(IN_OUT_NUM)", ret);
			return false;
		}

		*inputs = ioNum.n_input;
		*outputs = ioNum.n_output;
		return true;
	}

	bool queryInputAttr(uint64_t context, uint32_t index, RknnBackendTensorAttr *attr) override
	{
		return queryTensorAttr(context, RKNN_QUERY_INPUT_ATTR, "rknn_query(INPUT_ATTR)", index, attr);
	}

	bool queryOutputAttr(uint64_t context, uint32_t index, RknnBackendTensorAttr *attr) override
	{
		return queryTensorAttr(context, RKNN_QUERY_OUTPUT_ATTR, "rknn_query(OUTPUT_ATTR)", index, attr);
	}

	bool createMem(uint64_t context, std::size_t bytes, RknnBackendMem *mem) override
	{
		auto *created = createMemFn(static_cast<rknn_context>(context), static_cast<uint32_t>(bytes));
		if (!created) {
			QLOG_ERROR() << "LibraryRknnBackend: rknn_create_mem failed";
			return false;
		}

		mem->virtAddr = created->virt_addr;
		mem->fd = created->fd;
		mem->handle = created;
		return true;
	}

	void destroyMem(uint64_t context, const RknnBackendMem &mem) override
	{
		auto *handle = static_cast<rknn_tensor_mem *>(mem.handle);
		if (handle) {
			destroyMemFn(static_cast<rknn_context>(context), handle);
		}
	}

	bool setIoMem(uint64_t context, const RknnBackendMem &mem, const RknnBackendTensorAttr &attr) override
	{
		auto rknnAttr = toRknnAttr(attr);
		auto *handle = static_cast<rknn_tensor_mem *>(mem.handle);
		const auto ret = setIoMemFn(static_cast<rknn_context>(context), handle, &rknnAttr);
		if (ret != RKNN_SUCC) {
			QLOG_ERROR() << "LibraryRknnBackend:" << errorText("rknn_set_io_mem", ret);
			return false;
		}
		return true;
	}

	void memSync(uint64_t context, const RknnBackendMem &mem, RknnBackendSync sync) override
	{
		auto *handle = static_cast<rknn_tensor_mem *>(mem.handle);
		memSyncFn(static_cast<rknn_context>(context), handle,
			sync == RknnBackendSync::ToDevice ? RKNN_MEMORY_SYNC_TO_DEVICE : RKNN_MEMORY_SYNC_FROM_DEVICE);
	}

	bool run(uint64_t context) override
	{
		const auto ret = runFn(static_cast<rknn_context>(context), nullptr);
		if (ret != RKNN_SUCC) {
			QLOG_ERROR() << "LibraryRknnBackend:" << errorText("rknn_run", ret);
			return false;
		}
		return true;
	}

	bool dupContext(uint64_t source, uint64_t *duplicate) override
	{
		auto sourceCtx = static_cast<rknn_context>(source);
		auto duplicateCtx = rknn_context {0};
		const auto ret = dupContextFn(&sourceCtx, &duplicateCtx);
		if (ret != RKNN_SUCC) {
			QLOG_ERROR() << "LibraryRknnBackend:" << errorText("rknn_dup_context", ret);
			return false;
		}

		*duplicate = duplicateCtx;
		return true;
	}

private:
	bool queryTensorAttr(uint64_t context, rknn_query_cmd command, const char *what, uint32_t index,
		RknnBackendTensorAttr *attr)
	{
		auto rknnAttr = rknn_tensor_attr {};
		rknnAttr.index = index;
		const auto ret = queryFn(static_cast<rknn_context>(context), command, &rknnAttr, sizeof(rknnAttr));
		if (ret != RKNN_SUCC) {
			QLOG_ERROR() << "LibraryRknnBackend:" << errorText(what, ret);
			return false;
		}

		*attr = fromRknnAttr(rknnAttr);
		return true;
	}

	QLibrary library;
	bool mLoaded = false;

	decltype(&rknn_init) initFn = nullptr;
	decltype(&rknn_destroy) destroyFn = nullptr;
	decltype(&rknn_query) queryFn = nullptr;
	decltype(&rknn_create_mem) createMemFn = nullptr;
	decltype(&rknn_destroy_mem) destroyMemFn = nullptr;
	decltype(&rknn_set_io_mem) setIoMemFn = nullptr;
	decltype(&rknn_mem_sync) memSyncFn = nullptr;
	decltype(&rknn_run) runFn = nullptr;
	decltype(&rknn_dup_context) dupContextFn = nullptr;
};

#endif

} // namespace

std::shared_ptr<RknnBackend> trikHal::trik::createRknnBackendLibrary()
{
#ifdef TRIK_HAS_RKNN
	return std::make_shared<LibraryRknnBackend>();
#else
	return std::make_shared<trikHal::stub::StubRknnBackend>();
#endif
}
