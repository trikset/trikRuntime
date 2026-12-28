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

#include "dspWorkerProtocol.h"

#include <QCoreApplication>
#include <QsLog.h>
#include <QsLogDest.h>

#include <array>
#include <cstdio>
#include <memory>
#include <utility>

#include <ti/ipc/Std.h>
#include <ti/ipc/Ipc.h>
#include <ti/ipc/MessageQ.h>
#include <ti/ipc/MultiProc.h>
#include <ti/ipc/transports/TransportRpmsg.h>

#include <trik/sensors/cmd.h>
#include <trik/sensors/msg.h>

#include <unistd.h>

namespace trikDsp {

namespace {

constexpr int MSG_QUEUE_RETRIES = 10;

struct MessageDeleter {
	void operator()(trik_msg *msg) const
	{
		MessageQ_free(reinterpret_cast<MessageQ_Msg>(msg));
	}
};

using Message = std::unique_ptr<trik_msg, MessageDeleter>;

class TiIpcBackend
{
public:
	TiIpcBackend() = default;
	TiIpcBackend(const TiIpcBackend &) = delete;
	TiIpcBackend &operator=(const TiIpcBackend &) = delete;
	~TiIpcBackend();
	bool startIpc();
	bool setupMessageQueue();
	bool getOutputBuffer(worker::Reply &reply);
	worker::Status step(const worker::Request &request, worker::Reply &reply);

private:
	worker::Status registerAlgorithm(Algorithm algorithm, AlgoDescriptor descriptor);
	[[nodiscard]] Message allocateRequest(trik_cmd cmd) const;
	Message exchangeMessage(Message request);
	void destroyMessageQueue();
	MessageQ_Handle mHostQue = nullptr;
	MessageQ_QueueId mSlaveQue = MessageQ_INVALIDMESSAGEQ;
	bool mIpcStarted = false;
	Algorithm mAlgorithm = Algorithm::None;
	AlgoDescriptor mDescriptor {};
};

enum trik_cmd algoToDspCmd(enum trik_cv_algorithm algo)
{
	switch (algo) {
	case TRIK_CV_ALGORITHM_MOTION_SENSOR:
		return TRIK_CMD_MOTION_SENSOR;
	case TRIK_CV_ALGORITHM_EDGE_LINE_SENSOR:
		return TRIK_CMD_EDGE_LINE_SENSOR;
	case TRIK_CV_ALGORITHM_LINE_SENSOR:
		return TRIK_CMD_LINE_SENSOR;
	case TRIK_CV_ALGORITHM_OBJECT_SENSOR:
		return TRIK_CMD_OBJECT_SENSOR;
	case TRIK_CV_ALGORITHM_MXN_SENSOR:
		return TRIK_CMD_MXN_SENSOR;
	case TRIK_CV_ALGORITHM_JPEG_ENCODER:
		return TRIK_CMD_JPEG_ENCODER;
	default:
		return TRIK_CMD_NOP;
	}
}

TiIpcBackend::~TiIpcBackend()
{
	destroyMessageQueue();
	if (mIpcStarted) {
		Ipc_stop();
	}

	QLOG_INFO() << "DspWorker: TI IPC session closed";
}

bool TiIpcBackend::startIpc()
{
	Ipc_transportConfig(&TransportRpmsg_Factory);

	const int status = Ipc_start();
	if (status < 0) {
		QLOG_ERROR() << "DspWorker: Ipc_start failed:" << status;
		return false;
	}
	mIpcStarted = true;

	QLOG_INFO() << "DspWorker: Ipc_start ok, MultiProc: self=" << MultiProc_self()
		    << "name(0)=" << MultiProc_getName(0) << "name(1)=" << MultiProc_getName(1);

	return true;
}

Message TiIpcBackend::allocateRequest(trik_cmd cmd) const
{
	const auto raw = MessageQ_alloc(TRIK_MSG_HEAP_ID, TRIK_MSG_SIZE);
	Message request(reinterpret_cast<trik_msg *>(raw));
	if (request) {
		request->cmd = cmd;
		MessageQ_setReplyQueue(mHostQue, raw);
	} else {
		QLOG_ERROR() << "DspWorker: MessageQ_alloc failed for command" << cmd;
	}
	return request;
}

Message TiIpcBackend::exchangeMessage(Message request)
{
	const auto cmd = request->cmd;
	if (MessageQ_put(mSlaveQue, reinterpret_cast<MessageQ_Msg>(request.get())) < 0) {
		QLOG_ERROR() << "DspWorker: MessageQ_put failed for command" << cmd;
		return {};
	}
	(void)request.release(); // MessageQ takes ownership on success.

	MessageQ_Msg raw = nullptr;
	const int status = MessageQ_get(mHostQue, &raw, MessageQ_FOREVER);
	if (status < 0 || !raw) {
		QLOG_ERROR() << "DspWorker: MessageQ_get failed for command" << cmd << "status" << status;
		return {};
	}
	Message reply(reinterpret_cast<trik_msg *>(raw));
	if (reply->cmd != cmd) {
		QLOG_ERROR() << "DspWorker: expected reply to command" << cmd << "but received" << reply->cmd;
		return {};
	}
	return reply;
}

bool TiIpcBackend::setupMessageQueue()
{
	MessageQ_Params params;
	MessageQ_Params_init(&params);

	char hostName[] = TRIK_HOST_MSG_QUE_NAME;
	mHostQue = MessageQ_create(hostName, &params);
	if (!mHostQue) {
		QLOG_ERROR() << "DspWorker: MessageQ_create failed";
		return false;
	}
	std::array<char, 32> name {};
	std::snprintf(name.data(), name.size(), TRIK_SLAVE_MSG_QUE_NAME, "DSP");
	QLOG_INFO() << "DspWorker: opening remote queue" << name.data();

	int status = 0;
	for (int retry = 0; retry < MSG_QUEUE_RETRIES; ++retry) {
		status = MessageQ_open(name.data(), &mSlaveQue);
		QLOG_INFO() << "DspWorker: MessageQ_open retry" << retry << "status" << status;
		if (status != MessageQ_E_NOTFOUND) {
			break;
		}
		sleep(1);
	}

	if (status == MessageQ_E_NOTFOUND) {
		QLOG_ERROR() << "DspWorker: MessageQ_open timed out after" << MSG_QUEUE_RETRIES << "retries";
		return false;
	}

	if (status < 0) {
		QLOG_ERROR() << "DspWorker: MessageQ_open failed:" << status;
		return false;
	}

	QLOG_INFO() << "DspWorker: MessageQ ready";
	return true;
}

void TiIpcBackend::destroyMessageQueue()
{
	if (mSlaveQue != MessageQ_INVALIDMESSAGEQ) {
		QLOG_INFO() << "DspWorker: closing slave message queue";
		MessageQ_close(&mSlaveQue);
		mSlaveQue = MessageQ_INVALIDMESSAGEQ;
	}
	if (mHostQue) {
		QLOG_INFO() << "DspWorker: deleting host message queue";
		MessageQ_delete(&mHostQue);
		mHostQue = nullptr;
	}
}

bool TiIpcBackend::getOutputBuffer(worker::Reply &reply)
{
	auto request = allocateRequest(TRIK_CMD_INIT);
	if (!request) {
		return false;
	}
	const auto response = exchangeMessage(std::move(request));
	if (!response) {
		return false;
	}

	const auto *init = reinterpret_cast<const trik_res_init_msg *>(response.get());
	const auto phys = reinterpret_cast<uintptr_t>(init->dsp_out_buffer);
	reply.outputPhys = static_cast<uint32_t>(phys);
	reply.outputSize = BUFFER_SIZE;
	return phys != 0 && reply.outputPhys == phys;
}

worker::Status TiIpcBackend::registerAlgorithm(Algorithm algorithm, AlgoDescriptor descriptor)
{
	const auto algo = toDspAlgo(algorithm);
	QLOG_INFO() << "DspWorker: (re)registering algorithm" << algo << "format" << static_cast<int>(descriptor.format)
		    << "lineLength" << descriptor.lineLength;
	const auto cmd = algoToDspCmd(algo);
	if (cmd == TRIK_CMD_NOP) {
		QLOG_ERROR() << "DspWorker: unknown algorithm";
		return worker::Status::Rejected;
	}

	const auto vfmt = toDspVideoFormat(descriptor.format);
	if (vfmt == Unknown) {
		QLOG_ERROR() << "DspWorker: unknown pixel format";
		return worker::Status::Rejected;
	}

	auto request = allocateRequest(cmd);
	if (!request) {
		return worker::Status::Rejected;
	}

	auto *req = reinterpret_cast<trik_req_cv_algorithm_msg *>(request.get());
	req->video_format = vfmt;
	req->line_length = descriptor.lineLength;
	return exchangeMessage(std::move(request)) ? worker::Status::Ok : worker::Status::Unconfirmed;
}

worker::Status TiIpcBackend::step(const worker::Request &request, worker::Reply &reply)
{
	// The firmware selects its converter and stride at registration time.
	const auto &descriptor = request.descriptor;
	if (request.algorithm != mAlgorithm || descriptor.format != mDescriptor.format
		|| descriptor.lineLength != mDescriptor.lineLength) {
		const auto status = registerAlgorithm(request.algorithm, descriptor);
		if (status != worker::Status::Ok) {
			return status;
		}
		mAlgorithm = request.algorithm;
		mDescriptor = descriptor;
	}

	auto message = allocateRequest(TRIK_CMD_STEP);
	if (!message) {
		return worker::Status::Rejected;
	}

	auto *req = reinterpret_cast<trik_res_step_msg *>(message.get());
	req->buffer_idx = request.bufferIdx;
	req->in_args = request.in;

	const auto response = exchangeMessage(std::move(message));
	if (!response) {
		return worker::Status::Unconfirmed;
	}

	reply.out = reinterpret_cast<const trik_res_step_msg *>(response.get())->out_args;
	return worker::Status::Ok;
}

int runWorker(int fd)
{
	using namespace worker;
	Request request {};
	if (!receivePacket(fd, request) || request.command != Command::Init) {
		return 1;
	}
	TiIpcBackend backend;
	Reply init;
	if (!backend.startIpc()) {
		init.status = Status::IpcStartFailed;
	} else if (backend.setupMessageQueue() && backend.getOutputBuffer(init)) {
		init.status = Status::Ok;
	} else {
		init.status = Status::InitFailed;
	}
	if (!sendPacket(fd, init) || init.status != Status::Ok) {
		return 1;
	}
	while (receivePacket(fd, request)) {
		Reply reply;
		if (request.command != Command::Step) {
			return 1;
		}
		reply.status = backend.step(request, reply);
		if (!sendPacket(fd, reply) || reply.status == Status::Unconfirmed) {
			return 1;
		}
	}
	return 0;
}

} // namespace
} // namespace trikDsp

int main(int argc, char *argv[])
{
	QCoreApplication app(argc, argv);
	bool ok = false;
	const int fd = app.arguments().value(1).toInt(&ok);
	if (!ok || fd < 0) {
		return 1;
	}
	QsLogging::Logger::instance().addDestination(QsLogging::DestinationFactory::MakeDebugOutputDestination());
	return trikDsp::runWorker(fd);
}
