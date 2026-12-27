/* Copyright 2013 - 2016 Yurii Litvinov, CyberTech Labs Ltd.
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

#include "scriptEngineWorker.h"

#ifndef TRIK_NOQSCRIPT
#	include <QtScript/QScriptEngine>
#	include <QtScript/QScriptValueIterator>
#else
#	include <QtQml/QJSEngine>
#	include <QtQml/QJSValueIterator>
#	include <QtQml/QQmlEngine>
#endif

#include <QtCore/QElapsedTimer>
#include <QtCore/QPointer>
#include <QtCore/QFile>
#include <QtCore/QVector>
#include <QtCore/QTextStream>
#include <QtCore/QMetaMethod>
#include <QtCore/QStringBuilder>
#include <QtCore/QThread>
#include <trikKernel/fileUtils.h>
#include <trikKernel/paths.h>
#include "trikScriptRunnerInterface.h"
#ifndef TRIK_NOQSCRIPT
#	include "scriptable.h"
#endif
#include "utils.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QRegularExpression>
#include <QsLog.h>

// Register ScriptValue under its typedef name so the meta-object system
// recognizes it in Q_INVOKABLE declarations regardless of which type
// ScriptValue resolves to (QJSValue or QScriptValue).
static const auto s_registeredScriptValueType = qRegisterMetaType<ScriptValue>("ScriptValue");

#define REGISTER_METATYPE_FOR_ENGINE(TYPE) Scriptable<TYPE>::registerMetatype(engine);

using namespace trikScriptRunner;

constexpr auto scriptEngineWorkerName = "__scriptEngineWorker";

#ifndef TRIK_NOQSCRIPT
// Built-in scripting functions — native QScriptEngine::FunctionSignature
// (need QScriptContext for argument access and engine thread checks).
// Bypass the unified ScriptFunctionSignature adapter.

static QScriptValue include(QScriptContext *context, QScriptEngine *engine)
{
	const auto &filename = context->argument(0).toString();

	const auto &scriptValue = engine->globalObject().property(scriptEngineWorkerName);
	if (auto scriptWorkerValue = qobject_cast<ScriptEngineWorker *>(scriptValue.toQObject())) {
		// If called from a ScriptThread, dispatch to the worker thread.
		// evalInclude accesses worker state (mWorkingDirectory, emits signals).
		if (QThread::currentThread() != scriptWorkerValue->thread()) {
			QMetaObject::invokeMethod(scriptWorkerValue, [scriptWorkerValue, filename, engine]() {
				scriptWorkerValue->evalInclude(filename, engine);
			}, Qt::BlockingQueuedConnection);
		} else {
			scriptWorkerValue->evalInclude(filename, engine);
		}
	}

	return {};
}

static QScriptValue print(QScriptContext *context, QScriptEngine *engine)
{
	QString result;
	result.reserve(100000);
	int argumentCount = context->argumentCount();
	for (int i = 0; i < argumentCount; ++i) {
		std::function<QString(const QVariant &)> prettyPrinter = [&prettyPrinter](QVariant const &elem) {
			auto const &arrayPrettyPrinter = [&prettyPrinter](const QVariantList &array) {
				qint32 arrayLength = array.length();

				if (arrayLength == 0) {
					return QString("[]");
				}

				QString res;
				res.reserve(100000);
				res.append("[" % prettyPrinter(array.first()));

				for (auto i = 1; i < arrayLength; ++i) {
					res.append(", " % prettyPrinter(array.at(i)));
				}

				res.append("]");
				return res;
			};

			return elem.canConvert(QMetaType::QVariantList) ? arrayPrettyPrinter(elem.toList())
			                                                : elem.toString();
		};
		QScriptValue argument = context->argument(i);
		result.append(prettyPrinter(argument.toVariant()));
	}

	auto scriptValue = engine->globalObject().property("script");

	if (auto script = qobject_cast<TrikScriptControlInterface *>(scriptValue.toQObject())) {
		result.append('\n');
		QMetaObject::invokeMethod(script, [script, result]() { Q_EMIT script->textInStdOut(result); },
			Qt::QueuedConnection);
		/// In case of user loop with `print' this gives some time for events to be processed
		script->wait(0);
	}

	return engine->toScriptValue(result);
}

#else // TRIK_NOQSCRIPT — QJSEngine builtins
// In QJSEngine path, builtins look up the engine from the per-thread hash.

#endif // TRIK_NOQSCRIPT

ScriptEngine *ScriptEngineWorker::engineForThread()
{
	QMutexLocker locker(&mScriptEnginesMutex);
	return mScriptEngines.value(QThread::currentThreadId()).data();
}

void ScriptEngineWorker::registerEngineForCurrentThread(ScriptEngine *engine)
{
	QMutexLocker locker(&mScriptEnginesMutex);
	mScriptEngines[QThread::currentThreadId()] = engine;
}

ScriptEngineWorker::ScriptEngineWorker(trikControl::BrickInterface *brick, trikNetwork::MailboxInterface *mailbox,
	TrikScriptControlInterface *scriptControl)
	: mBrick(brick)
	, mMailbox(mailbox)
	, mScriptControl(scriptControl)
	, mThreading(this, *scriptControl)
	, mWorkingDirectory(trikKernel::Paths::userScriptsPath())
{
#ifndef TRIK_NOQSCRIPT
	// Internal builtins registered directly as native callbacks, bypassing the adapter.
	mRegisteredUserFunctions["print"] = print;
	mRegisteredUserFunctions["include"] = include;
#else
	// QJSEngine builtins registered as ScriptFunctionSignature lambdas.
	{
		QMutexLocker locker(&mAdaptedFunctionsMutex);
		mAdaptedUserFunctions["print"] = std::make_shared<ScriptFunctionSignature>(
			[this](ScriptValue /*thisObj*/, const QVector<ScriptValue> &args) -> ScriptValue {
			auto *engine = engineForThread();
			if (!engine) {
				return ScriptValue();
			}
			QString result;
			result.reserve(100000);
			for (const auto &arg : args) {
				result.append(arg.toString());
			}
			auto scriptVal = engine->globalObject().property("script");
			if (auto script = qobject_cast<TrikScriptControlInterface *>(scriptVal.toQObject())) {
				result.append('\n');
				QMetaObject::invokeMethod(script, [script, result]() {
					Q_EMIT script->textInStdOut(result);
				}, Qt::QueuedConnection);
				script->wait(0);
			}
			return ScriptValue();
		});
		mAdaptedUserFunctions["include"] = std::make_shared<ScriptFunctionSignature>(
			[this](ScriptValue /*thisObj*/, const QVector<ScriptValue> &args) -> ScriptValue {
			auto *engine = engineForThread();
			if (!engine) {
				return ScriptValue();
			}
			const auto &filename = args[0].toString();
			auto *worker = dynamic_cast<ScriptEngineWorker *>(
				engine->globalObject().property(scriptEngineWorkerName).toQObject());
			if (worker) {
				worker->evalInclude(filename, engine);
			}
			return ScriptValue();
		});
	}
#endif

	connect(mScriptControl, &TrikScriptControlInterface::quitSignal, this,
		&ScriptEngineWorker::onScriptRequestingToQuit);
	connect(this, &ScriptEngineWorker::getVariables, &mThreading, &Threading::getVariables);
	connect(&mThreading, &Threading::variablesReady, this, &ScriptEngineWorker::variablesReady);
}

void ScriptEngineWorker::brickBeep()
{
	mBrick->playTone(2500, 150);
}

void ScriptEngineWorker::evalInclude(const QString &filename, ScriptEngine *const engine)
{
	QFileInfo fi(mWorkingDirectory, filename);
	const auto &absPath = fi.absoluteFilePath();
	if (QFileInfo::exists(absPath)) {
		evalExternalFile(absPath, engine);
	} else {
		// Fall back to Qt resources (for files bundled via .qrc)
		evalExternalFile(":/data/" + filename, engine);
	}
}

void ScriptEngineWorker::setWorkingDir(const QString &workingDir)
{
	mWorkingDirectory.setPath(workingDir);
}

void ScriptEngineWorker::stopScript()
{
	QMutexLocker locker(&mScriptStateMutex);

	QLOG_INFO() << "ScriptEngineWorker: stopScript called, current state:" << mState;

	while (mState == starting) {
		locker.unlock();
		QThread::yieldCurrentThread();
		locker.relock();
	}

	if (mState == stopping) {
		QLOG_WARN() << "ScriptEngineWorker: stopScript called while state is stopping (nothing to stop)";
		return;
	}

	if (mState == ready) {
		QLOG_WARN() << "ScriptEngineWorker: stopScript called while state is ready (nothing to stop)";
		return;
	}

	QLOG_INFO() << "ScriptEngineWorker: stopping script";

	mState = stopping;

	mScriptControl->reset();

	if (mMailbox) {
		mMailbox->stopWaiting();
	}

	QMetaObject::invokeMethod(&mThreading, &Threading::reset, Qt::QueuedConnection);

	if (mDirectScriptsEngine) {
#ifndef TRIK_NOQSCRIPT
		mDirectScriptsEngine->abortEvaluation();
		QLOG_INFO() << "ScriptEngineWorker : ending interpretation";
		const auto &msg = mDirectScriptsEngine->hasUncaughtException()
		                          ? mDirectScriptsEngine->uncaughtException().toString()
		                          : "";
#else
		mDirectScriptsEngine->setInterrupted(true);
		QLOG_INFO() << "ScriptEngineWorker : ending interpretation";
		const auto &msg = "";
#endif
		QTimer::singleShot(0, this, [this]() { mDirectScriptsEngine.reset(); });

		Q_EMIT completed(msg, mScriptId);
	}

	mWasScriptRunning = true;
	mState = ready;

	QLOG_INFO() << "ScriptEngineWorker: stopping complete";
}

void ScriptEngineWorker::resetBrick()
{
	// If called from wrong thread, dispatch to worker thread.
	if (QThread::currentThread() != thread()) {
		QLOG_INFO() << "[ScriptRunner] resetBrick dispatched from thread" << QThread::currentThread()
			    << "to owner thread" << thread();
		QMetaObject::invokeMethod(this, &ScriptEngineWorker::resetBrick, Qt::BlockingQueuedConnection);
		return;
	}

	QLOG_INFO() << "Stopping robot";
	QElapsedTimer rbTimer;
	rbTimer.start();

	if (mMailbox) {
		QEventLoop w;
		QTimer t;
		t.setSingleShot(true);
		t.setTimerType(Qt::TimerType::CoarseTimer);
		t.setInterval(200);
		connect(&t, &QTimer::timeout, &w, [&w]() { w.exit(-1); }, Qt::QueuedConnection);
		connect(mMailbox, &trikNetwork::MailboxInterface::resetCompleted, &w, &QEventLoop::quit,
			Qt::QueuedConnection);
		t.start();
		QMetaObject::invokeMethod(mMailbox, &trikNetwork::MailboxInterface::reset);
		auto rc = w.exec();
		if (rc < 0) {
			QLOG_ERROR() << "Mailbox shutdown timeout exceeded";
		}
	}

	if (mBrick) {
		QEventLoop w;
		QTimer t;
		t.setSingleShot(true);
		t.setTimerType(Qt::TimerType::CoarseTimer);
		t.setInterval(200000);
		connect(&t, &QTimer::timeout, &w, [&w]() { w.exit(-1); }, Qt::QueuedConnection);
		connect(mBrick, &trikControl::BrickInterface::resetCompleted, &w, &QEventLoop::quit,
			Qt::QueuedConnection);
		t.start();
		QMetaObject::invokeMethod(mBrick, &trikControl::BrickInterface::reset);
		auto rc = w.exec();
		if (rc < 0) {
			QLOG_ERROR() << "Brick shutdown timeout exceeded";
		}
	}
	QLOG_INFO() << "ScriptEngineWorker: resetBrick took" << rbTimer.elapsed() << "ms";
	Q_EMIT resetCompleted();
}

void ScriptEngineWorker::run(const QString &script, int scriptId)
{
	QMutexLocker locker(&mScriptStateMutex);
	startScriptEvaluation(scriptId);
	QMetaObject::invokeMethod(this, [this, script]() { doRun(script); }, Qt::QueuedConnection);
}

void ScriptEngineWorker::doRun(const QString &script)
{
	QLOG_INFO() << "[ScriptRunner] Script started: type=JS"
		    << " length=" << script.length();
	mScriptTimer.start();

	if (mBrick) {
		mBrick->keys()->reset();
	} else {
		QLOG_ERROR() << "Brick is null in doRun()";
	}

	// Resolve include() calls at script start time so that variables
	// declared in included files are in the same scope as the main script.
	// QScriptEngine::evaluate() called from within a native function callback
	// creates variables in a temporary scope, not the caller's scope.
	QString processedScript = script;
	{
		const QRegularExpression includeRe(QStringLiteral("include\\s*\\(\\s*[\"']([^\"']+)[\"']\\s*\\)"));
		QRegularExpressionMatch match;
		while ((match = includeRe.match(processedScript)).hasMatch()) {
			const auto &filename = match.captured(1);
			QString filepath;
			QFileInfo fi(mWorkingDirectory, filename);
			const auto &absPath = fi.absoluteFilePath();
			if (QFileInfo::exists(absPath)) {
				filepath = absPath;
			} else {
				filepath = QStringLiteral(":/data/") + filename;
			}

			if (QFileInfo::exists(filepath)) {
				const auto &includedCode = trikKernel::FileUtils::readFromFile(filepath);
				processedScript.replace(match.capturedStart(), match.capturedLength(), includedCode);
			} else {
				QLOG_ERROR() << "Include file not found:" << filename;
				break;
			}
		}
	}

	mThreading.startMainThread(script);
	QLOG_INFO() << "[ScriptRunner] Thread state: main_started";
	{
		QMutexLocker stateLocker(&mScriptStateMutex);
		mState = running;
	}
	mThreading.waitForAll();
	QLOG_INFO() << "[ScriptRunner] Thread state: main_finished";
	const QString error = mThreading.errorMessage();
	const auto durationMs = mScriptTimer.elapsed();
	const bool success = error.isEmpty();
	QLOG_INFO() << "[ScriptRunner] Script completed: success=" << success << " duration=" << durationMs << "ms";
	const QPointer<ScriptEngineWorker> guard(this);
	if (!guard.isNull()) {
		Q_EMIT completed(error, mScriptId);
	}
}

void ScriptEngineWorker::runDirect(const QString &command, int scriptId)
{
	QMutexLocker locker(&mScriptStateMutex);
	if (!mScriptControl->isInEventDrivenMode()) {
		QLOG_INFO() << "ScriptEngineWorker: starting interpretation";
		locker.unlock();
		stopScript();
	}

	QMetaObject::invokeMethod(this, [this, command, scriptId]() { doRunDirect(command, scriptId); },
		Qt::QueuedConnection);
}

void ScriptEngineWorker::doRunDirect(const QString &command, int scriptId)
{
	if (!mScriptControl->isInEventDrivenMode()) {
		if (!mDirectScriptsEngine) {
			startScriptEvaluation(scriptId);
			mDirectScriptsEngine.reset(createScriptEngine(false));
			mScriptControl->run();
			mState = running;
			mScriptTimer.start();
			QLOG_INFO() << "[ScriptRunner] Script started: type=JS/direct"
				    << " length=" << command.length();
		}
	}

	if (mDirectScriptsEngine) {
		QString msg;
#ifndef TRIK_NOQSCRIPT
		mDirectScriptsEngine->evaluate(command);
		if (mDirectScriptsEngine->hasUncaughtException()) {
			QLOG_INFO() << "ScriptEngineWorker : ending interpretation of direct script";
			msg = mDirectScriptsEngine->uncaughtException().toString();
			mDirectScriptsEngine.reset();
		}
#else
		{
			QJSValue result = mDirectScriptsEngine->evaluate(command);
			if (result.isError()) {
				if (!mScriptWasInterrupted) {
					QLOG_INFO() << "ScriptEngineWorker : ending interpretation of direct script";
					msg = result.toString();
				}
				mScriptWasInterrupted = false;
				// Only destroy engine on real error, not on clean quit via script.quit()
				if (!msg.isEmpty()) {
					mDirectScriptsEngine.reset();
				}
				// Clear interrupted flag so next evaluate() doesn't immediately
				// return "Error: Interrupted" without running the script.
				if (mDirectScriptsEngine) {
					mDirectScriptsEngine->setInterrupted(false);
				}
			}
		}
#endif
		const QPointer<ScriptEngineWorker> guard(this);
		if (!guard.isNull()) {
			const auto durationMs = mScriptTimer.elapsed();
			const bool success = msg.isEmpty();
			QLOG_INFO() << "[ScriptRunner] Script completed: success=" << success
				    << " duration=" << durationMs << "ms";
			// Flush pending events from script evaluation (e.g., queued textInStdOut)
			// before signaling completion, so signal receivers see all side effects.
			QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
			Q_EMIT completed(msg, mScriptId);
		}
	}
}

void ScriptEngineWorker::startScriptEvaluation(int scriptId)
{
	mWasScriptRunning = false;
	QLOG_INFO() << "[ScriptRunner] startScriptEvaluation: scriptId=" << scriptId
		    << " thread:" << QThread::currentThread();
	mState = starting;
	mScriptId = scriptId;
	Q_EMIT startedScript(mScriptId);
}

void ScriptEngineWorker::evalExternalFile(const QString &filepath, ScriptEngine *const engine)
{
	if (QFileInfo::exists(filepath)) {
#ifndef TRIK_NOQSCRIPT
		engine->evaluate(trikKernel::FileUtils::readFromFile(filepath), filepath);
		if (engine->hasUncaughtException()) {
			const auto line = engine->uncaughtExceptionLineNumber();
			const auto &message = engine->uncaughtException().toString();
			const auto &backtrace = engine->uncaughtExceptionBacktrace().join("\n");
			QLOG_ERROR() << "[ScriptRunner] Script error: " << message << " at line " << line;
			const auto &error =
				tr("Line %1: %2").arg(QString::number(line), message) + "\nBacktrace" + backtrace;
			Q_EMIT completed(error, mScriptId);
			QLOG_ERROR() << "Uncaught exception with error" << error;
		}
#else
		QJSValue result = engine->evaluate(trikKernel::FileUtils::readFromFile(filepath), filepath);
		if (result.isError()) {
			const int line = result.property("lineNumber").toInt();
			const auto &msg = result.toString();
			QLOG_ERROR() << "[ScriptRunner] Script error: " << msg << " at line " << line;
			const auto &error = tr("Line %1: %2").arg(QString::number(line), msg);
			Q_EMIT completed(error, mScriptId);
			QLOG_ERROR() << "Uncaught exception with error" << error;
		}
#endif
	} else {
		Q_EMIT completed(tr("File %1 not found").arg(filepath), mScriptId);
		QLOG_ERROR() << "[ScriptRunner] Script error: file not found - " << filepath;
	}
}

void ScriptEngineWorker::onScriptRequestingToQuit()
{
	QLOG_INFO() << "ScriptEngineWorker: onScriptRequestingToQuit called from thread" << QThread::currentThread();

	if (!mScriptControl->isInEventDrivenMode()) {
		mScriptControl->run();
	}

	// Direct scripts: abort the engine and queue completed to let doRunDirect
	// finish first and only then process the quit. The clean abort causes
	// evaluate() to return, and doRunDirect emits completed naturally.
	// Thread-based scripts: bypass stopScript() — stopScript() queues Threading::reset()
	// which would cause a deadlock in the quit path:
	// reset() enters a QEventLoop waiting for Threading::finished(), but
	// finished() is only emitted by threadFinished() which is queued after
	// reset() in the worker thread's event queue. The thread finishes
	// naturally via stopRunning -> loop.quit() -> threadFinished().
	if (mDirectScriptsEngine) {
#ifndef TRIK_NOQSCRIPT
		mDirectScriptsEngine->abortEvaluation();
#else
		mScriptWasInterrupted = true;
		mDirectScriptsEngine->setInterrupted(true);
#endif
		return;
	}

	// Thread-based path: just reset the control state (timers, event-driven mode).
	mScriptControl->reset();
}

#ifndef TRIK_NOQSCRIPT
static QScriptValue timeValToScriptValue(ScriptEngine *engine, const trikKernel::TimeVal &in)
{
	QScriptValue obj = engine->newObject();
	obj.setProperty("mcsec", in.packedUInt32());
	return obj;
}

static void timeValFromScriptValue(const QScriptValue &object, trikKernel::TimeVal &out)
{
	out = trikKernel::TimeVal(0, object.property("mcsec").toInt32());
}
#endif

ScriptEngine *ScriptEngineWorker::createScriptEngine(bool supportThreads)
{
	if (!mBrick) {
		QLOG_WARN() << "ScriptEngineWorker: mBrick is null in createScriptEngine,"
			    << " engine will be created without brick reference";
	}

	auto *engine = new ScriptEngine();
	QLOG_INFO() << "New script engine" << engine << ", thread:" << QThread::currentThread();

#ifndef TRIK_NOQSCRIPT
	REGISTER_DEVICES_WITH_TEMPLATE(REGISTER_METATYPE_FOR_ENGINE)
	REGISTER_METATYPE_FOR_ENGINE(trikScriptRunner::Threading)

	Scriptable<QTimer>::registerMetatype(engine);
	qScriptRegisterMetaType(engine, &timeValToScriptValue, &timeValFromScriptValue);
	qScriptRegisterSequenceMetaType<QVector<int32_t>>(engine);
	qScriptRegisterSequenceMetaType<QStringList>(engine);
	qScriptRegisterSequenceMetaType<QVector<uint8_t>>(engine);
#else
#endif
	{
		QMutexLocker locker(&mScriptEnginesMutex);
		mScriptEngines[QThread::currentThreadId()] = engine;
	}
#ifdef TRIK_NOQSCRIPT
	// Prevent QJSEngine from deleting the worker during engine destruction.
	// QJSEngine::newQObject() takes JS ownership by default.
	QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
	if (mBrick) {
		QQmlEngine::setObjectOwnership(mBrick, QQmlEngine::CppOwnership);
	}
	QQmlEngine::setObjectOwnership(mScriptControl, QQmlEngine::CppOwnership);
#endif

	// Use ScriptValue() (undefined on both engines) when mBrick is null.
	engine->globalObject().setProperty("brick", mBrick ? engine->newQObject(mBrick) : ScriptValue());
	engine->globalObject().setProperty("script", engine->newQObject(mScriptControl));
	engine->globalObject().setProperty(scriptEngineWorkerName, engine->newQObject(this));
	engine->globalObject().setProperty("__trikW", engine->newQObject(this));

	if (mMailbox) {
#ifdef TRIK_NOQSCRIPT
		QQmlEngine::setObjectOwnership(mMailbox, QQmlEngine::CppOwnership);
#endif
		engine->globalObject().setProperty("mailbox", engine->newQObject(mMailbox));
	}

	if (mBrick) {
		if (auto gamepad = mBrick->gamepad()) {
#ifdef TRIK_NOQSCRIPT
			QQmlEngine::setObjectOwnership(gamepad, QQmlEngine::CppOwnership);
#endif
			engine->globalObject().setProperty("gamepad", engine->newQObject(gamepad));
		}
	}

	if (supportThreads) {
		engine->globalObject().setProperty("Threading", engine->newQObject(&mThreading));
	}

	evalSystemJs(engine);

	for (const auto &step : mCustomInitSteps) {
		step(engine);
	}

#ifndef TRIK_NOQSCRIPT
	engine->setProcessEventsInterval(1);
#endif
	return engine;
}

ScriptEngine *ScriptEngineWorker::copyScriptEngine(const ScriptEngine *const original)
{
	// createScriptEngine() registers the new engine under the current thread's ID,
	// overwriting the calling engine's hash entry. Save and restore the original.
	Qt::HANDLE currentThreadId {};
	QPointer<ScriptEngine> savedEngine;
	{
		QMutexLocker locker(&mScriptEnginesMutex);
		currentThreadId = QThread::currentThreadId();
		savedEngine = mScriptEngines.value(currentThreadId);
	}

	ScriptEngine *const result = createScriptEngine();

	// Restore the calling engine's hash entry so engineForThread() still works.
	{
		QMutexLocker locker(&mScriptEnginesMutex);
		mScriptEngines[currentThreadId] = savedEngine;
	}

	ScriptValue globalObject = result->globalObject();
#ifndef TRIK_NOQSCRIPT
	Utils::copyRecursivelyTo(original->globalObject(), globalObject, result);
	result->setGlobalObject(globalObject);
#else
	if (original) {
		QJSValueIterator it(original->globalObject());
		while (it.hasNext()) {
			it.next();
			const QString &name = it.name();

			// Skip known QObject wrappers — createScriptEngine() re-creates them.
			// evalSystemJs() re-creates system.js properties.
			static const QSet<QString> skipProps = {"brick", "script", "__scriptEngineWorker", "__trikW",
				"Threading", "mailbox", "gamepad", "KeysEnum", "Events", "MouseEventCodes",
				"PadEventCodes", "aliases", "getPhoto"};
			if (skipProps.contains(name))
				continue;

			const QJSValue &val = it.value();
			if (val.isBool()) {
				result->globalObject().setProperty(name, QJSValue(val.toBool()));
			} else if (val.isNumber()) {
				result->globalObject().setProperty(name, QJSValue(val.toNumber()));
			} else if (val.isString()) {
				result->globalObject().setProperty(name, QJSValue(val.toString()));
			} else if (val.isArray() || val.isObject()) {
				// JSON round-trip: serialize in original engine, parse in new engine
				QJSValue json =
					const_cast<ScriptEngine *>(original)->evaluate("JSON.stringify(" + name + ")");
				if (json.isString() && !json.toString().isEmpty() && !json.isError()) {
					QJSValue parsed = result->evaluate("(" + json.toString() + ")");
					if (!parsed.isUndefined()) {
						result->globalObject().setProperty(name, parsed);
					}
				}
			}
			// Skip: QObject, function, undefined, null, Date, RegExp
		}
	}
#endif
	evalSystemJs(result);

	return result;
}

void ScriptEngineWorker::registerUserFunction(const QString &name, ScriptFunctionSignature function)
{
	QMutexLocker locker(&mAdaptedFunctionsMutex);
	mAdaptedUserFunctions[name] = std::make_shared<ScriptFunctionSignature>(std::move(function));
}

void ScriptEngineWorker::addCustomEngineInitStep(const std::function<void(ScriptEngine *)> &step)
{
	mCustomInitSteps.append(step);
}

void ScriptEngineWorker::evalSystemJs(ScriptEngine *const engine)
{
	const QString systemJsPath = trikKernel::Paths::systemScriptsPath() + "system.js";
	evalExternalFile(systemJsPath, engine);

#ifndef TRIK_NOQSCRIPT
	// Register built-in native functions (function pointers).
	for (const auto &functionName : mRegisteredUserFunctions.keys()) {
		auto functionValue = engine->newFunction(mRegisteredUserFunctions[functionName]);
		engine->globalObject().setProperty(functionName, functionValue);
	}

	// Register adapted functions via evaluate() bridge.
	// TODO: this creates JS wrappers; ensure they don't block engine destruction.
	{
		QMutexLocker locker(&mAdaptedFunctionsMutex);
		for (auto it = mAdaptedUserFunctions.begin(); it != mAdaptedUserFunctions.end(); ++it) {
			engine->evaluate(
				QString("this.%1 = function() {\n"
					"  var args = [];\n"
					"  for (var i = 0; i < arguments.length; i++) args.push(arguments[i]);\n"
					"  return __trikW.__trikDispatch('%1', args);\n"
					"};")
					.arg(it.key()));
		}
	}
#else
	// QJSEngine path: register JS wrapper functions via evaluate.
	// QJSValue temporaries from evaluate() are destroyed immediately.
	{
		QMutexLocker locker(&mAdaptedFunctionsMutex);
		for (auto it = mAdaptedUserFunctions.begin(); it != mAdaptedUserFunctions.end(); ++it) {
			engine->evaluate(
				QString("this.%1 = function() {\n"
					"  var args = [];\n"
					"  for (var i = 0; i < arguments.length; i++) args.push(arguments[i]);\n"
					"  return __trikW.__trikDispatch('%1', args);\n"
					"};")
					.arg(it.key()));
		}
	}
#endif
}

ScriptValue ScriptEngineWorker::__trikDispatch(const QString &name, const ScriptValue &argsVal)
{
	QMutexLocker locker(&mAdaptedFunctionsMutex);
	auto it = mAdaptedUserFunctions.find(name);
	if (it == mAdaptedUserFunctions.end()) {
		return {};
	}
	locker.unlock();
	QVector<ScriptValue> vec;
#ifndef TRIK_NOQSCRIPT
	const int len = argsVal.property("length").toInt32();
#else
	const int len = argsVal.property("length").toInt();
#endif
	vec.reserve(len);
	for (int i = 0; i < len; ++i) {
		vec.append(argsVal.property(i));
	}
	auto result = (**it)({}, vec);
	return result;
}

QStringList ScriptEngineWorker::knownMethodNames() const
{
	QSet<QString> result = {"brick", "script", "threading"};
	TrikScriptRunnerInterface::Helper::collectMethodNames(result, &trikControl::BrickInterface::staticMetaObject);
	TrikScriptRunnerInterface::Helper::collectMethodNames(result, mScriptControl->metaObject());
	if (mMailbox) {
		result.insert("mailbox");
		TrikScriptRunnerInterface::Helper::collectMethodNames(result, mMailbox->metaObject());
	}
	TrikScriptRunnerInterface::Helper::collectMethodNames(result, mThreading.metaObject());
	return result.values();
}
