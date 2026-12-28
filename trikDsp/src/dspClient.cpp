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

#include <trikHal/fbOutputInterface.h>

#ifndef TRIK_DSP_STUB
#	include <QsLog.h>
#endif

namespace {
const int _registerDspMetaTypes = []() {
	qRegisterMetaType<trikDsp::Algorithm>("trikDsp::Algorithm");
	qRegisterMetaType<trikDsp::InArgs>("trikDsp::InArgs");
	qRegisterMetaType<trikDsp::OutArgs>("trikDsp::OutArgs");
	qRegisterMetaType<uint32_t>("uint32_t");
	return 0;
}();

} // namespace

namespace trikDsp {

DspClient::DspClient(QObject *parent)
	: QObject(parent)
	, d(new Impl)
{
}

DspClient::~DspClient() = default;

bool DspClient::isSessionReady() const
{
	return d->mSessionReady;
}

void DspClient::setFbOutput(trikHal::FbOutputInterface *fb)
{
	d->mFbOutput.reset(fb);
}

#ifndef TRIK_DSP_STUB
bool DspClient::processFrame(const DspChannel &channel, OutArgs &out, uint32_t bufferIdx)
{
	if (!isSessionReady()) {
		return false;
	}

	worker::Reply reply;
	const worker::Request request {worker::Command::Step, channel.algorithm, {channel.format, channel.lineLength},
		channel.inputBufferBase + bufferIdx, toDspInArgs(channel.inArgs)};
	if (!d->step(request, reply) || !d->readFrameOutput(channel.algorithm, reply, out)) {
		return false;
	}

	if (channel.videoOut && d->mFbOutput && d->mFbOutput->isOpen()) {
		d->mFbOutput->writeFrame(d->mOutputMap.data());
	}

	return true;
}

void DspClient::setVideoOutput(bool enabled)
{
	if (enabled && d->mFbOutput && !d->mFbOutput->isOpen()) {
		QLOG_INFO() << "DspClient: opening video display via HAL fb output";
		d->mFbOutput->open();
	} else if (!enabled && d->mFbOutput && d->mFbOutput->isOpen()) {
		QLOG_INFO() << "DspClient: closing video display via HAL fb output";
		d->mFbOutput->close();
	}
}

void DspClient::init(const trikHal::HardwareAbstractionInterface &hal)
{
	if (isSessionReady()) {
		Q_EMIT successfullyInited();
		return;
	}

	QLOG_INFO() << "DspClient: initializing DSP session";
	const auto fail = [this](const QString &message) {
		QLOG_ERROR() << "DspClient:" << message;
		d->stop();
		Q_EMIT errorOccurred(message);
	};

	if (!d->startLad()) {
		fail(QStringLiteral("LAD daemon is unavailable"));
		return;
	}
	if (!d->startWorker()) {
		fail(QStringLiteral("Failed to start DSP worker"));
		return;
	}

	worker::Reply reply;
	switch (d->initWorker(reply)) {
	case worker::Status::Ok:
		break;
	case worker::Status::IpcStartFailed:
		fail(QStringLiteral("DSP worker failed to start TI IPC"));
		return;
	case worker::Status::InitFailed:
		fail(QStringLiteral("DSP worker failed to initialize MessageQ or obtain the shared buffer"));
		return;
	default:
		fail(QStringLiteral("No valid INIT response from DSP worker"));
		return;
	}

	if (!d->mapOutput(hal, reply)) {
		fail(QStringLiteral("Failed to map DSP shared output buffer"));
		return;
	}

	d->mSessionReady = true;
	QLOG_INFO() << "DspClient: DSP session ready";
	Q_EMIT successfullyInited();
}

#else
// The real implementation changes the session and framebuffer state.
// NOLINTNEXTLINE(readability-make-member-function-const)
bool DspClient::processFrame(const DspChannel &, OutArgs &out, uint32_t)
{
	out = {};
	return isSessionReady();
}

void DspClient::setVideoOutput(bool)
{
}

void DspClient::init(const trikHal::HardwareAbstractionInterface &)
{
	d->mSessionReady = true;
	Q_EMIT successfullyInited();
}
#endif

} // namespace trikDsp
