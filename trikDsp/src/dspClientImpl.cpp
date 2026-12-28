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

#include "dspClient_p.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QsLog.h>
#include <trikHal/fbOutputInterface.h>
#include <trikHal/hardwareAbstractionInterface.h>

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

namespace {

constexpr int startupTimeoutMs = 15000;
constexpr int shutdownTimeoutMs = 3000;

} // namespace

namespace trikDsp {

void DspClient::Impl::WorkerProcess::setupChildProcess()
{
	if (::fcntl(mChildSocketFd, F_SETFD, 0) < 0) {
		::_exit(127);
	}
}

DspClient::Impl::~Impl()
{
	stop();
}

worker::Status DspClient::Impl::initWorker(worker::Reply &reply)
{
	return sendCommand({worker::Command::Init}, reply, startupTimeoutMs);
}

void DspClient::Impl::stop()
{
	mSessionReady = false;
	// The worker needs LAD to tear down MessageQ and call Ipc_stop().
	if (stopWorker()) {
		stopLad();
	}
	mOutputMap.reset();
}

bool DspClient::Impl::startLad()
{
	QProcess launcher;
	launcher.start(QStringLiteral("lad_omapl138"), {}, QIODevice::ReadOnly);
	if (!launcher.waitForFinished(startupTimeoutMs)) {
		QLOG_ERROR() << "DspClient: could not wait for LAD launcher:" << launcher.errorString();
		return false;
	}
	if (launcher.exitStatus() != QProcess::NormalExit) {
		QLOG_ERROR() << "DspClient: LAD launcher crashed:" << launcher.readAll();
		return false;
	}

	// A second LAD launcher exits with an error if LAD is already running.
	// In either case, Ipc_start() in the worker waits for LAD to accept connections.
	if (launcher.exitCode() == 0) {
		mStartedLad = true;
	} else {
		QLOG_WARN() << "DspClient: LAD launcher exited with code" << launcher.exitCode() << launcher.readAll();
	}
	return true;
}

void DspClient::Impl::stopLad()
{
	if (!mStartedLad) {
		return;
	}
	mStartedLad = false;
	// LAD forks away from its launcher and only one instance is supported.
	// Use SIGTERM by name, as the former meta-trik media-sensor script did.
	QProcess stopCommand;
	stopCommand.start(QStringLiteral("killall"), {QStringLiteral("lad_omapl138")});
	if (!stopCommand.waitForFinished(shutdownTimeoutMs) || stopCommand.exitStatus() != QProcess::NormalExit
		|| stopCommand.exitCode() != 0) {
		QLOG_WARN() << "DspClient: could not stop LAD:" << stopCommand.errorString()
			    << stopCommand.readAllStandardError();
	}
}

bool DspClient::Impl::startWorker()
{
	int sockets[2];
	if (::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sockets) < 0) {
		QLOG_ERROR() << "DspClient: socketpair failed, errno" << errno;
		return false;
	}
	mSocketFd = sockets[0];
	mWorkerProcess.mChildSocketFd = sockets[1];
	mWorkerProcess.setProcessChannelMode(QProcess::ForwardedChannels);
	mWorkerProcess.start(QCoreApplication::applicationDirPath() + QStringLiteral("/trikDspWorker"),
		{QString::number(sockets[1])}, QIODevice::ReadOnly);
	const bool started = mWorkerProcess.waitForStarted(3000);
	::close(sockets[1]);
	if (!started) {
		QLOG_ERROR() << "DspClient: cannot start IPC worker:" << mWorkerProcess.errorString();
	}
	return started;
}

bool DspClient::Impl::stopWorker()
{
	closeSocket();
	if (mWorkerProcess.state() == QProcess::NotRunning || mWorkerProcess.waitForFinished(shutdownTimeoutMs)) {
		return true;
	}
	QLOG_ERROR() << "DspClient: IPC worker did not exit, killing";
	mWorkerProcess.kill();
	return mWorkerProcess.waitForFinished(1000) || mWorkerProcess.state() == QProcess::NotRunning;
}

bool DspClient::Impl::step(const worker::Request &request, worker::Reply &reply)
{
	const auto status = sendCommand(request, reply);
	if (status != worker::Status::Ok && status != worker::Status::Rejected) {
		mSessionReady = false;
		closeSocket();
		mOutputMap.reset();
		QLOG_ERROR() << "DspClient: IPC worker lost during STEP";
	}
	return status == worker::Status::Ok;
}

worker::Status DspClient::Impl::sendCommand(const worker::Request &request, worker::Reply &reply, int timeoutMs)
{
	const bool sent = worker::sendPacket(mSocketFd, request, MSG_DONTWAIT);
	if (!sent) {
		return worker::Status::Unconfirmed;
	}
	const auto deadline =
		timeoutMs < 0 ? QDeadlineTimer(QDeadlineTimer::Forever) : QDeadlineTimer(timeoutMs, Qt::PreciseTimer);
	pollfd socket {mSocketFd, POLLIN, 0};
	int ready;
	do {
		ready = ::poll(&socket, 1, static_cast<int>(deadline.remainingTime()));
	} while (ready < 0 && errno == EINTR && !deadline.hasExpired());
	if (ready <= 0 || !(socket.revents & POLLIN)) {
		return worker::Status::Unconfirmed;
	}
	return worker::receivePacket(mSocketFd, reply, MSG_DONTWAIT) ? reply.status : worker::Status::Unconfirmed;
}

bool DspClient::Impl::mapOutput(const trikHal::HardwareAbstractionInterface &hal, const worker::Reply &reply)
{
	if (!reply.outputPhys || reply.outputSize != BUFFER_SIZE) {
		QLOG_ERROR() << "DspClient: invalid DSP output buffer address or size:" << reply.outputPhys
			     << reply.outputSize;
		return false;
	}
	mOutputMap = hal.mapPhysicalMemory(reply.outputPhys, reply.outputSize);
	return static_cast<bool>(mOutputMap);
}

bool DspClient::Impl::readFrameOutput(Algorithm algorithm, const worker::Reply &reply, OutArgs &out) const
{
	out = fromDspOutArgs(reply.out);
	if (algorithm == Algorithm::Jpeg) {
		if (out.jpegSize > BUFFER_SIZE) {
			QLOG_ERROR() << "DspClient: JPEG outside shared output buffer";
			return false;
		}
		// Firmware writes JPEG at the start of the buffer. It is valid until the next STEP.
		out.jpegData = mOutputMap.data();
	}
	return true;
}

void DspClient::Impl::closeSocket()
{
	if (mSocketFd >= 0) {
		::close(mSocketFd); // EOF asks the helper to close MessageQ and call Ipc_stop.
		mSocketFd = -1;
	}
}

} // namespace trikDsp
