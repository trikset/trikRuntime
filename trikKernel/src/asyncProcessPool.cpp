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

#include "trikKernel/asyncProcessPool.h"

#include <QtCore/QMetaObject>
#include <QtCore/QThread>

#include <QsLog.h>

using namespace trikKernel;

AsyncProcessPool::AsyncProcessPool(QObject *parent)
	: QObject(parent)
{
}

AsyncProcessPool::~AsyncProcessPool()
{
	// killAll() marshals to owner thread if called cross-thread.
	// If owner thread is not processing events (shutdown race),
	// invokeMethod silently fails and children are orphaned.
	killAll();
}

QPointer<QProcess> AsyncProcessPool::start(const QStringList &args)
{
	if (QThread::currentThread() != thread()) {
		qFatal("AsyncProcessPool::start called from wrong thread");
		return {};
	}

	if (args.isEmpty()) {
		QLOG_ERROR() << "AsyncProcessPool::start called with empty args";
		return {};
	}

	auto *process = new QProcess(this); // child of pool — Qt-owned lifetime

	// Auto-remove from tracking when process finishes naturally.
	// Context = this: Qt auto-disconnects when pool is destroyed,
	// so this lambda never fires after the pool is gone.
	QObject::connect(process, &QProcess::finished, this,
		[this, process]() { mProcesses.removeAll(QPointer<QProcess>(process)); });

	process->start(args.first(), args.mid(1));
	mProcesses.append(QPointer<QProcess>(process));

	return {process};
}

void AsyncProcessPool::killAll()
{
	// Marshal to owner thread if called cross-thread.
	if (QThread::currentThread() != thread()) {
		QMetaObject::invokeMethod(this, "killAll", Qt::BlockingQueuedConnection);
		return;
	}

	if (mProcesses.isEmpty()) {
		return;
	}

	// Phase 1: terminate all
	for (auto &&ptr : mProcesses) {
		if (ptr) {
			ptr->terminate();
		}
	}

	// Phase 2: wait for polite shutdown
	if (!waitForAll()) {
		// Phase 3: kill remaining
		for (auto &&ptr : mProcesses) {
			if (ptr && ptr->state() == QProcess::Running) {
				ptr->kill();
			}
		}
		// Phase 4: final wait
		waitForAll();
	}

	// Report any processes that still didn't stop
	for (auto &&ptr : mProcesses) {
		if (ptr && ptr->state() != QProcess::NotRunning) {
			QLOG_ERROR() << "Failed to stop async process:" << ptr->program() << ptr->arguments();
		}
	}

	mProcesses.clear();
}

bool AsyncProcessPool::waitForAll(int timeoutMs)
{
	constexpr int stepMs = 50;
	const int maxAttempts = timeoutMs / stepMs;

	for (int attempt = 0; attempt < maxAttempts && !mProcesses.isEmpty(); ++attempt) {
		QList<QPointer<QProcess>> remaining;
		for (auto &&ptr : mProcesses) {
			if (ptr && !ptr->waitForFinished(stepMs)) {
				remaining.append(ptr); // still running, keep tracking
			}
			// else: process finished or was destroyed — don't re-add
		}
		mProcesses = remaining;
	}

	return mProcesses.isEmpty();
}
