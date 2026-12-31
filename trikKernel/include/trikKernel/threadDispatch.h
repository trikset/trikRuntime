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

inline QMutex &blockedMutex()
{
	static QMutex m;
	return m;
}

inline QHash<QThread *, QThread *> &blockedMap()
{
	static QHash<QThread *, QThread *> m;
	return m;
}

inline bool wouldDeadlock(QThread *waiter, QThread *target)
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
/// On destruction, unregisters. Logs on deadlock detection.
class ScopedBlockingWait
{
public:
	explicit ScopedBlockingWait(const QObject *obj)
		: mWaiter(QThread::currentThread())
		, mTarget(obj->thread())
	{
		if (mTarget) {
			QMutexLocker lock(&blockedMutex());
			if (wouldDeadlock(mWaiter, mTarget)) {
				mDeadlockDetected = true;
				logDeadlock();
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

	bool shouldFallback() const
	{
		return mDeadlockDetected;
	}

private:
	void logDeadlock() const
	{
		const auto msg = QStringLiteral("ensureOnThread: DEADLOCK DETECTED! Thread %1 dispatching to %2")
		                         .arg(QString::number(reinterpret_cast<quintptr>(mWaiter), 16))
		                         .arg(QString::number(reinterpret_cast<quintptr>(mTarget), 16));
		qWarning() << msg;
#if defined(QLOG_ERROR)
		QLOG_ERROR() << msg;
#endif
	}

	QThread *mWaiter;
	QThread *mTarget;
	bool mRegistered {false};
	bool mDeadlockDetected {false};
};

} // namespace detail

/// Cross-thread safety note for trivial getters
///
/// ensureOnThread must NOT wrap methods that only return a stored pointer
/// or read-only member data with no side effects. On all target platforms
/// these are safe to call from any thread without dispatch:
///
///   ARM926EJ-S (TRIK robot): 32-bit AHB bus, single beat per aligned
///     LDR, single-core (no SMP). Pointer read is atomic on this silicon.
///   x86_64 (desktop dev):    Intel/AMD guarantee aligned pointer reads.
///   AArch64 (macOS, Linux):  ARMv8 guarantees single-copy atomicity.
///
/// Wrapping a trivial getter with ensureOnThread introduces a real
/// deadlock risk when called from a worker thread during init while the
/// main thread is blocked in waitUntilInited().
///
/// Guideline: use ensureOnThread on methods that access hardware or
/// mutate state. Leave trivial getters as direct returns with a
/// "// safe cross-thread getter" comment.

/// Dispatches a callable to a QObject's owning thread if called from a
/// different thread. On the correct thread already -> direct execution.
///
/// @tparam Dispatch  Controls blocking behavior when cross-thread:
///   Qt::AutoConnection (default): void -> Queued (fire-and-forget),
///     non-void -> BlockingQueued (blocking).
///   Qt::BlockingQueuedConnection: always blocking (void methods that
///     must complete before caller continues).
///   Qt::QueuedConnection: always non-blocking, void only.
///   Qt::DirectConnection: static_assert rejects — call func() directly.
///
/// @param obj  QObject whose thread affinity determines dispatch.
/// @param func Callable to execute on obj's thread.
/// @return     The return value of func, or void.
template<Qt::ConnectionType Dispatch = Qt::AutoConnection, typename Func>
auto ensureOnThread(QObject *obj, Func &&func) -> decltype(auto)
{
	static_assert(Dispatch != Qt::DirectConnection, "ensureOnThread: DirectConnection is not supported. "
							"Call func() directly instead.");

	using ResultType = decltype(func());

	// Same thread: direct execution for all dispatch modes.
	if (QThread::currentThread() == obj->thread()) {
		return func();
	}

	// Cross-thread dispatch.
	if constexpr (std::is_void_v<ResultType>) {
		// Void + explicit BlockingQueued -> blocking dispatch.
		// Void + Auto/Queued -> Queued dispatch (fire-and-forget).
		if constexpr (Dispatch == Qt::BlockingQueuedConnection) {
			detail::ScopedBlockingWait bGuard(obj);
			if (bGuard.shouldFallback()) {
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
		// Non-void: always blocking (caller needs the value).
		detail::ScopedBlockingWait bGuard(obj);
		if (bGuard.shouldFallback()) {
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
template<Qt::ConnectionType Dispatch = Qt::AutoConnection, typename Func>
auto ensureOnThread(const QObject *obj, Func &&func) -> decltype(auto)
{
	return ensureOnThread<Dispatch>(const_cast<QObject *>(obj), std::forward<Func>(func));
}

} // namespace trikKernel