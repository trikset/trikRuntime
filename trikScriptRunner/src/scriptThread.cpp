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

#include "scriptThread.h"

#include <QtCore/QEventLoop>
#include <QtCore/QDateTime>
#include <QtCore/QRandomGenerator>
#include <QtCore/QTimer>
#include <QScriptValueIterator>
#include <QJsonObject>

#include "threading.h"
#include <QsLog.h>

using namespace trikScriptRunner;

ScriptThread::ScriptThread(Threading &threading, QString id, ScriptEngine *engine, QString script)
	: mId(std::move(id))
	, mEngine(engine)
	, mScript(std::move(script))
	, mThreading(threading)
{
}

ScriptThread::~ScriptThread() = default;

void ScriptThread::run()
{
	mThreading.releaseThreadInitializationSemaphore();
	QLOG_INFO() << "Started thread" << this;

	qsrand(QDateTime::currentMSecsSinceEpoch());

	// Pre-setup event loop for event-driven mode so the stopRunning signal
	// is captured even if emitted during evaluate() (before we'd normally
	// create the loop). The connection is DirectConnection since we're on
	// the managed thread; quit() is thread-safe if called from another thread.
	QEventLoop loop;
	connect(this, &ScriptThread::stopRunning, &loop, &QEventLoop::quit, Qt::DirectConnection);

	// If killThread() → abort() was called before run() entered evaluation,
	// mAborted is set but isEvaluating() was false, so abortEvaluation()
	// was never called on the engine. Check preemptively so the engine
	// starts in the aborted state and the infinite loop terminates.
	if (mAborted.loadRelaxed()) {
		mEngine->abortEvaluation();
	}

	mEngine->evaluate(mScript);

	if (mEngine->hasUncaughtException()) {
		if (!mAborted.loadRelaxed()) {
			const auto line = mEngine->uncaughtExceptionLineNumber();
			const auto &message = mEngine->uncaughtException().toString();
			const auto &backtrace = mEngine->uncaughtExceptionBacktrace();
			mError = tr("Line %1: %2").arg(QString::number(line), message);
			if (!backtrace.isEmpty()) {
				mError += "\n" + backtrace.join('\n');
			}
			QLOG_ERROR() << "[ScriptRunner] Script error:" << message << "at line" << line;
		}
	} else if (mThreading.inEventDrivenMode()) {
		// Poll inEventDrivenMode so the loop exits promptly when stopScript()
		// → reset() sets mInEventDrivenMode=false, even if the stopRunning
		// signal-to-signal chain is not delivered across threads.
		QTimer pollTimer;
		pollTimer.setInterval(50);
		pollTimer.setSingleShot(true);
		QObject::connect(&pollTimer, &QTimer::timeout, &loop, &QEventLoop::quit);
		while (mThreading.inEventDrivenMode()) {
			pollTimer.start();
			loop.exec();
		}
	}

	mEvaluationFinished.storeRelaxed(1);
	// Clean up timers on this thread before exiting. The worker's reset()
	// runs on a different thread and would produce cross-thread Qt warnings
	// if it tried to stop or delete timers from there.
	mThreading.cleanupTimers();
	QLOG_INFO() << "Ended evaluation, thread" << this;
}

void ScriptThread::abort()
{
	mAborted.storeRelaxed(1);
	if (mEvaluationFinished.loadRelaxed()) {
		// Demoted to DEBUG — fires on every normal abort/restart cycle.
		QLOG_DEBUG() << "ScriptThread::abort() called but evaluation already finished for thread" << mId;
	} else if (isEvaluating()) {
		mEngine->abortEvaluation();
	} else {
		QLOG_WARN() << "ScriptThread::abort() called but engine is not evaluating for thread" << mId;
	}
	Q_EMIT stopRunning();
}

QString ScriptThread::id() const
{
	return mId;
}

QString ScriptThread::error() const
{
	return mError;
}

bool ScriptThread::isEvaluating() const
{
	return mEngine && mEngine->isEvaluating();
}

void ScriptThread::onGetVariables(const QString &propertyName)
{
	if (mEngine != nullptr) {
		QScriptValueIterator it(mEngine->globalObject().property(propertyName));
		QJsonObject json;
		while (it.hasNext()) {
			it.next();
			json[it.name()] = it.value().toString();
		}
		Q_EMIT variablesReady(json);
	}
}
