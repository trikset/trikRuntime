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

#include "npuExecutor.h"

#include <algorithm>
#include <utility>

#include <QtCore/QMutexLocker>

#include <trikHal/hardwareAbstractionInterface.h>

using namespace trikControl;

namespace {

using SessionPtr = std::unique_ptr<trikHal::RknnSessionInterface>;
using Session = trikHal::RknnSessionInterface;

/// Creates and loads one session. Returns nullptr and fills @p error on
/// failure.
SessionPtr loadSession(trikHal::HardwareAbstractionInterface &hal, const QString &modelPath, QString *error)
{
	SessionPtr session(hal.createRknnSession());
	if (!session) {
		if (error) {
			*error = QStringLiteral("NPU is not available");
		}
		return nullptr;
	}

	if (!session->load(modelPath, error)) {
		return nullptr;
	}

	return session;
}

} // namespace

NpuExecutor::NpuExecutor(trikHal::HardwareAbstractionInterface &hal)
	: mHal(hal)
{
	setObjectName(QStringLiteral("NpuExecutor"));
	QThread::start();
}

NpuExecutor::~NpuExecutor()
{
	drain();
	{
		QMutexLocker locker(&mMutex);
		mStop = true;
		mQueued.wakeAll();
	}
	QThread::quit();
	QThread::wait();
}

bool NpuExecutor::load(const QString &modelPath, int contextCount, QString *error)
{
	// No run may be in flight while contexts are replaced.
	drain();

	const auto count = std::max(contextCount, 1);
	auto sessions = std::vector<SessionPtr> {};
	sessions.reserve(static_cast<std::size_t>(count));

	auto first = loadSession(mHal, modelPath, error);
	if (!first) {
		return false;
	}
	sessions.push_back(std::move(first));

	while (sessions.size() < static_cast<std::size_t>(count)) {
		// Share the weights with the first session when possible, otherwise fall
		// back to an independent load.
		auto session = sessions.front()->duplicate();
		if (!session) {
			session = loadSession(mHal, modelPath, error);
		}
		if (!session) {
			return false;
		}
		sessions.push_back(std::move(session));
	}

	auto newSlots = std::vector<Slot> {};
	newSlots.reserve(sessions.size());
	for (auto &session : sessions) {
		newSlots.push_back(Slot {std::move(session), State::Free});
	}

	QMutexLocker locker(&mMutex);
	mSlots = std::move(newSlots);
	mQueue.clear();
	return true;
}

const trikHal::RknnTensorInfo &NpuExecutor::inputInfo() const
{
	return mSlots.front().session->input();
}

const QVector<trikHal::RknnTensorInfo> &NpuExecutor::outputInfo() const
{
	return mSlots.front().session->outputs();
}

NpuExecutor::Slot *NpuExecutor::find(State state)
{
	for (auto &slot : mSlots) {
		if (slot.state == state) {
			return &slot;
		}
	}
	return nullptr;
}

trikHal::RknnSessionInterface *NpuExecutor::acquire()
{
	QMutexLocker locker(&mMutex);
	auto *slot = find(State::Free);
	if (!slot) {
		return nullptr;
	}
	slot->state = State::Claimed;
	return slot->session.get();
}

void NpuExecutor::submit(trikHal::RknnSessionInterface *session)
{
	if (!session) {
		return;
	}

	{
		QMutexLocker locker(&mMutex);
		for (auto &slot : mSlots) {
			if (slot.session.get() == session) {
				slot.state = State::Queued;
				mQueue.push_back(&slot);
				break;
			}
		}
	}
	mQueued.wakeOne();
}

trikHal::RknnSessionInterface *NpuExecutor::tryReap()
{
	QMutexLocker locker(&mMutex);
	auto *slot = find(State::Done);
	if (!slot) {
		return nullptr;
	}
	// Reaped back to the client for decoding; release() returns it to Free.
	slot->state = State::Claimed;
	return slot->session.get();
}

void NpuExecutor::release(trikHal::RknnSessionInterface *session)
{
	if (!session) {
		return;
	}

	{
		QMutexLocker locker(&mMutex);
		for (auto &slot : mSlots) {
			if (slot.session.get() == session) {
				slot.state = State::Free;
				break;
			}
		}
	}
	mChanged.wakeAll();
}

void NpuExecutor::drain()
{
	QMutexLocker locker(&mMutex);
	// Wait until the NPU thread has finished everything that was queued or is
	// running. Finished (Done) slots are not the NPU's work; hand them straight
	// back so a client decode backlog cannot stall the drain.
	for (;;) {
		for (auto &slot : mSlots) {
			if (slot.state == State::Done) {
				slot.state = State::Free;
			}
		}
		if (mQueue.empty() && find(State::Queued) == nullptr) {
			break;
		}
		mChanged.wait(&mMutex);
	}

	// Nothing is in flight now; every context is free.
	for (auto &slot : mSlots) {
		slot.state = State::Free;
	}
}

void NpuExecutor::run()
{
	for (;;) {
		Slot *slot = nullptr;
		{
			QMutexLocker locker(&mMutex);
			while (!mStop && mQueue.empty()) {
				mQueued.wait(&mMutex);
			}
			if (mStop) {
				return;
			}
			slot = mQueue.front();
			mQueue.erase(mQueue.begin());
		}

		QString error;
		if (!slot->session->run(&error)) {
			// The slot still becomes Done so the client reaps and releases it
			// instead of leaking the context; its views() stay empty.
		}

		{
			QMutexLocker locker(&mMutex);
			slot->state = State::Done;
		}
		mChanged.wakeAll();
	}
}
