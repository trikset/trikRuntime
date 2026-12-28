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

#include "dspClient.h"

#ifndef TRIK_DSP_STUB
#	include "dspWorkerProtocol.h"
#	include <QProcess>
#	include <trikHal/physicalMemoryMapper.h>
#endif

namespace trikDsp {

/// Owns a worker session, the shared output mapping and any LAD instance we start.
/// The owner starts and stops the worker; the frame thread sends one request at a time.
class DspClient::Impl
{
public:
	QScopedPointer<trikHal::FbOutputInterface> mFbOutput;
	bool mSessionReady = false;

#ifndef TRIK_DSP_STUB
	~Impl();

	bool startLad();
	bool startWorker();
	worker::Status initWorker(worker::Reply &reply);
	bool mapOutput(const trikHal::HardwareAbstractionInterface &hal, const worker::Reply &reply);
	void stop();
	/// Rejection fails only the frame; a lost reply invalidates the session.
	bool step(const worker::Request &request, worker::Reply &reply);
	/// Decode a STEP reply. JPEG data points into the output mapping and is valid until the next STEP.
	bool readFrameOutput(Algorithm algorithm, const worker::Reply &reply, OutArgs &out) const;

	trikHal::MappedMemory mOutputMap;

private:
	void stopLad();
	bool stopWorker();
	/// A negative timeout waits until reply or socket failure.
	worker::Status sendCommand(const worker::Request &request, worker::Reply &reply, int timeoutMs = -1);
	void closeSocket();

	// Value member; the subclass only overrides the pre-exec hook.
	// The frame thread uses the socket without touching QProcess.
	class WorkerProcess : public QProcess // clazy:exclude=ctor-missing-parent-argument,missing-qobject-macro
	{
	public:
		int mChildSocketFd = -1;

	protected:
		void setupChildProcess() override;
	};

	WorkerProcess mWorkerProcess;
	int mSocketFd = -1;
	bool mStartedLad = false;
#endif
};

} // namespace trikDsp
