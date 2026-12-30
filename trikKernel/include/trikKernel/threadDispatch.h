/* Copyright 2026 Iakov Kirilenko.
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

#include <QtCore/QHash>
#include <QtCore/QMetaObject>
#include <QtCore/QMutex>
#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <type_traits>

#include <QsLog.h>

namespace trikKernel {

namespace detail {

/// Thread-safe wait-chain registry for deadlock detection.
///
/// Before a BlockingQueuedConnection dispatch, the caller's thread ID is
/// recorded as "waiting for" the target thread's ID. After the dispatch
/// completes, the entry is removed. Before recording, we walk the chain
/// from the target: if any link leads back to the caller, we have a cycle
/// (deadlock) and report it.
///
/// This catches the scenario:
///   Thread B (Brick) → BlockingQueued to Thread C (worker)
///   Thread C → BlockingQueued back to Thread B
/// Without this detection, C blocks forever waiting for B, which is blocked
/// waiting for C.
inline QMutex &blockedMutex()
{
	static QMutex m;
	return m;
}

inline QHash<Qt::HANDLE, Qt::HANDLE> &blockedMap()
{
	static QHash<Qt::HANDLE, Qt::HANDLE> m;
	return m;
}

/// Returns true if dispatching from @p waiter to @p target would create a
/// deadlock cycle. Walks the wait chain: target→X→Y→... If any node in
/// the chain equals waiter, we have a cycle.
/// Must be called with blockedMutex() held.
inline bool wouldDeadlock(Qt::HANDLE waiter, Qt::HANDLE target)
{
	auto it = blockedMap().constFind(target);
	while (it != blockedMap().constEnd()) {
		if (it.value() == waiter) {
			return true;
		}
		it = blockedMap().constFind(it.value());
	}
	return false;
}

/// RAII guard: registers the current thread as waiting for @p obj's thread.
/// On destruction, unregisters. If the dispatch would deadlock, reports
/// via QLOG_ERROR and skips registration — caller checks shouldFallback().
///
/// Usage:
/// @code
///   ScopedBlockingWait guard(obj);
///   if (guard.shouldFallback()) {
///       QLOG_ERROR() << ... << guard.waiter() << guard.target();
///       func();  // direct call fallback
///       return;
///   }
///   QMetaObject::invokeMethod(obj, ...);
/// @endcode
class ScopedBlockingWait
{
public:
	explicit ScopedBlockingWait(const QObject *obj)
		: mWaiter(QThread::currentThreadId())
		, mTarget(obj->thread() ? obj->thread()->currentThreadId() : nullptr)
	{
		if (mTarget) {
			QMutexLocker lock(&blockedMutex());
			if (wouldDeadlock(mWaiter, mTarget)) {
				mDeadlockDetected = true;
				return;
			}
			blockedMap()[mWaiter] = mTarget;
			mRegistered = true;
		}
	}

	~ScopedBlockingWait()
	{
		if (mRegistered) {
			QMutexLocker lock(&blockedMutex());
			blockedMap().remove(mWaiter);
		}
	}

	/// Returns true if this dispatch would create a deadlock cycle.
	bool shouldFallback() const
	{
		return mDeadlockDetected;
	}

	Qt::HANDLE waiter() const
	{
		return mWaiter;
	}
	Qt::HANDLE target() const
	{
		return mTarget;
	}

private:
	Qt::HANDLE mWaiter;
	Qt::HANDLE mTarget;
	bool mRegistered {false};
	bool mDeadlockDetected {false};
};

} // namespace detail

/// Dispatches a callable to a QObject's owning thread if called from a
/// different thread. Avoids boilerplate thread-affinity checks on every
/// public method of a QObject subclass.
///
/// # Design
///
/// Brick's public methods are Q_INVOKABLE / Q_SLOTS accessible from any
/// script thread, but Brick itself is not thread-safe. Every public method
/// needs to execute on Brick's owning thread (the main/GUI thread).
///
/// ensureOnThread replaces the boilerplate:
/// @code
///   if (QThread::currentThread() != thread()) {
///       QMetaObject::invokeMethod(this, ..., Qt::BlockingQueuedConnection);
///       return;
///   }
/// @endcode
/// with a one-liner that wraps the method body in a lambda.
///
/// # Connection type selection
///
/// The default connection is chosen by return type:
/// - **Void** → `Qt::QueuedConnection` (non-blocking, fire-and-forget).
///   The caller continues immediately; the body executes asynchronously on
///   obj's thread. A QPointer guard prevents use-after-free if obj is
///   deleted before the queued lambda runs.
/// - **Non-void** → `Qt::BlockingQueuedConnection` (blocking). The caller
///   waits for the result. No QPointer guard needed — the caller blocks,
///   so obj cannot be deleted during dispatch.
///
/// Override with an explicit template argument when a void method MUST
/// block (e.g., stop() whose caller needs guarantees about completion):
/// @code
///   ensureOnThread<Qt::BlockingQueuedConnection>(this, [this]() {
///       // caller waits
///   });
/// @endcode
///
/// # Deadlock detection
///
/// Every BlockingQueuedConnection dispatch is registered in a global
/// wait-chain map (caller → target). Before registering, we walk the chain
/// from target: if any link leads back to caller, a cycle is detected.
///
/// On detection, QLOG_ERROR reports the deadlock and the dispatch falls
/// through to a direct call. This trades a potential data race for a
/// guaranteed un-hang — the robot continues running (possibly with
/// corrupted state) instead of hanging forever.
///
/// Example detected cycle:
///   Thread B (Brick) → BlockingQueued to Thread C (worker)
///   Thread C → BlockingQueued to Thread B  ← detected, direct call
///
/// # Lambda capture rules
///
/// The lambda is dispatched to another thread. Capture semantics:
/// - **[this]** — safe. The pointer value is copied into the closure.
///   With BlockingQueuedConnection the caller blocks, so `this` is alive.
///   With QueuedConnection a QPointer guard is added automatically.
/// - **[&var]** — DANGEROUS. `var` may be destroyed before the lambda
///   executes. Capture by value: `[var]`.
/// - **[&result, ...]** — used internally for non-void returns. Safe
///   because BlockingQueuedConnection blocks the caller.
///
/// # Caveats
///
/// 1. **Deadlock (undetected)**: If a worker thread calls back to Brick
///    via a *QueuedConnection* signal (not BlockingQueued), there is no
///    deadlock — the signal is queued and processed after the current
///    dispatch completes. Only BlockingQueuedConnection creates deadlock
///    risk, and that is detected by the wait-chain registry.
/// 2. **Silent failure**: If obj's thread has no running event loop,
///    QMetaObject::invokeMethod with QueuedConnection returns false and the
///    lambda is silently discarded. For Brick this is impossible (main
///    thread always runs an event loop). For worker threads, ensure the
///    thread is started before dispatching.
/// 3. **const_cast**: The const QObject* overload uses const_cast to pass
///    obj to invokeMethod. This is safe because invokeMethod only reads
///    the event queue — it does not modify the object. The lambda itself
///    receives the original const-ness through its `this` capture.
/// 4. **Qt::DirectConnection**: Passing this explicitly skips dispatch and
///    executes directly on the caller's thread. Use only when you are
///    certain the caller is on the correct thread.
/// 5. **QPointer overhead**: The guard is created on every void dispatch.
///    QPointer construction/destruction is O(1) and lock-free in practice,
///    so the overhead is negligible.
/// 6. **False negatives**: The wait-chain registry only tracks
///    BlockingQueuedConnection dispatches initiated BY ensureOnThread.
///    A raw QMetaObject::invokeMethod with BlockingQueuedConnection that
///    bypasses ensureOnThread will not be tracked.
/// 7. **ScopedBlockingWait mutex**: The RAII guard locks a global mutex on
///    construction and destruction. Contention is negligible in practice
///    (blocking dispatches are infrequent and short-lived).
///
/// @tparam Connection  Qt connection type override for void methods.
///                     Non-void always uses BlockingQueuedConnection.
/// @param obj          QObject whose thread affinity determines dispatch.
/// @param func         Callable to execute on obj's thread.
/// @return             The return value of func, or void.
template<Qt::ConnectionType Connection = Qt::AutoConnection, typename Func>
auto ensureOnThread(QObject *obj, Func &&func) -> decltype(auto)
{
	using ResultType = decltype(func());

	if (QThread::currentThread() == obj->thread()) {
		return func();
	}

	// Cross-thread: dispatch to obj's event queue.
	if constexpr (std::is_void_v<ResultType>) {
		// Void methods: default to Queued (non-blocking).
		// Override with explicit <Qt::BlockingQueuedConnection>.
		if constexpr (Connection == Qt::BlockingQueuedConnection) {
			detail::ScopedBlockingWait bGuard(obj);
			if (bGuard.shouldFallback()) {
				qWarning() << "ensureOnThread: DEADLOCK DETECTED!"
					   << "Thread" << bGuard.waiter() << "dispatching to" << bGuard.target();
				QLOG_ERROR() << "ensureOnThread: DEADLOCK DETECTED!"
					     << "Thread" << bGuard.waiter() << "dispatching to" << bGuard.target()
					     << ". Making direct call — risk of data race.";
				func();
				return;
			}
			QMetaObject::invokeMethod(obj, std::forward<Func>(func), Qt::BlockingQueuedConnection);
		} else {
			QPointer<QObject> qp(obj);
			QMetaObject::invokeMethod(obj, [qp, func = std::forward<Func>(func)]() {
				if (!qp.isNull()) {
					func();
				}
			}, Qt::QueuedConnection);
		}
		return;
	} else {
		// Non-void: always BlockingQueued (caller needs the value).
		detail::ScopedBlockingWait bGuard(obj);
		if (bGuard.shouldFallback()) {
			qWarning() << "ensureOnThread: DEADLOCK DETECTED!"
				   << "Thread" << bGuard.waiter() << "dispatching to" << bGuard.target();
			QLOG_ERROR() << "ensureOnThread: DEADLOCK DETECTED!"
				     << "Thread" << bGuard.waiter() << "dispatching to" << bGuard.target()
				     << ". Making direct call — risk of data race.";
			return func();
		}
		ResultType result {};
		QMetaObject::invokeMethod(obj, [&result, func = std::forward<Func>(func)]() mutable {
			result = func();
		}, Qt::BlockingQueuedConnection);
		return result;
	}
}

/// const QObject* overload.
/// Avoids const_cast at the call site for const methods.
template<Qt::ConnectionType Connection = Qt::AutoConnection, typename Func>
auto ensureOnThread(const QObject *obj, Func &&func) -> decltype(auto)
{
	return ensureOnThread<Connection>(const_cast<QObject *>(obj), std::forward<Func>(func));
}

} // namespace trikKernel