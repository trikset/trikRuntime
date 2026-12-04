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

#include <memory>
#include <vector>

#include <QtCore/QMutex>
#include <QtCore/QThread>
#include <QtCore/QString>
#include <QtCore/QVector>
#include <QtCore/QWaitCondition>

#include <trikHal/rknnSessionInterface.h>

namespace trikHal {
class HardwareAbstractionInterface;
}

namespace trikControl {

/// Runs one loaded .rknn model on the NPU on its own thread.
///
/// The only reason this class exists is to overlap the (blocking) NPU run with
/// CPU work on the caller's thread: the client fills a free context's input
/// dma-buf, submit()s it, and keeps decoding previously finished outputs while
/// the NPU works on the new frame. RK3568 has a single NPU core, so runs are
/// serialized on one thread; the pool of contexts (rknn_dup_context, shared
/// weights) is what allows the caller to keep the NPU busy across a decode.
///
/// Lifecycle: load() once (before start), acquire()/submit()/tryReap()/release()
/// per frame from a single client thread, drain() on stop. All public methods
/// except the NPU thread internals are meant for one client thread at a time.
///
/// Context states: Free -> Claimed (client fills input) -> Queued (NPU) ->
/// Done (client may read views) -> Free after release().
class NpuExecutor : private QThread
{
public:
	explicit NpuExecutor(trikHal::HardwareAbstractionInterface &hal);
	~NpuExecutor() override;

	/// Loads @p modelPath and creates @p contextCount independent contexts (the
	/// extra ones share weights via rknn_dup_context when supported). Drains any
	/// previous model first. Returns false and fills @p error on failure.
	bool load(const QString &modelPath, int contextCount, QString *error);

	/// Input/output tensor descriptions of the loaded model. Only valid after a
	/// successful load().
	[[nodiscard]] const trikHal::RknnTensorInfo &inputInfo() const;
	[[nodiscard]] const QVector<trikHal::RknnTensorInfo> &outputInfo() const;

	/// Leases a free context for filling its input dma-buf, or returns nullptr
	/// when every context is busy. The caller then submit()s or release()s it.
	[[nodiscard]] trikHal::RknnSessionInterface *acquire();

	/// Queues @p session (obtained from acquire()) for the NPU thread. The
	/// input buffer must already be written; this does not block.
	void submit(trikHal::RknnSessionInterface *session);

	/// Returns the next finished context (whose views() the caller may read),
	/// or nullptr when none has finished yet. Does not block.
	[[nodiscard]] trikHal::RknnSessionInterface *tryReap();

	/// Returns a reaped context to the pool after its outputs have been
	/// consumed.
	void release(trikHal::RknnSessionInterface *session);

	/// Blocks until every queued/running context has finished and returns them
	/// to the pool. Used on stop/reload.
	void drain();

private:
	enum class State { Free, Claimed, Queued, Done };

	struct Slot {
		std::unique_ptr<trikHal::RknnSessionInterface> session;
		State state = State::Free;
	};

	/// NPU thread body: pops queued slots, runs them serially, marks Done.
	void run() override;

	/// Finds the first slot in @p state. Caller must hold mMutex.
	[[nodiscard]] Slot *find(State state);

	trikHal::HardwareAbstractionInterface &mHal;

	/// Loaded model contexts and their state. Guarded by mMutex.
	std::vector<Slot> mSlots;
	/// Contexts waiting to run on the NPU thread. Guarded by mMutex.
	std::vector<Slot *> mQueue;

	QMutex mMutex;
	/// Wakes the NPU thread when a slot is queued or a stop is requested.
	QWaitCondition mQueued;
	/// Signalled on every state change so drain() can wait for a quiet pool.
	QWaitCondition mChanged;

	bool mStop = false;
};

} // namespace trikControl
