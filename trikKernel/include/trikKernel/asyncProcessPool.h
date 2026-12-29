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

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QProcess>
#include <QtCore/QStringList>

#include <trikKernel/trikKernelDeclSpec.h>

namespace trikKernel {

/// RAII pool of async QProcess instances with collective kill-on-abort.
///
/// All processes are children of this QObject — Qt's object tree handles
/// ownership and cleanup. Returns QPointer to callers (auto-nulls when
/// process is destroyed, never dangling).
///
/// THREADING CONTRACT:
/// - All operations run on the pool's owner thread (the thread that
///   constructed the pool). No locks — single-thread access discipline.
/// - start() MUST be called from the owner thread (qFatal if violated).
/// - killAll() can be called from any thread: if cross-thread, it marshals
///   itself to the owner thread via QMetaObject::invokeMethod with
///   BlockingQueuedConnection.
/// - The destructor calls killAll(). If the owner thread is not processing
///   events (shutdown race), invokeMethod silently fails and child
///   processes are orphaned — acceptable during process teardown.
///
/// QProcess::finished signals are connected with the pool as context
/// object — Qt auto-disconnects when the pool is destroyed, so no
/// signal handler fires after destruction.
class TRIKKERNEL_EXPORT AsyncProcessPool : public QObject
{
	Q_OBJECT

public:
	explicit AsyncProcessPool(QObject *parent = nullptr);
	~AsyncProcessPool() override;

	/// Starts a process with given args. Process is created as a child of
	/// this pool — Qt handles its lifetime. Returns QPointer that auto-nulls
	/// when the process is destroyed.
	/// @warning Must be called from the pool's owner thread (qFatal otherwise).
	QPointer<QProcess> start(const QStringList &args);

	/// Kills all tracked processes: terminate -> wait -> kill -> wait.
	/// Marshals to the owner thread if called cross-thread.
	Q_INVOKABLE void killAll();

private:
	/// Collective wait: polls all processes in 50ms bursts for up to
	/// timeoutMs. Removes finished processes from the list.
	/// Returns true if all processes stopped, false if any still running.
	bool waitForAll(int timeoutMs = 1000);

	QList<QPointer<QProcess>> mProcesses;
};

}
