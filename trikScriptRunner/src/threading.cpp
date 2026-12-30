/* Copyright 2014 CyberTech Labs Ltd.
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

#include "threading.h"

#include <QtCore/QEventLoop>
#include <QtCore/QElapsedTimer>
#include <QtScript/QScriptValueIterator>
#include <QJsonObject>

#include "scriptEngineWorker.h"
#include "src/utils.h"
#include "src/scriptThread.h"

#include <QsLog.h>

using namespace trikScriptRunner;

Threading::Threading(ScriptEngineWorker *scriptWorker, TrikScriptControlInterface &scriptControl)
	: QObject(scriptWorker)
	, mScriptWorker(scriptWorker)
	, mScriptControl(scriptControl)
{
}

Threading::~Threading()
{
	reset();
}

void Threading::startMainThread(const QString &script)
{
	mScript = script;
	mErrorMessage.clear();
	mFinishedThreads.clear();
	mPreventFromStart.clear();

	const QRegExp mainRegexp(R"#((.*var main\s*=\s*\w*\s*function\(.*\).*)|(.*function\s+%1\s*\(.*\).*))#");
	const bool needCallMain = mainRegexp.exactMatch(script) && !script.trimmed().endsWith("main();");

	auto e = mScriptWorker->createScriptEngine(true);
	startThread(mMainThreadName, e, needCallMain ? script + "\nmain();" : script);
}

void Threading::startThread(const QScriptValue &threadId, const QScriptValue &function)
{
	// Check if the calling engine is a Python engine — Python threading is not supported.
	// PythonQt's interpreter is not re-entrant and not thread-safe for concurrent evaluation.
	auto *engine = function.engine();
	if (engine->globalObject().property("_trik_brick_cpp").isValid()) {
		// Python engine detected — return error
		QScriptContext *context = engine->currentContext();
		if (context) {
			context->throwError(QScriptContext::SyntaxError,
				"Threading is not supported in Python scripts");
		}
		return;
	}

	// Clone the engine for the new thread. copyRecursivelyTo copies the global
	// object (primitives value-copied, QObjects shared, functions re-registered).
	const QString fnScript = "(" + function.toString() + ")()";
	auto *clonedEngine = cloneEngine(engine, fnScript);
	if (!clonedEngine) {
		QLOG_ERROR() << "[ScriptRunner] Failed to clone engine for thread" << threadId.toString();
		return;
	}
	startThread(threadId.toString(), clonedEngine, fnScript);
}

void Threading::startThread(const QString &threadId, ScriptEngine *engine, const QString &script)
{
	QMutexLocker resetMutexLocker(&mResetMutex);

	if (mResetStarted) {
		QLOG_WARN() << "[ScriptRunner] Can't start new thread" << threadId << "with engine" << engine
			    << "due to reset";
		delete engine;
		return;
	}

	QMutexLocker threadsMutexLocker(&mThreadsMutex);
	if (mThreads.contains(threadId)) {
		if (mThreads[threadId]->isRunning()) {
			QLOG_ERROR() << "[ScriptRunner] Attempt to create a thread with an already occupied id"
				     << threadId;
			mErrorMessage = tr("Attempt to create a thread with an already occupied id %1").arg(threadId);
			mThreads[threadId]->abort();
			return;
		}

		QLOG_INFO() << "[ScriptRunner] Thread" << threadId << "finished, cleanup pending, re-creating";
		mThreads.remove(threadId);
	}

	if (mPreventFromStart.contains(threadId)) {
		QLOG_INFO() << "[ScriptRunner] Thread create prevented for" << threadId << "(kill was pending)";
		mPreventFromStart.remove(threadId);
		mFinishedThreads.insert(threadId);
		return;
	}

	QLOG_INFO() << "[ScriptRunner] Thread created:" << threadId;
	QLOG_INFO() << "Starting new thread" << threadId << "with engine" << engine;
	auto thread = new ScriptThread(*this, threadId, engine, script);
	engine->moveToThread(thread);

	connect(&mScriptControl, &TrikScriptControlInterface::quitSignal, thread, &ScriptThread::stopRunning,
		Qt::QueuedConnection);
	if (threadId == mMainThreadName) {
		connect(this, &Threading::getVariables, thread, &ScriptThread::onGetVariables);
		connect(thread, &ScriptThread::variablesReady, this, &Threading::variablesReady);
	}

	mThreads[threadId].reset(thread);
	mFinishedThreads.remove(threadId);

	thread->setObjectName(engine->metaObject()->className());
	connect(thread, &QThread::finished, this, [this, threadId]() { threadFinished(threadId); },
		Qt::QueuedConnection);
	mThreadInitializationSemaphore.acquire(1);
	thread->start();
	QSemaphoreReleaser _(mThreadInitializationSemaphore);
	mThreadInitializationSemaphore.acquire(1);
	QLOG_INFO() << "[ScriptRunner] Thread state:" << threadId << "-> running";
}

void Threading::waitForAll()
{
	QMutexLocker locker(&mThreadsMutex);
	++mWaitForAllNesting;
	QLOG_INFO() << "[ScriptRunner] waitForAll called, nesting:" << mWaitForAllNesting;

	QEventLoop wait;
	connect(this, &Threading::finished, &wait, &QEventLoop::quit);
	auto hasThreads = !mThreads.isEmpty();
	locker.unlock();
	if (hasThreads) {
		wait.exec();
	}

	locker.relock();
	--mWaitForAllNesting;
}

void Threading::joinThread(const QString &threadId)
{
	QLOG_INFO() << "[ScriptRunner] Thread join:" << threadId;
	QMutexLocker resetLocker(&mResetMutex);
	if (mResetStarted) {
		return;
	}
	QMutexLocker threadsMutexLocker(&mThreadsMutex);
	// Register the waiter under mThreadsMutex before reset can wake it.
	resetLocker.unlock();

	if (mFinishedThreads.contains(threadId)) {
		return;
	}

	if (!mThreads.contains(threadId) || !mThreads[threadId]->isRunning()) {
		if (!mJoinWaiters.contains(threadId)) {
			mJoinWaiters[threadId] = new QWaitCondition();
		}
		QWaitCondition *waiter = mJoinWaiters[threadId];
		if (!waiter->wait(&mThreadsMutex, 5000) && !mFinishedThreads.contains(threadId)) {
			QLOG_WARN() << "[ScriptRunner] joinThread timed out after 5s for thread" << threadId;
		}
		return;
	}

	auto thread = mThreads[threadId];
	threadsMutexLocker.unlock();
	if (!thread->wait(2000)) {
		QLOG_WARN() << "[ScriptRunner] joinThread: thread" << threadId
			    << "did not finish after 2s, terminating as last resort";
		thread->terminate();
		// Retry loop in case terminate() takes time (e.g. under ASan).
		for (int i = 0; i < 10 && !thread->wait(1000); ++i) {
			QLOG_WARN() << "[ScriptRunner] joinThread: waiting for" << threadId
				    << "to stop after terminate, attempt" << (i + 2);
		}
		// Direct cleanup: thread was terminated, remove from tracking.
		// threadFinished() queued-event may never arrive (terminate killed
		// the event loop), and even if it does it will see the thread is
		// gone and return early.
		{
			QMutexLocker locker(&mThreadsMutex);
			if (mThreads.contains(threadId)) {
				mThreads.take(threadId);
				mFinishedThreads.insert(threadId);
			}
			if (mJoinWaiters.contains(threadId)) {
				mJoinWaiters[threadId]->wakeAll();
			}
		}
	}
}

ScriptEngine *Threading::cloneEngine(ScriptEngine *engine, const QString &script)
{
	Q_UNUSED(script)
	return mScriptWorker->copyScriptEngine(engine);
}

void Threading::reset()
{
	mResetMutex.lock();
	if (mResetStarted) {
		QLOG_WARN() << "[ScriptRunner] Threading::reset: mResetStarted already true (possible race)";
		mResetMutex.unlock();
		return;
	}

	// Check for ScriptThread re-entrancy BEFORE claiming the reset flag.
	// If called from within a ScriptThread, queue reset to the worker thread
	// (where Threading lives) to avoid destroying the QThread from within its
	// own run() context.
	{
		QMutexLocker locker(&mThreadsMutex);
		for (auto &&t : mThreads) {
			if (t.data() == QThread::currentThread()) {
				mResetMutex.unlock();
				QLOG_INFO()
					<< "[ScriptRunner] Thread state: main -> reset (re-queued from ScriptThread)";
				QMetaObject::invokeMethod(this, &Threading::reset, Qt::QueuedConnection);
				return;
			}
		}
	}

	mResetStarted = true;
	mResetMutex.unlock();
	QLOG_INFO() << "[ScriptRunner] Thread state: main -> reset";

	mMessageMutex.lock();
	for (auto &&condition : mMessageQueueConditions) {
		condition->wakeAll();
	}

	mMessageMutex.unlock();
	mThreadsMutex.lock();

	for (auto &&thread : mThreads) {
		mScriptControl.reset(); // TODO: find more sophisticated solution to prevent waiting after abortion
		thread->abort();
	}

	// Reset cancels pending joins, including joins for threads that never started.
	for (auto *waiter : mJoinWaiters) {
		waiter->wakeAll();
	}

	mFinishedThreads.clear();
	mThreadsMutex.unlock();
	mScriptControl.reset();

	// Wait for threads to finish directly (not via waitForAll, which has a
	// re-entrancy guard that returns immediately when called from within
	// doRun()'s nested event loop during rapid run/abort cycles).
	{
		QEventLoop wait;
		QObject::connect(this, &Threading::finished, &wait, &QEventLoop::quit);
		QMutexLocker locker(&mThreadsMutex);
		auto hasThreads = !mThreads.isEmpty();
		locker.unlock();
		if (hasThreads) {
			wait.exec();
		}
	}

	// Ensure all threads have actually stopped before mThreads is destroyed.
	for (auto &&thread : mThreads) {
		if (thread->isRunning()) {
			if (!thread->wait(5000)) {
				QLOG_WARN()
					<< "[ScriptRunner] Thread" << thread->id() << "did not finish within 5000ms";
			}
		}
	}

	qDeleteAll(mMessageQueueMutexes);
	qDeleteAll(mMessageQueueConditions);
	mMessageQueueMutexes.clear();
	mMessageQueueConditions.clear();
	mMessageQueues.clear();

	qDeleteAll(mJoinWaiters);
	mJoinWaiters.clear();

	QLOG_INFO() << "[ScriptRunner] Thread state: reset -> idle";
	QMutexLocker resetLocker(&mResetMutex);
	mResetStarted = false;
}

void Threading::cleanupTimers()
{
	mScriptControl.cleanupTimers();
}

void Threading::threadFinished(const QString &id)
{
	QLOG_INFO() << "[ScriptRunner] Thread state:" << id << "-> finished";

	QLOG_INFO() << "Finishing thread" << id;

	QMutexLocker resetLocker(&mResetMutex);
	QMutexLocker threadsLocker(&mThreadsMutex);
	if (!mThreads.contains(id)) {
		QLOG_WARN() << "[ScriptRunner] threadFinished called for unknown thread" << id;
		return;
	}

	auto thread = mThreads.take(id);
	mFinishedThreads.insert(id);
	if (!thread->error().isEmpty() && mErrorMessage.isEmpty()) {
		mErrorMessage = thread->error();
	}

	QLOG_INFO() << "Thread" << id << "has finished, thread object" << thread;
	if (mJoinWaiters.contains(id)) {
		mJoinWaiters[id]->wakeAll();
	}
	threadsLocker.unlock();
	resetLocker.unlock();

	thread->wait();

	if (!mErrorMessage.isEmpty()) {
		reset();
	}

	if (mThreads.isEmpty()) {
		Q_EMIT finished();
	}
}

void Threading::sendMessage(const QString &threadId, const QScriptValue &message)
{
	if (!tryLockReset()) {
		QLOG_WARN() << "[ScriptRunner] sendMessage skipped for thread" << threadId << "due to reset";
		return;
	}

	mMessageMutex.lock();
	if (!mMessageQueueConditions.contains(threadId)) {
		mMessageQueueMutexes[threadId] = new QMutex();
		mMessageQueueConditions[threadId] = new QWaitCondition();
	}

	// Store as string — QScriptValue is engine-specific and cannot be used
	// across cloned engines. The receiver reconstructs a QScriptValue from
	// the string using its own engine.
	mMessageQueues[threadId].enqueue(message.toString());
	mMessageQueueConditions[threadId]->wakeOne();
	mMessageMutex.unlock();

	mResetMutex.unlock();
}

QScriptValue Threading::receiveMessage(bool waitForMessage)
{
	if (!tryLockReset()) {
		QLOG_WARN() << "[ScriptRunner] receiveMessage skipped due to reset";
		return {};
	}

	auto *currentThread = qobject_cast<ScriptThread *>(QThread::currentThread());
	if (!currentThread) {
		QLOG_ERROR() << "[ScriptRunner] receiveMessage called from non-ScriptThread";
		return {};
	}
	const QString threadId = currentThread->id();
	mMessageMutex.lock();
	if (!mMessageQueueConditions.contains(threadId)) {
		mMessageQueueMutexes[threadId] = new QMutex();
		mMessageQueueConditions[threadId] = new QWaitCondition();
	}

	QMutex *mutex = mMessageQueueMutexes[threadId];
	QWaitCondition *condition = mMessageQueueConditions[threadId];
	QQueue<QString> &queue = mMessageQueues[threadId];
	mMessageMutex.unlock();

	mutex->lock();
	if (queue.isEmpty()) {
		mResetMutex.unlock();
		if (!waitForMessage) {
			mutex->unlock();
			return {QString()};
		}

		condition->wait(mutex);
		if (!tryLockReset()) {
			mutex->unlock();
			return {};
		}
	}

	mutex->unlock();
	QString stored = queue.dequeue();
	mResetMutex.unlock();
	// Reconstruct QScriptValue in the receiver's engine — the stored string
	// is cross-engine compatible whereas the original QScriptValue was not.
	if (currentThread->engine()) {
		return currentThread->engine()->toScriptValue(stored);
	}
	return {};
}

void Threading::killThread(const QString &threadId)
{
	QLOG_INFO() << "[ScriptRunner] Thread kill:" << threadId;
	if (!tryLockReset()) {
		QLOG_WARN() << "[ScriptRunner] killThread skipped for thread" << threadId << "due to reset";
		return;
	}

	mThreadsMutex.lock();
	if (!mThreads.contains(threadId)) {
		if (!mFinishedThreads.contains(threadId)) {
			QLOG_INFO() << "[ScriptRunner] killThread: thread not started yet," << threadId
				    << "prevented from starting";
			mPreventFromStart.insert(threadId);
		} else {
			QLOG_INFO() << "[ScriptRunner] killThread: already finished thread" << threadId << "ignored";
		}
	} else {
		QLOG_INFO() << "[ScriptRunner] killThread: aborting thread" << threadId;
		mThreads[threadId]->abort();
		// killThread is asynchronous — thread finishes naturally, threadFinished() cleans up.
		// terminate() is NOT called: it's dangerous (Qt docs: "discouraged, can leave mutexes locked")
		// and if it succeeds, the thread's event loop dies, so the Qt::QueuedConnection
		// for threadFinished() never fires, leaving a zombie entry in mThreads.
	}

	mThreadsMutex.unlock();
	mResetMutex.unlock();
}

QString Threading::errorMessage() const
{
	return mErrorMessage;
}

bool Threading::tryLockReset()
{
	mResetMutex.lock();
	if (mResetStarted) {
		QLOG_WARN() << "[ScriptRunner] tryLockReset: mResetStarted already true (possible race)";
		mResetMutex.unlock();
		return false;
	}
	return true;
}

bool Threading::inEventDrivenMode() const
{
	return mScriptControl.isInEventDrivenMode();
}
