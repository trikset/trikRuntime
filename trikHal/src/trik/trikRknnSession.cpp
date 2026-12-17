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

#include "trikRknnSession.h"

#include <utility>
#include <vector>

#include <QsLog.h>

using namespace trikHal;
using namespace trikHal::trik;

namespace {

std::size_t elementSize(RknnDataType type)
{
	switch (type) {
	case RknnDataType::Int8:
	case RknnDataType::Uint8:
		return 1;
	case RknnDataType::Float16:
		return 2;
	case RknnDataType::Float32:
	default:
		return 4;
	}
}

} // namespace

/// Owns every RKNN resource of one loaded session in destruction order:
/// output buffers, input buffer, then the context itself.
struct TrikRknnSession::State {
	explicit State(RknnBackend *backend)
		: backend(backend)
	{
	}

	State(const State &) = delete;
	State &operator=(const State &) = delete;

	~State()
	{
		reset();
	}

	void reset()
	{
		if (backend) {
			for (const auto &mem : outputMems) {
				if (mem.handle) {
					backend->destroyMem(context, mem);
				}
			}
			if (inputMem.handle) {
				backend->destroyMem(context, inputMem);
			}
			if (context != 0) {
				backend->destroy(context);
			}
		}

		outputMems.clear();
		outputAttrs.clear();
		outputs.clear();
		views.clear();
		input = RknnTensorInfo {};
		inputMem = RknnBackendMem {};
		context = 0;
	}

	RknnBackend *backend = nullptr;
	uint64_t context = 0;
	RknnTensorInfo input;
	QVector<RknnTensorInfo> outputs;
	RknnBackendMem inputMem;
	QVector<RknnBackendTensorAttr> outputAttrs;
	std::vector<RknnBackendMem> outputMems;
	QVector<RknnOutputView> views;
};

TrikRknnSession::TrikRknnSession()
	: mBackend(createRknnBackendLibrary())
	, mState(std::make_unique<State>(mBackend.get()))
{
}

TrikRknnSession::TrikRknnSession(std::shared_ptr<RknnBackend> backend)
	: mBackend(std::move(backend))
	, mState(std::make_unique<State>(mBackend.get()))
{
}

TrikRknnSession::~TrikRknnSession() = default;

bool TrikRknnSession::isAvailable() const
{
	if (!mBackend) {
		QLOG_ERROR() << "TrikRknnSession: RKNN backend is not available in this build";
		return false;
	}

	return mBackend->load();
}

bool TrikRknnSession::load(const QString &modelPath)
{
	mState->reset();

	if (!isAvailable()) {
		return false;
	}

	auto state = std::make_unique<State>(mBackend.get());
	if (!mBackend->init(modelPath, &state->context)) {
		QLOG_ERROR() << "TrikRknnSession: failed to initialize model" << modelPath;
		return false;
	}

	if (!configure(*state)) {
		return false;
	}

	mState = std::move(state);
	return true;
}

bool TrikRknnSession::configure(State &state)
{
	const auto fail = [](const QString &message) {
		QLOG_ERROR() << "TrikRknnSession:" << message;
		return false;
	};

	const auto context = state.context;
	auto inputs = uint32_t {0};
	auto outputs = uint32_t {0};
	if (!mBackend->queryIoCount(context, &inputs, &outputs)) {
		return fail(QStringLiteral("failed to query model I/O"));
	}

	if (inputs != 1) {
		return fail(QStringLiteral("only single-input models are supported (got %1)").arg(inputs));
	}

	auto inputAttr = RknnBackendTensorAttr {};
	inputAttr.index = 0;
	if (!mBackend->queryInputAttr(context, 0, &inputAttr)) {
		return fail(QStringLiteral("failed to query input tensor attributes"));
	}
	state.input = inputAttr.info;

	// Bind the input buffer as uint8 RGB NHWC and let the runtime convert it to
	// the model's native type/layout, applying whatever preprocessing was baked
	// into the model at conversion (normalization and/or quantization).
	// pass_through MUST be 0 for that conversion to happen: with pass_through=1
	// the raw bytes would go straight into the input node, so an fp16 node would
	// misinterpret uint8 pixels. The RGA-written buffer is tightly packed uint8,
	// so the native byte size is rescaled to uint8 elements (2x for fp16, etc.).
	const auto nativeElementBytes = inputAttr.nElems != 0 ? inputAttr.info.size / inputAttr.nElems : 1;
	const auto nativeBytes =
		inputAttr.info.sizeWithStride != 0 ? inputAttr.info.sizeWithStride : inputAttr.info.size;
	const auto inputBytes = nativeBytes / nativeElementBytes;

	auto inputIoAttr = inputAttr;
	inputIoAttr.index = 0;
	inputIoAttr.info.layout = RknnLayout::Nhwc;
	inputIoAttr.info.type = RknnDataType::Uint8;
	inputIoAttr.passThrough = 0;
	inputIoAttr.info.size = inputBytes;
	inputIoAttr.info.sizeWithStride = inputBytes;
	state.inputMem = RknnBackendMem {};
	if (!mBackend->createMem(context, inputBytes, &state.inputMem)) {
		return fail(QStringLiteral("failed to allocate input memory"));
	}
	if (!mBackend->setIoMem(context, state.inputMem, inputIoAttr)) {
		return fail(QStringLiteral("failed to bind input memory"));
	}

	state.outputs.clear();
	state.outputs.reserve(static_cast<int>(outputs));
	state.outputAttrs.clear();
	state.outputAttrs.reserve(static_cast<int>(outputs));
	state.outputMems.clear();
	state.outputMems.reserve(static_cast<std::size_t>(outputs));
	for (uint32_t i = 0; i < outputs; ++i) {
		auto outputAttr = RknnBackendTensorAttr {};
		outputAttr.index = i;
		if (!mBackend->queryOutputAttr(context, i, &outputAttr)) {
			return fail(QStringLiteral("failed to query output %1 attributes").arg(i));
		}

		// Keep the native (quantized) output type and pass it straight through.
		// Forcing float32 here (pass_through=0) makes the runtime dequantize
		// every output inside rknn_run, which costs ~2 ms/frame on RK3568 and
		// sits on the NPU critical path. The caller dequantizes instead, while
		// the NPU runs the next frame.
		auto ioAttr = outputAttr;
		ioAttr.passThrough = 1;
		const auto outputBytes = static_cast<std::size_t>(ioAttr.nElems) * elementSize(ioAttr.info.type);
		auto mem = RknnBackendMem {};
		if (!mBackend->createMem(context, outputBytes, &mem)) {
			return fail(QStringLiteral("failed to allocate output %1 memory").arg(i));
		}
		state.outputMems.push_back(mem);
		if (!mBackend->setIoMem(context, mem, ioAttr)) {
			return fail(QStringLiteral("failed to bind output %1 memory").arg(i));
		}
		state.outputs.append(outputAttr.info);
		state.outputAttrs.append(ioAttr);
	}

	return true;
}

std::unique_ptr<RknnSessionInterface> TrikRknnSession::duplicate()
{
	if (!mBackend || mState->context == 0) {
		return nullptr;
	}

	auto dup = std::make_unique<TrikRknnSession>(mBackend);
	auto state = std::make_unique<State>(mBackend.get());
	if (!mBackend->dupContext(mState->context, &state->context)) {
		return nullptr;
	}
	if (!configure(*state)) {
		return nullptr;
	}

	dup->mState = std::move(state);
	return dup;
}

const RknnTensorInfo &TrikRknnSession::input() const
{
	return mState->input;
}

const QVector<RknnTensorInfo> &TrikRknnSession::outputs() const
{
	return mState->outputs;
}

int TrikRknnSession::inputBufferFd() const
{
	return mState->inputMem.fd;
}

const QVector<RknnOutputView> &TrikRknnSession::views() const
{
	return mState->views;
}

bool TrikRknnSession::run()
{
	auto &state = *mState;
	state.views.clear();

	if (state.context == 0 || !state.inputMem.handle) {
		QLOG_ERROR() << "TrikRknnSession: no model loaded";
		return false;
	}

	if (!mBackend->run(state.context)) {
		return false;
	}

	state.views.reserve(static_cast<int>(state.outputMems.size()));
	for (std::size_t i = 0; i < state.outputMems.size(); ++i) {
		const auto &mem = state.outputMems[i];
		// NPU writes outputs through the bus, bypassing CPU caches; invalidate
		// CPU cache lines before the caller reads views() from virt_addr.
		mBackend->memSync(state.context, mem, RknnBackendSync::FromDevice);

		const auto &attr = state.outputAttrs.at(static_cast<int>(i));
		auto view = RknnOutputView {};
		view.index = static_cast<int>(i);
		view.type = attr.info.type;
		view.data = mem.virtAddr;
		view.count = attr.nElems;
		view.size = static_cast<std::size_t>(attr.nElems) * elementSize(attr.info.type);
		view.scale = attr.scale;
		view.zeroPoint = attr.zeroPoint;
		state.views.append(view);
	}

	return true;
}
