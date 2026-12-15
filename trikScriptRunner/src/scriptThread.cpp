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
#ifndef TRIK_NOQSCRIPT
#	include <QScriptValueIterator>
#else
#	include <QtQml/QJSValueIterator>
#endif
#include <QJsonObject>

#include "threading.h"
#include <QsLog.h>

using namespace trikScriptRunner;

ScriptThread::ScriptThread(Threading &threading, QString id, ScriptEngine *engine, QString script, bool ownsEngine)
	: mId(std::move(id))
	, mEngine(engine)
	, mScript(std::move(script))
	, mThreading(threading)
	, mOwnsEngine(ownsEngine)
{
}

ScriptThread::~ScriptThread()
{
	if (!mOwnsEngine) {
		mEngine.take();
	}
}

void ScriptThread::run()
{
	mThreading.releaseThreadInitializationSemaphore();
	QLOG_INFO() << "Started thread" << this;

	#ifndef TRIK_NOQSCRIPT
	qsrand(QDateTime::currentMSecsSinceEpoch());
#else
	std::srand(static_cast<unsigned>(QDateTime::currentMSecsSinceEpoch()));
#endif

#ifndef TRIK_NOQSCRIPT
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
			QLOG_ERROR() << "Uncaught exception with next backtrace" << backtrace;
		}
	} else if (mThreading.inEventDrivenMode()) {
#else
	{
		QJSValue result = mEngine->evaluate(mScript);
		if (!mAborted.loadRelaxed() && result.isError()) {
			mError =
				tr("Line %1: %2")
					.arg(QString::number(result.property("lineNumber").toInt()), result.toString());
			QLOG_ERROR() << "Uncaught exception" << mError;
		}
	}
	if (mThreading.inEventDrivenMode()) {
#endif
		QEventLoop loop;
		connect(this, &ScriptThread::stopRunning, &loop, &QEventLoop::quit, Qt::QueuedConnection);
		loop.exec();
	}

	mEvaluationFinished.storeRelaxed(1);
	if (mOwnsEngine) {
		mEngine.reset();
	}
	QLOG_INFO() << "Ended evaluation, thread" << this;
}

void ScriptThread::abort()
{
	mAborted.storeRelaxed(1);
#ifndef TRIK_NOQSCRIPT
	if (mEvaluationFinished.loadRelaxed()) {
		QLOG_WARN() << "ScriptThread::abort() called but evaluation already finished for thread" << mId;
	} else if (isEvaluating()) {
		mEngine->abortEvaluation();
	} else {
		QLOG_WARN() << "ScriptThread::abort() called but engine is not evaluating for thread" << mId;
	}
#else
	if (mEngine && !mEvaluationFinished.loadRelaxed()) {
		mEngine->setInterrupted(true);
	} else if (mEngine) {
		QLOG_WARN() << "ScriptThread::abort() called but evaluation already finished for thread" << mId;
	}
#endif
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
#ifndef TRIK_NOQSCRIPT
	return mEngine && mEngine->isEvaluating();
#else
	return mEngine != nullptr;
#endif
}

void ScriptThread::onGetVariables(const QString &propertyName)
{
	if (mEngine != nullptr) {
#ifndef TRIK_NOQSCRIPT
		QScriptValueIterator it(mEngine->globalObject().property(propertyName));
#else
		QJSValueIterator it(mEngine->globalObject().property(propertyName));
#endif
		QJsonObject json;
		while (it.hasNext()) {
			it.next();
			json[it.name()] = it.value().toString();
		}
		Q_EMIT variablesReady(json);
	}
}
