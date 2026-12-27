/* Copyright 2013 - 2015 Yurii Litvinov and CyberTech Labs Ltd.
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

#include <functional>
#include <memory>

#include <QtCore/QString>
#include <QtCore/QThread>
#include <QtCore/QDir>
#include <QtCore/QPointer>
#include <QtCore/QElapsedTimer>

#ifndef TRIK_NOQSCRIPT
#	include <QtScript/QScriptEngine>
#else
#	include <QtQml/QJSEngine>
#endif

#include <trikControl/brickInterface.h>
#include <trikNetwork/mailboxInterface.h>

#include "scriptExecutionControl.h"
#include "threading.h"
#include "trikScriptRunnerInterface.h"

namespace trikScriptRunner {

/// Worker object to be run in a separate thread for Qt Script execution. QScriptEngine calls ProcessEvents too
/// infrequently even when ProcessEventsInterval is set to 1 ms, so there is a need for separate threads to
/// run a script and listen for incoming connections.
class TRIKSCRIPTRUNNER_EXPORT ScriptEngineWorker : public QObject
{
	Q_OBJECT

public:
	/// Constructor.
	/// @param brick - reference to trikControl::Brick instance.
	/// @param mailbox - mailbox object used to communicate with other robots.
	/// @param scriptControl - reference to script execution control object.
	ScriptEngineWorker(trikControl::BrickInterface *brick, trikNetwork::MailboxInterface *mailbox,
		TrikScriptControlInterface *scriptControl);

	/// Create and initialize a new script engine.
	/// Can be safely called from other threads.
	/// @param supportThreads - true if created engine should support creation of threads.
	ScriptEngine *createScriptEngine(bool supportThreads = true);

	/// Copies given script engine creating a new one with the same context as existing one.
	/// Note that functions will not be copied to a new engine due to limitations of Qt Scripting engine,
	/// they need to be re-evaluated manually.
	/// Can be safely called from other threads (to some extent. Original engine shall not simultaneously evaluate).
	ScriptEngine *copyScriptEngine(const ScriptEngine *original);

#ifndef TRIK_NOQSCRIPT
#else
	/// Returns the QJSEngine for the current thread, or nullptr if none.
	static ScriptEngine *currentEngineForThread();

	/// Per-thread engine storage for QJSEngine path (QJSValue has no engine() accessor).
	static thread_local ScriptEngine *sEngineForThread;
#endif

	/// Guards mScriptEngines (accessed from worker threads).
	mutable QMutex mScriptEnginesMutex;
	/// Thread-ID → ScriptEngine map, used to locate engines for dispatch.
	QHash<Qt::HANDLE, QPointer<ScriptEngine>> mScriptEngines;

	/// Registers given C++ function as callable from script, with given name.
	/// Can be safely called from other threads (but it shall not be called simultaneously with engine creation).
	void registerUserFunction(const QString &name, ScriptFunctionSignature function);

	/// Helper for adding custom initialization steps when creating script engine from outside of the TrikRuntime.
	void addCustomEngineInitStep(const std::function<void(ScriptEngine *)> &step);

	/// Clears execution state and stops robot.
	/// Can be safely called from other threads.
	void resetBrick();

	/// Stops script execution and resets script engine. Can be called from another thread. By the end of call the
	/// worker would be in a ready state.
	/// Can be safely called from other threads.
	void stopScript();

	/// Returns true if a script was running before the last stopScript() call.
	bool wasScriptRunning() const
	{
		return mWasScriptRunning;
	}

	/// Gets all method names from executive objects (brick, script, etc.) from ScriptEngineWorker
	/// (useful when used from outside of the TrikRuntime).
	QStringList knownMethodNames() const;

Q_SIGNALS:
	/// Emitted when current script execution is completed or is aborted by reset() call.
	/// @param error - localized error message or empty string.
	/// @param scriptId - unique identifier of a script completed
	void completed(const QString &error, int scriptId);

	/// Emitted when new script is started.
	/// @param scriptId - unique identifier assigned to a newly started script.
	void startedScript(int scriptId);

	/// Emitted when there is a request for variables values
	/// @param propertyName - name of variables prefix, i.e prefix "web" for variable "web.light"
	void getVariables(const QString &propertyName);

	/// Emitted when variables values are ready
	/// @param json - JSON container for variables values
	void variablesReady(const QJsonObject &data);

public Q_SLOTS:
	/// Starts script evaluation, emits startedScript() signal and returns. Script will be executed asynchronously.
	/// completed() signal is emitted upon script abortion or completion.
	/// It is a caller's responsibility to ensure that ScriptEngineWorker is in ready state before a call to run()
	/// by calling reset() first.
	/// @param script - QtScript code to evaluate
	/// @param scriptId - an id of a script, used to distinguish between different scripts run by a worker
	/// @see run(), runDirect()
	void run(const QString &script, int scriptId);

	/// Bridge for script callbacks: dispatches registered ScriptFunctionSignature by name.
#ifndef TRIK_NOQSCRIPT
	QScriptValue __trikDispatch(const QString &name, const QScriptValue &args);
#else
	QJSValue __trikDispatch(const QString &name, const QJSValue &args);
#endif

	/// Runs a command in a `current` context. Permits to run a script line by line.
	/// The command will be executed asynchronously.
	/// If called when an ordinary script is running, that script would be aborted before evaluation of a command.
	/// In this mode, threads and messages are unsupported.
	/// Can be safely called from other threads.
	void runDirect(const QString &command, int scriptId);

	/// Plays "beep" sound.
	/// Can be safely called from other threads.
	void brickBeep();

	/// Eval file from include
	void evalInclude(const QString &filename, ScriptEngine *const engine);

	/// Set default directory for includes (not a working dir, actually...)
	void setWorkingDir(const QString &workingDir);

private Q_SLOTS:
	/// Abort script execution.
	void onScriptRequestingToQuit();

	/// Actually runs given script. Is to be called from a thread owning ScriptEngineWorker.
	void doRun(const QString &script);

	/// Actually runs given command. Is to be called from a thread owning ScriptEngineWorker.
	void doRunDirect(const QString &command, int scriptId);

	/// Evaluate external file with filepath in the current state of the engine
	void evalExternalFile(const QString &filepath, ScriptEngine *const engine);

private:
	Q_SIGNAL void resetCompleted();

	/// State of a script
	/// @value ready - worker is waiting for a new script
	/// @value starting - worker is preparing itself to running a script
	/// @value resetting - worker has finished execution of a script and returning to ready state
	/// @value running - worker is executing a script
	enum State { ready, starting, stopping, running };

	/// Turns the worker to a starting state, emits startedScript() signal.
	void startScriptEvaluation(int scriptId);

	/// Evaluates "system.js" file in given engine.
	void evalSystemJs(ScriptEngine *engine);

	QPointer<trikControl::BrickInterface> mBrick; // Does not have ownership.
	QPointer<trikNetwork::MailboxInterface> mMailbox; // Does not have ownership.
	QPointer<TrikScriptControlInterface> mScriptControl; // Does not have ownership.
	Threading mThreading;
	QScopedPointer<ScriptEngine> mDirectScriptsEngine;
	int mScriptId = 0;

#ifndef TRIK_NOQSCRIPT
	/// Native callback type for the current engine path.
	using NativeFunctionSignature = QScriptEngine::FunctionSignature;

	/// Built-in functions registered as raw function pointers (include, print).
	QHash<QString, NativeFunctionSignature> mRegisteredUserFunctions;
#endif

	volatile State mState = State::ready;
	/// True if a script was running at the time of the last stopScript() call.
	bool mWasScriptRunning = false;
	/// External functions registered via ScriptFunctionSignature adapter.
	/// shared_ptr keeps the object alive even if QHash rehashes;
	/// raw pointer is stored in the QScriptEngine function's data().
	QHash<QString, std::shared_ptr<ScriptFunctionSignature>> mAdaptedUserFunctions;
	mutable QMutex mAdaptedFunctionsMutex;
	QVector<std::function<void(ScriptEngine *)>> mCustomInitSteps;

	/// Ensures that there is only one instance of StopScript running at any given time, to prevent unpredicted
	/// behavior when programs are started and stopped actively.
	QMutex mScriptStateMutex;

	QElapsedTimer mScriptTimer;
	QDir mWorkingDirectory;
};

}
