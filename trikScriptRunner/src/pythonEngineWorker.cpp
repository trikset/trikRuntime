/* Copyright 2018 Iakov Kirilenko, CyberTech Labs Ltd.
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

#include <QProcess>
#include <QsLog.h>
#include <QVector>
#include <QCoreApplication>

#include <trikNetwork/mailboxInterface.h>
#include <trikKernel/paths.h>
#include <trikKernel/exceptions/internalErrorException.h>
#include <trikKernel/threadDispatch.h>
#include <trikScriptRunnerInterface.h>

#include "pythonEngineWorker.h"
#include <Python.h>
#include <PythonQtConversion.h>
#include <PythonQt_QtAll.h>

#if PY_VERSION_HEX >= 0x03080000
#	include <pyconfig.h>
#	if defined(__linux__)
#		include <dlfcn.h>
#		include <link.h>
#		include <cstring>
#		include <iostream>
#		include <string>

namespace {
enum class LibraryLoadStatus { NotFound = 0, Loaded = 1, NotLoaded = 2 };

LibraryLoadStatus find_loaded_library(const std::string &libraryName)
{
	struct CallbackData {
		const std::string name;
		LibraryLoadStatus status = LibraryLoadStatus::NotFound;
	};

	CallbackData data = {libraryName};

	auto callback = [](dl_phdr_info *info, size_t, void *ptr) -> int {
		auto *cbData = static_cast<CallbackData *>(ptr);
		if (info->dlpi_name && std::strstr(info->dlpi_name, cbData->name.c_str())) {
			if (!dlopen(info->dlpi_name, RTLD_GLOBAL | RTLD_NOLOAD | RTLD_LAZY)) {
				const char *dlErr = dlerror();
				std::cerr << "Library '" << cbData->name << "' found at " << info->dlpi_name
					  << ", but not loaded. Reason: " << (dlErr ? dlErr : "Unknown error")
					  << std::endl;
				cbData->status = LibraryLoadStatus::NotLoaded;
				return static_cast<int>(LibraryLoadStatus::NotLoaded);
			}

			cbData->status = LibraryLoadStatus::Loaded;
			return static_cast<int>(LibraryLoadStatus::Loaded);
		}

		return 0;
	};

	dl_iterate_phdr(callback, &data);
	return data.status;
}
}

#	endif
#endif
void PythonQt_init_PyTrikControl(PyObject *module);

#ifdef ENGINES_INIT_INTERNAL_TYPES
void PythonQt_init_PyTrikControlInternal(PyObject *module);
#endif
using namespace trikScriptRunner;

QAtomicInt PythonEngineWorker::initCounter = 0;

static int quitFromPython(void *)
{
	PyErr_SetInterrupt();
	return 0;
}

static void abortPythonInterpreter()
{
	if (!Py_IsInitialized()) {
		return;
	}
	// 1. Ideally, `Py_AddPendingCall` does not require `GIL` and `PythonQtGILScope _`.
	Py_AddPendingCall(&quitFromPython, nullptr);
#if PY_VERSION_HEX >= 0x03090000 && PY_VERSION_HEX < 0x030D0000
	// 2. When interpreting bytecode in the main loop, some of the bytecode instructions
	// call a handler function to check for pending events added using Py_AddPendingCall.
	// However, starting with Python3.9, for some reason, the handler function checks
	// that the task was queued from the main thread: https://github.com/python/cpython/issues/95820.
	// This issue can be resolved by using _PyEval_AddPendingCall,
	// which is part of the public API but is not stable, to correctly queue a task from another thread.
	// A workaround is to capture and release the GIL, as the handler function is called not only when the
	// flags are changed after calling Py_AddPendingCall, but also when trying to capture the GIL from another thread
	PythonQtGILScope _;
#endif
}

PythonEngineWorker::PythonEngineWorker(trikControl::BrickInterface *brick, trikNetwork::MailboxInterface *const mailbox,
	TrikScriptControlInterface *scriptControl)
	: mBrick(brick)
	, mScriptExecutionControl(scriptControl)
	, mMailbox(mailbox)
	, mWorkingDirectory(trikKernel::Paths::userScriptsPath())
{
	mWaitForInitSemaphore.acquire(1);
}

PythonEngineWorker::~PythonEngineWorker()
{
	if (thread() != QThread::currentThread()) {
		QLOG_FATAL() << "~PythonEngineWorker threading issue";
	}

	stopScript();
	{
		// In python at least before 3.7 (3.5,3.6)
		// we need to make all pending calls before the context
		// is destroyed, otherwise python crashes
		PythonQtGILScope _;
		Py_MakePendingCalls();
		releaseContext();
		mMainContext = nullptr;
		if (mPyInterpreter) {
			Py_EndInterpreter(mPyInterpreter);
			mPyInterpreter = nullptr;
		}
	}

	if (--initCounter == 0) {
#if PY_MAJOR_VERSION != 3
#	error "Unsupported PYTHON version"
#endif
		if (PythonQt::self()) {
			PythonQt::cleanup();
		}
		if (Py_IsInitialized()) {
#if PY_MINOR_VERSION < 6
			Py_Finalize();
#else
			if (Py_FinalizeEx()) {
				QLOG_ERROR() << "Failed to finalize python engine";
			}
#endif
		}
	}
}

#if PY_VERSION_HEX >= 0x03080000
static void check_pystatus(PyStatus status, const char *errorMessage)
{
	if (PyStatus_Exception(status)) {
		qFatal("%s", errorMessage);
	}
}

void PythonEngineWorker::initializePython(const QString &path)
{
	PyPreConfig pyPreconfig;
	// NB! Py_DecodeLocale requires a pre-initialized Python engine
	PyPreConfig_InitPythonConfig(&pyPreconfig);
	pyPreconfig.utf8_mode = 1;

	check_pystatus(Py_PreInitialize(&pyPreconfig), "Failed to pre-initialize the Python engine");

	PyConfig config;
	PyConfig_InitPythonConfig(&config);
	PyStatus status;

	const auto &separator = QDir::listSeparator();
	auto &&pathList = path.split(separator);

	for (auto &&path : pathList) {
		auto *wchar_path = Py_DecodeLocale(path.toStdString().data(), nullptr);
		status = PyWideStringList_Append(&config.module_search_paths, wchar_path);
		PyMem_RawFree(wchar_path);
		check_pystatus(status, "Failed to set TRIK_PYTHONPATH");
	}

	config.module_search_paths_set = 1;

	auto *programName = Py_DecodeLocale("trikPythonRuntime", nullptr);
	status = PyConfig_SetString(&config, &config.program_name, programName);
	PyMem_RawFree(programName);
	check_pystatus(status, "Failed to set trikPythonRuntime program name");

	if (qEnvironmentVariableIsSet("TRIK_PYTHON_DEBUG")) {
		// Py_VerboseFlag = 3;
		config.verbose = 3;
		// Py_InspectFlag = 1;
		config.inspect = 1;
		// Py_DebugFlag = 2;
		config.parser_debug = 2;
	}

	config.isolated = 1;

	// Py_BytesWarningFlag = 3;
	config.bytes_warning = 3;

	// Py_DontWriteBytecodeFlag = 1;
	config.write_bytecode = 0;

	status = Py_InitializeFromConfig(&config);
	PyConfig_Clear(&config);

	check_pystatus(status, "Failed to initialize the Python engine");
}
#else
void PythonEngineWorker::initializePython(const QString &path)
{
	/// TODO: Must point to local .zip file
	auto *wchar_path = Py_DecodeLocale(path.toStdString().data(), nullptr);
	Py_SetPath(wchar_path);
	PyMem_RawFree(wchar_path);

	auto *programName = Py_DecodeLocale("trikPythonRuntime", nullptr);
	Py_SetProgramName(programName);
	PyMem_RawFree(programName);

	if (qEnvironmentVariableIsSet("TRIK_PYTHON_DEBUG")) {
		Py_VerboseFlag = 3;
		Py_InspectFlag = 1;
		Py_DebugFlag = 2;
	}

	Py_IsolatedFlag = 1;
	Py_BytesWarningFlag = 3;
	Py_DontWriteBytecodeFlag = 1;
	//		Py_NoSiteFlag = 1;
	//		Py_NoUserSiteDirectory = 1;
}
#endif

void PythonEngineWorker::init()
{
	try {
		if (initCounter++ == 0) {
#if PY_VERSION_HEX >= 0x03080000 && defined(__linux__)
			LibraryLoadStatus status = find_loaded_library("libpython");
			if (status == LibraryLoadStatus::NotFound) {
				qFatal("The libpython library was not found among the dynamic dependencies.");
			}
			if (status == LibraryLoadStatus::NotLoaded) {
				qFatal("Problems with loading the libpython library");
			}
#endif
			QLOG_INFO() << "Built with python:" << PY_VERSION << QString::number(PY_VERSION_HEX, 16);
			QLOG_INFO() << "Running with python:" << Py_GetVersion();
			if (strncmp(PY_VERSION, Py_GetVersion(), 4) != 0) {
				auto const &e = QString(
					"Incompatible Python runtime detected. Expecting version %1, but found %2")
				                        .arg(PY_VERSION, Py_GetVersion());
				throw trikKernel::InternalErrorException(e);
			}
			constexpr auto varName = "TRIK_PYTHONPATH";
			const auto &path = QProcessEnvironment::systemEnvironment().value(varName);
			if (path.isEmpty()) {
				auto const &e = QString("%1 must be set to correct value").arg(varName);
				QLOG_FATAL() << e;
				throw trikKernel::InternalErrorException(e);
			} else {
				QLOG_INFO() << varName << ":" << path;
			}
			initializePython(path);
#if PY_MAJOR_VERSION != 3
#	error "Unsupported PYTHON version"
#else
#	if PY_MINOR_VERSION < 6
			Py_Initialize();
#	else
			Py_InitializeEx(true); // Initialize handlers, because we need PyErr_SetInterrupt()
#	endif

#	if PY_MINOR_VERSION < 7
			PyEval_InitThreads();
#	endif
#endif
			constexpr auto extractVersionCommand = "(sys.version_info.major,sys.version_info.minor)";
			PythonQtObjectPtr dict;
			dict.setNewRef(PyDict_New());
			PyMapping_SetItemString(dict.object(), "sys", PyImport_ImportModule("sys"));
			PythonQtObjectPtr ver;
			ver.setNewRef(PyRun_StringFlags(extractVersionCommand, Py_eval_input, dict.object(),
				dict.object(), nullptr));
			if (ver) {
				auto major = PyLong_AsLong(PyTuple_GetItem(ver, 0));
				auto minor = PyLong_AsLong(PyTuple_GetItem(ver, 1));
				if (major != PY_MAJOR_VERSION || minor != PY_MINOR_VERSION) {
					auto const &e = QString("Incompatible Python library detected. Expecting "
								"version %1, but found %2.%3")
					                        .arg(PY_VERSION)
					                        .arg(major)
					                        .arg(minor);
					throw trikKernel::InternalErrorException(e);
				}
			} else {
				auto e = QString("Failed to extract Python version from provided library, check %1")
				                 .arg(varName);
				QLOG_FATAL() << e;
				throw trikKernel::InternalErrorException(e);
			}
		}
		if (!mPyInterpreter) {
			//		mPyInterpreter = Py_NewInterpreter();
		}

		if (!PythonQt::self()) {
			PythonQt::setEnableThreadSupport(true);
			PythonQtGILScope _;
			PythonQt::init(PythonQt::RedirectStdOut | PythonQt::PythonAlreadyInitialized, "TRIK_PQT");
			connect(PythonQt::self(), &PythonQt::pythonStdErr, this,
				&PythonEngineWorker::updateErrorMessage);
			connect(PythonQt::self(), &PythonQt::pythonStdOut, this, [this](const QString &str) {
				QTimer::singleShot(0, this, [this, str]() { Q_EMIT this->textInStdOut(str); });
				mScriptExecutionControl->wait(0);
			});
			PythonQtRegisterListTemplateConverter(QVector, uint8_t) PythonQt_QtAll::init();
			PythonQt_init_PyTrikControl(mMainContext);
#ifdef ENGINES_INIT_INTERNAL_TYPES
			PythonQt_init_PyTrikControlInternal(mMainContext);
#endif
		}
		if (!mMainContext) {
			mMainContext = PythonQt::self()->getMainModule();
			recreateContext();
		}
		QLOG_INFO() << "PythonEngineWorker inited";

		mWaitForInitSemaphore.release(1);
	} catch (const std::exception &e) {
		QLOG_ERROR() << "PythonEngineWorker initialization failed:" << e.what();
		mWaitForInitSemaphore.release(1);
	} catch (...) {
		QLOG_ERROR() << "PythonEngineWorker initialization failed with unknown exception";
		mWaitForInitSemaphore.release(1);
	}
}

bool PythonEngineWorker::recreateContext()
{
	PythonQtGILScope _;
	Py_MakePendingCalls();
	PyErr_CheckSignals();
	PyErr_Clear();
	PythonQt::self()->clearError();
	return initTrik();
}

void PythonEngineWorker::releaseContext()
{
	if (!mMainContext)
		return;

	PythonQtGILScope _;
	mMainContext.evalScript("import sys;"
				"to_delete = [];"
				"_init_m = sys.modules.keys() if '_init_m' not in globals() else _init_m;"
				"to_delete = [x for x in sys.modules.keys() if x not in _init_m];"
				"[sys.modules.pop(x) for x in to_delete];"
				"[delattr(sys.modules[__name__], x) for x in dir() if x[0] != '_' and x != 'sys'];"
				"from gc import collect as gc_collect;"
				"gc_collect();");
}

bool PythonEngineWorker::importTrikPy()
{
	const QString systemPyPath = trikKernel::Paths::systemScriptsPath() + "TRIK.py";

	if (!QFileInfo::exists(systemPyPath)) {
		QLOG_ERROR() << "TRIK.py not found, path:" << systemPyPath;
		return false;
	}

	addSearchModuleDirectory(trikKernel::Paths::systemScriptsPath());

	PythonQtGILScope _;
	mMainContext.evalScript("from TRIK import *");

	return true;
}

void PythonEngineWorker::addSearchModuleDirectory(const QDir &path)
{
	PythonQtGILScope _;
	if (path.path().indexOf("'") != -1)
		return;

	mMainContext.evalScript(
		"import sys; (lambda x: sys.path.append(x) if not x in sys.path else None)('" + path.path() + "')");
}

bool PythonEngineWorker::initTrik()
{
	mMainContext.addObject("_trik_brick_cpp", mBrick);
	mMainContext.addObject("_trik_script_cpp", mScriptExecutionControl);
	mMainContext.addObject("_trik_mailbox_cpp", mMailbox);
	mMainContext.evalScript("import builtins;"
				"builtins._trik_brick_cpp = _trik_brick_cpp;"
				"builtins._trik_script_cpp = _trik_script_cpp;"
				"builtins._trik_mailbox_cpp = _trik_mailbox_cpp;");

	return importTrikPy();
}

void PythonEngineWorker::resetBrick()
{
	QLOG_INFO() << "Stopping robot";

	if (mMailbox) {
		mMailbox->stopWaiting();
		mMailbox->clearQueue();
	}

	mBrick->reset();
}

void PythonEngineWorker::brickBeep()
{
	mBrick->playTone(2500, 150);
}

void PythonEngineWorker::stopScript()
{
	QMutexLocker locker(&mScriptStateMutex);

	if (mState == stopping) {
		// Already stopping, so we can do nothing.
		return;
	}

	if (mState == ready) {
		// Engine is ready for execution.
		return;
	}

	QLOG_INFO() << "PythonEngineWorker: stopping script";

	mState = stopping;

	// Stop timers BEFORE freeing Python objects, so no timer callback fires
	// into a partially-freed Python function code object.
	mScriptExecutionControl->reset();

	if (QThread::currentThread() != thread()) {
		abortPythonInterpreter();
	} else {
		QLOG_FATAL() << "Attempt to abort Python from main thread.";
	}

	if (mMailbox) {
		mMailbox->stopWaiting();
	}

	mState = ready;

	/// @todo: is it actually stopped?

	QLOG_INFO() << "PythonEngineWorker: stopping complete";
}

QStringList PythonEngineWorker::knownNames() const
{
	QSet<QString> result = {"brick", "script", "threading"};
	TrikScriptRunnerInterface::Helper::collectMethodNames(result, &trikControl::BrickInterface::staticMetaObject);
	/// TODO:	TrikScriptRunnerInterface::Helper::collectMethodNames(result, mScriptControl.metaObject());
	if (mMailbox) {
		result.insert("mailbox");
		TrikScriptRunnerInterface::Helper::collectMethodNames(result, mMailbox->metaObject());
	}
	/// TODO:	TrikScriptRunnerInterface::Helper::collectMethodNames(result, mThreading.metaObject());
	return result.values();
}

void PythonEngineWorker::setWorkingDirectory(const QDir &workingDir)
{
	mWorkingDirectory = workingDir;
}

void PythonEngineWorker::waitUntilInited()
{
	if (!mWaitForInitSemaphore.tryAcquire(1, 20000)) {
		QLOG_ERROR() << "PythonEngineWorker initialization timed out";
	} else {
		mWaitForInitSemaphore.release(1);
	}
}

void PythonEngineWorker::run(const QString &script, const QFileInfo &scriptFile)
{
	QMutexLocker locker(&mScriptStateMutex);
	mState = starting;
	QMetaObject::invokeMethod(this, [this, script, scriptFile]() { this->doRun(script, scriptFile); });
}

void PythonEngineWorker::doRun(const QString &script, const QFileInfo &scriptFile)
{
	Q_EMIT startedScript("", 0);
	mErrorMessage.clear();
	/// When starting script execution (by any means), clear button states.
	mBrick->keys()->reset();
	mState = running;
	auto ok = recreateContext();
	QCoreApplication::processEvents();
	if (!ok) {
		Q_EMIT completed(mErrorMessage, 0);
		return;
	}

	addSearchModuleDirectory(mWorkingDirectory.canonicalPath());
	if (scriptFile.isFile()) {
		addSearchModuleDirectory(scriptFile.canonicalPath());
	}

	{
		PythonQtGILScope _;
		mMainContext.evalScript(script);
	}

	QLOG_INFO() << "PythonEngineWorker: evaluation ended";

	auto wasError = mState != ready && PythonQt::self()->hadError();
	mState = ready;
	QCoreApplication::processEvents(); //dispatch events before reset
	mScriptExecutionControl->reset();
	releaseContext();
	QCoreApplication::processEvents(); //dispatch events before emitting the signal
	if (wasError) {
		Q_EMIT completed(mErrorMessage, 0);
	} else {
		Q_EMIT completed("", 0);
	}
}

void PythonEngineWorker::runDirect(const QString &command)
{
	QMutexLocker locker(&mScriptStateMutex);
	QMetaObject::invokeMethod(this, [this, command]() { doRunDirect(command); });
}

void PythonEngineWorker::doRunDirect(const QString &command)
{
	Q_EMIT startedDirectScript(0);
	if (PythonQt::self()->hadError()) {
		PythonQt::self()->clearError();
		mErrorMessage.clear();
		recreateContext();
	}
	{
		PythonQtGILScope _;
		mMainContext.evalScript(command);
	}
	QCoreApplication::processEvents();
	auto wasError = PythonQt::self()->hadError();
	if (wasError) {
		Q_EMIT completed(mErrorMessage, 0);
	} else {
		Q_EMIT completed("", 0);
	}
}

void PythonEngineWorker::updateErrorMessage(const QString &err)
{
	mErrorMessage += err;
}

void PythonEngineWorker::onScriptRequestingToQuit()
{
	throw std::logic_error("Not implemented");
}
