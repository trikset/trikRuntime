/* Copyright 2014 - 2015 CyberTech Labs Ltd.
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

#include "trikJsRunnerTest.h"

#include <QtCore/QEventLoop>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QCoreApplication>

#include <trikControl/brickFactory.h>
#include <trikKernel/fileUtils.h>
#include <testUtils/wait.h>
#include <QRandomGenerator>
#include <QTimer>
#include <QOperatingSystemVersion>
#include <QDateTime>

#include <QtNetwork/QTcpSocket>
#include <QJsonDocument>
#include <QJsonObject>

using namespace tests;

QScopedPointer<trikControl::BrickInterface> TrikJsRunnerTest::sBrick;

constexpr auto SCRIPT_EXECUTION_TIMEOUT = 5000;
constexpr auto EXIT_TIMEOUT = -93;
constexpr auto EXIT_SCRIPT_ERROR = 113;
constexpr auto EXIT_SCRIPT_SUCCESS = EXIT_SUCCESS;

/// Log destination that captures all messages for test verification.
class ScriptRunnerLogCapture : public QsLogging::Destination
{
public:
	explicit ScriptRunnerLogCapture(QString &capture)
		: mCapture(capture)
	{
	}
	void write(const QString &message, QsLogging::Level) override
	{
		mCapture += message + '\n';
	}
	bool isValid() override
	{
		return true;
	}

private:
	QString &mCapture;
};

void TrikJsRunnerTest::SetUpTestSuite()
{
	sBrick.reset(
		trikControl::BrickFactory::create("./test-system-config.xml", "./test-model-config.xml", "./media"));
}

void TrikJsRunnerTest::TearDownTestSuite()
{
	sBrick.reset();
}

void TrikJsRunnerTest::SetUp()
{
	mStdOut.clear();
	mLogCapture.clear();
	mScriptRunner.reset(new trikScriptRunner::TrikScriptRunner(*sBrick, nullptr));
	mScriptRunner->setDefaultRunner(trikScriptRunner::ScriptType::JAVASCRIPT);
	auto wrappedAssert = [](ScriptValue /*thisObj*/, const QVector<ScriptValue> &args) -> ScriptValue {
		if (args.size() != 1) {
			ADD_FAILURE() << "'assert' shall have exactly one argument";
			return {};
		}

		if (!args[0].toBool()) {
			ADD_FAILURE() << "Assertion failure";
		}

		return {};
	};
	mScriptRunner->registerUserFunction("assert", std::move(wrappedAssert));
	QObject::connect(mScriptRunner.data(), &trikScriptRunner::TrikScriptRunnerInterface::textInStdOut,
		mScriptRunner.data(), [this](const QString &m) { mStdOut += m; });

	mLogCaptureDest = QSharedPointer<ScriptRunnerLogCapture>(new ScriptRunnerLogCapture(mLogCapture));
	QsLogging::Logger::instance().addDestination(mLogCaptureDest);
}

void TrikJsRunnerTest::TearDown()
{
	// Drain stale completed signals before reset
	mScriptRunner.reset();
	// Now safe to remove log capture — no more background threads alive.
	if (mLogCaptureDest) {
		QsLogging::Logger::instance().removeDestination(mLogCaptureDest);
		mLogCaptureDest.reset();
	}
}

int TrikJsRunnerTest::run(const QString &script, const QString &file)
{
	mStdOut.clear();
	QEventLoop wait;
	QObject::connect(mScriptRunner.data(), &trikScriptRunner::TrikScriptRunner::completed, &wait,
		[&wait](QString error, int) {
		if (!error.isEmpty()) {
			std::cout << "Engine returned error:" << error.toStdString() << std::endl;
		}
		wait.exit(error.isEmpty() ? EXIT_SCRIPT_SUCCESS : EXIT_SCRIPT_ERROR);
	}, Qt::QueuedConnection); // prevent `exit` before `exec` via QueuedConnection
	QTimer::singleShot(SCRIPT_EXECUTION_TIMEOUT, &wait, std::bind(&QEventLoop::exit, &wait, EXIT_TIMEOUT));

	mScriptRunner->run(script, file);
	auto exitCode = wait.exec();
	if (!mStdOut.isEmpty())
		std::cout << "stdout:" << mStdOut.toStdString() << std::endl;
	return exitCode;
}

int TrikJsRunnerTest::runDirectCommandAndWaitForQuit(const QString &script)
{
	QEventLoop wait;
	QObject::connect(mScriptRunner.data(), &trikScriptRunner::TrikScriptRunner::completed, &wait,
		[&wait](QString error, int) {
		if (!error.isEmpty()) {
			std::cout << "Engine returned error:" << error.toStdString() << std::endl;
		}
		wait.exit(error.isEmpty() ? EXIT_SCRIPT_SUCCESS : EXIT_SCRIPT_ERROR);
	}, Qt::QueuedConnection); // prevent `exit` before `exec` via QueuedConnection
	QTimer::singleShot(SCRIPT_EXECUTION_TIMEOUT, &wait, std::bind(&QEventLoop::exit, &wait, EXIT_TIMEOUT));
	mScriptRunner->runDirectCommand(script);

	auto exitCode = wait.exec();
	if (!mStdOut.isEmpty())
		std::cout << "stdout:" << mStdOut.toStdString() << std::endl;
	return exitCode;
}

int TrikJsRunnerTest::runFromFile(const QString &fileName)
{
	try {
		QString fileContents = trikKernel::FileUtils::readFromFile(":/data/" + fileName);

		if (QOperatingSystemVersion::currentType() == QOperatingSystemVersion::OSType::Windows) {
			fileContents = fileContents.replace("&&", ";");
		}
		return run(fileContents, fileName);
	} catch (trikKernel::TrikRuntimeException &e) {
		std::cout << e.what() << std::endl;
		return EXIT_SCRIPT_ERROR;
	}
}

trikScriptRunner::TrikScriptRunner &TrikJsRunnerTest::scriptRunner()
{
	return *mScriptRunner;
}

void TrikJsRunnerTest::destroyScriptRunner()
{
	mScriptRunner.reset();
}

TEST_F(TrikJsRunnerTest, sanityCheck)
{
	auto errCode = run("1", "_.js");
	ASSERT_EQ(errCode, EXIT_SCRIPT_SUCCESS);
	errCode = run("1 + 1", "_.js");
	ASSERT_EQ(errCode, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, syntaxErrorCheck)
{
	auto errCode = run("/1", "_.js");
	ASSERT_EQ(errCode, EXIT_SCRIPT_ERROR);
}

TEST_F(TrikJsRunnerTest, AbortWhileTrueCheck)
{
	QTimer t;
	t.setInterval(1000);
	t.setSingleShot(true);
	using trikScriptRunner::TrikScriptRunnerInterface;
	QObject::connect(&scriptRunner(), &TrikScriptRunnerInterface::startedScript, &t,
		QOverload<>::of(&QTimer::start));
	QObject::connect(&t, &QTimer::timeout, &scriptRunner(), &TrikScriptRunnerInterface::abort);
	auto err = run("print('before'); while(1) { /**/ } print('after');", "_.js");
	ASSERT_EQ(mStdOut.toStdString(), "before\n");
	ASSERT_NE(err, EXIT_TIMEOUT);
	t.stop();
}

TEST_F(TrikJsRunnerTest, scriptWaitQuit)
{
	const QString test = "s = Date.now();"
			     "timeout=%1;"
			     "script.wait(timeout);"
			     "e = Date.now();"
			     "print('Elapsed ', e-s, ' ms with expected ', timeout, ' ms');"
			     "/*assert(Math.abs(e-s-timeout) <= Math.max(2, timeout/111));*/"
			     "script.quit();";

	for (auto &&t : {1000, 500, 200, 100, 50, 20, 10, 5, 3, 0}) {
		auto err = runDirectCommandAndWaitForQuit(test.arg(t));
		EXPECT_EQ(err, EXIT_SCRIPT_SUCCESS);
		mStdOut.clear();
	}
}

TEST_F(TrikJsRunnerTest, twoProgramsTest)
{
	auto err1 = run("script.wait(500);", "_.js");
	Q_UNUSED(err1) // No ASSERT on first run — it's a setup for the second
	auto err2 = run("script.wait(500);", "_.js");
	ASSERT_EQ(err2, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, printTest)
{
	mStdOut.clear();
	const QString text = "Hello";
	auto err = runDirectCommandAndWaitForQuit("print('" + text + "');script.quit();");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	ASSERT_EQ(text + '\n', mStdOut);
}

TEST_F(TrikJsRunnerTest, brickInterfaceAccess)
{
	const auto &knownMethodNames = scriptRunner().knownMethodNames();
	ASSERT_TRUE(knownMethodNames.contains("brick"));
	ASSERT_TRUE(knownMethodNames.contains("setPower"));
	auto errCode = run("brick.sensor(A1).read()", "_.js");
	ASSERT_EQ(errCode, EXIT_SCRIPT_SUCCESS);
	errCode = run("brick.graphicsWidget()", "_.js");
	ASSERT_EQ(errCode, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, fileTestJs)
{
	auto errCode = runFromFile("file-test.js");
	ASSERT_EQ(errCode, EXIT_SCRIPT_SUCCESS);
}

#ifndef Q_OS_WIN
TEST_F(TrikJsRunnerTest, asyncSystemTest)
{
	const QString testFile = "async-system-test.txt";
	QFile::remove(testFile);
	ASSERT_FALSE(QFileInfo::exists(testFile));

	const QString script = "script.system(\"sleep 1 && echo 123 > " + testFile + "\");\n";

	auto exitCode = run(script, "_.js");
	ASSERT_EQ(exitCode, EXIT_SCRIPT_SUCCESS);

	// Wait for the async system command to finish (with timeout)
	QEventLoop wait;
	QTimer timeout;
	timeout.setSingleShot(true);
	bool confirmed = false;
	QObject::connect(&timeout, &QTimer::timeout, &wait, [&wait, &confirmed]() {
		confirmed = true;
		wait.quit();
	});
	// Poll for file existence every 100ms instead of fixed sleep
	auto pollTimer = new QTimer(&wait);
	QObject::connect(pollTimer, &QTimer::timeout, &wait, [&wait, testFile]() {
		if (QFileInfo::exists(testFile)) {
			wait.quit();
		}
	});
	timeout.start(10000);
	pollTimer->start(100);
	wait.exec();
	pollTimer->stop();

	EXPECT_TRUE(QFileInfo::exists(testFile));
	QFile::remove(testFile);
	if (confirmed) {
		ADD_FAILURE() << "Timed out waiting for async system command to create file";
	}
}
#endif

TEST_F(TrikJsRunnerTest, syncSystemTest)
{
	QFile testFile("test");
	testFile.remove();
	ASSERT_FALSE(testFile.exists());
	runFromFile("sync-system-test.js");
	ASSERT_TRUE(testFile.exists());
}

TEST_F(TrikJsRunnerTest, directCommandTest)
{
	QFile testFile("test");
	testFile.remove();
	ASSERT_FALSE(testFile.exists());
	runDirectCommandAndWaitForQuit("script.system('echo 123 > test', true);");
	ASSERT_TRUE(testFile.exists());

	runDirectCommandAndWaitForQuit("script.system('"
#ifdef Q_OS_WIN
				       "DEL"
#else
				       "rm"
#endif
				       " test', true);");
	ASSERT_FALSE(testFile.exists());
	runDirectCommandAndWaitForQuit("script.quit();");
}

TEST_F(TrikJsRunnerTest, directCommandThatQuitsImmediatelyTest)
{
	auto testFileName = "test" + QString::number(QRandomGenerator::global()->generate(), 16);
	::remove(testFileName.toStdString().c_str());
	ASSERT_FALSE(QFileInfo::exists(testFileName));
	auto exitCode = runDirectCommandAndWaitForQuit(
		"script.system('echo 123 > " + testFileName + "', true); script.quit();");
	ASSERT_EQ(exitCode, EXIT_SCRIPT_SUCCESS);
	ASSERT_TRUE(QFileInfo::exists(testFileName));
	runDirectCommandAndWaitForQuit("script.system('"
#ifdef Q_OS_WIN
				       "DEL"
#else
				       "rm"
#endif
				       " "
				       + testFileName + "', true); script.quit();");
	ASSERT_FALSE(QFileInfo::exists(testFileName));
}

TEST_F(TrikJsRunnerTest, eventDrivenTimerTest)
{
	auto err = run("var count = 0; script.repeat(50, function() { count++; }); script.wait(300); assert(count >= "
		       "2); script.quit();",
		"_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, abortDuringWait)
{
	QTimer::singleShot(500, &scriptRunner(), &trikScriptRunner::TrikScriptRunnerInterface::abort);
	auto err = run("script.wait(30000);", "_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS); // Abort must interrupt wait before 30s timeout
}

TEST_F(TrikJsRunnerTest, rapidRunAbortStress)
{
	for (int i = 0; i < 10; ++i) {
		scriptRunner().run("script.wait(50);", "_.js");
		tests::utils::Wait::wait(20);
		scriptRunner().abort();
	}
	auto err = run("1", "_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

// === Direct Commands ===

TEST_F(TrikJsRunnerTest, threadForkJoin)
{
	auto err =
		run("Threading.startThread(\"worker\", \"function() { }\"); Threading.joinThread(\"worker\");", "_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, threadMessaging)
{
	auto err = run(
		"Threading.startThread(\"sender\", \"function() { Threading.sendMessage('receiver', 'ping'); }\"); "
		"Threading.startThread(\"receiver\", \"function() { var msg = Threading.receiveMessage(true); "
		"assert(msg == 'ping'); }\"); Threading.joinThread(\"sender\"); Threading.joinThread(\"receiver\");",
		"_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, threadKill)
{
	auto err = run("Threading.startThread(\"worker\", \"function() { while(true) { } }\"); "
		       "Threading.killThread(\"worker\"); Threading.joinThread(\"worker\");",
		"_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, threadErrorPropagation)
{
	auto err = run("Threading.startThread(\"bad\", \"function() { throw new Error('oops'); }\"); "
		       "Threading.joinThread(\"bad\");",
		"_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_ERROR);
}

TEST_F(TrikJsRunnerTest, threadLocalVarIsolation)
{
	const QString script = "var mainVar = \"hello\";\n"
			       "Threading.startThread(\"worker\", function() {\n"
			       "    assert(mainVar === \"hello\");\n"
			       "});\n"
			       "Threading.joinThread(\"worker\");\n";
	auto err = run(script, "_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, threadGlobalVarCopy)
{
	const QString script = "var shared = \"original\";\n"
			       "Threading.startThread(\"worker\", function() {\n"
			       "    shared = \"worker\";\n"
			       "});\n"
			       "Threading.joinThread(\"worker\");\n"
			       "assert(shared === \"original\");\n";
	auto err = run(script, "_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, threadConcurrentMessaging)
{
	// Echo pattern between two ScriptThreads. Both "echo" and "client" are
	// real ScriptThreads, so both can use sendMessage/receiveMessage.
	// The main thread (ScriptEngineWorker) cannot use receiveMessage.
	auto err =
		run("Threading.startThread(\"echo\", \"function() { var msg = Threading.receiveMessage(true); "
		    "Threading.sendMessage('client', msg); }\"); Threading.startThread(\"client\", \"function() { "
		    "Threading.sendMessage('echo', 'hello'); var reply = Threading.receiveMessage(true); assert(reply "
		    "== 'hello'); }\"); Threading.joinThread(\"echo\"); Threading.joinThread(\"client\");",
			"_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

// === Event-Driven Interop ===

TEST_F(TrikJsRunnerTest, directCommandDuringEventDriven)
{
	QEventLoop started;
	QObject::connect(&scriptRunner(), &trikScriptRunner::TrikScriptRunnerInterface::startedScript, &started,
		[&started](const QString &, int) { started.quit(); }, Qt::QueuedConnection);
	// script.wait() keeps the event-driven loop alive until a direct command calls script.quit().
	// This avoids a fixed Wait::wait() that may be too short on slow CI (QEMU).
	scriptRunner().run("script.repeat(100, function() { }); "
			   "script.wait(30000);",
		"_.js");
	started.exec();
	// No fixed wait needed -- script.wait() guarantees the timer is registered.
	auto err = runDirectCommandAndWaitForQuit("print('direct'); script.quit();");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	ASSERT_TRUE(mStdOut.contains("direct"));
}

TEST_F(TrikJsRunnerTest, sensorPollingTest)
{
	auto err = run("var val = brick.sensor(A1).read(); assert(val >= 0);", "_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, includeTest)
{
	auto err = runFromFile("include-main.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, rapidRunAbortWithDiagnosticLogging)
{
	QTimer::singleShot(200, &scriptRunner(), &trikScriptRunner::TrikScriptRunnerInterface::abort);
	auto err = run("script.wait(30000);", "_.js");
	EXPECT_NE(err, EXIT_TIMEOUT);
	EXPECT_TRUE(mLogCapture.contains("[ScriptRunner]"));
	EXPECT_TRUE(mLogCapture.contains("Script started"));
}

TEST_F(TrikJsRunnerTest, concurrentMessagingWithThreadScaling)
{
	auto err = run("Threading.startThread(\"echo\", \"function() { "
		       "    for (var i = 0; i < 5; i++) { "
		       "        var msg = Threading.receiveMessage(true); "
		       "        Threading.sendMessage('client' + i, msg); "
		       "    } "
		       "}\"); "
		       "for (var i = 0; i < 5; i++) { "
		       "    Threading.startThread('client' + i, \"function() { "
		       "        Threading.sendMessage('echo', 'hello'); "
		       "        var reply = Threading.receiveMessage(true); "
		       "        assert(reply == 'hello'); "
		       "    }\"); "
		       "} "
		       "Threading.joinThread(\"echo\"); "
		       "for (var i = 0; i < 5; i++) { "
		       "    Threading.joinThread('client' + i); "
		       "}",
		"_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	EXPECT_TRUE(mLogCapture.contains("[ScriptRunner] Thread created:"));
	EXPECT_TRUE(mLogCapture.contains("[ScriptRunner] Thread state:"));
	EXPECT_TRUE(mLogCapture.contains("[ScriptRunner] Thread join:"));
}

TEST_F(TrikJsRunnerTest, longRunningScriptInterruption)
{
	QTimer::singleShot(500, &scriptRunner(), &trikScriptRunner::TrikScriptRunnerInterface::abort);
	auto err = run("print('starting'); "
		       "for (var i = 0; i < 1000000000; i++) { "
		       "    Math.sqrt(i); "
		       "} "
		       "print('finished');",
		"_.js");
	ASSERT_NE(err, EXIT_TIMEOUT);
	EXPECT_TRUE(mLogCapture.contains("[ScriptRunner] Script started"));
}

// === Event-Driven Interop (continued) ===

TEST_F(TrikJsRunnerTest, quitDuringEventDriven)
{
	// Verify that script.quit() terminates the script cleanly in event-driven mode.
	// script.run() enters event-driven mode, script.quit() triggers stopRunning.
	auto err = run("script.run(); script.quit();", "_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, threadResetDuringExecution)
{
	// Verify that abort/reset during thread execution does not hang or crash.
	// Exercises re-entrant waitForAll and reset re-queue from ScriptThread.
	// Use started-signal to ensure thread is executing before aborting.
	for (int i = 0; i < 3; ++i) {
		QEventLoop started;
		QObject::connect(&scriptRunner(), &trikScriptRunner::TrikScriptRunnerInterface::startedScript, &started,
			[&started](const QString &, int) { started.quit(); }, Qt::QueuedConnection);
		scriptRunner().run("Threading.startThread(\"worker\", \"function() { "
				   "    var x = 0; "
				   "    for (var i = 0; i < 100000; i++) { x += i; } "
				   "}\"); "
				   "Threading.joinThread(\"worker\");",
			"_.js");
		started.exec();
		tests::utils::Wait::wait(50);
		scriptRunner().abort();
		tests::utils::Wait::wait(100);
	}
	auto err = run("1", "_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, includeDuringEventDriven)
{
	// Verify that include() works correctly when called from within an event-driven
	// timer callback. This exercises the cross-thread include dispatch fix.
	auto err = run("script.repeat(50, function() { include('include-test.js'); }); "
		       "script.wait(300); "
		       "script.quit();",
		"_.js");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, killThreadDoesNotBlockThreading)
{
	// After killThread, startThread must still work (mResetStarted must not be stuck)
	// Regression for: killThread() calls tryAcquireReset() which sets mResetStarted=true
	// and never clears it, blocking all subsequent thread operations.
	const auto script = QString::fromUtf8(R"(
Threading.startThread("worker1", function() { while(true) {} });
Threading.killThread("worker1");
Threading.joinThread("worker1");
// Without A1 fix, mResetStarted is stuck → next line fails silently
Threading.startThread("worker2", function() { });
Threading.joinThread("worker2");
)");
	const auto err = run(script, "_.js");
	EXPECT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, includeFromScriptThread)
{
	// include() from a ScriptThread timer callback must dispatch to worker thread
	const auto script = QString::fromUtf8(R"(
Threading.startThread("worker", function() {
    script.repeat(50, function() {
        include("include-test.js");
    });
    script.wait(300);
});
Threading.joinThread("worker");
)");
	const auto err = run(script, "_.js");
	EXPECT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikJsRunnerTest, destructorDoesNotDeadlockAfterScriptStop)
{
	// Deadlock: worker in resetBrick()'s nested event loop, main thread
	// blocked by BlockingQueuedConnection in ~TrikJavaScriptRunner().
	//
	// Path: run a script that enters waitForAll() event loop via threading.
	// Abort queues stopScript -> Threading::reset -> resetBrick. Worker processes
	// resetBrick, enters nested event loop, queues mBrick->reset() to main.
	// But the main thread is already blocked by BlockingQueuedConnection
	// (from ~TrikJavaScriptRunner called immediately after abort),
	// so mBrick->reset() never processes, resetCompleted never fires -> DEADLOCK.
	//
	// Using threading + joinThread forces the worker into waitForAll()'s
	// nested event loop, which is the necessary condition for the deadlock.

	scriptRunner().run("Threading.startThread(\"worker\", function() { while(true) { } });"
			   "Threading.joinThread(\"worker\");",
		"_.js");
	tests::utils::Wait::wait(200);
	scriptRunner().abort();
	auto const start = QDateTime::currentMSecsSinceEpoch();
	destroyScriptRunner();
	auto const elapsed = QDateTime::currentMSecsSinceEpoch() - start;
	EXPECT_LT(elapsed, 5000) << "Destructor deadlock! Took " << elapsed << "ms";
}

TEST_F(TrikJsRunnerTest, variableServerQuery)
{
	// Start an event-driven script that sets variables and keeps the engine alive.
	QEventLoop started;
	QObject::connect(&scriptRunner(), &trikScriptRunner::TrikScriptRunnerInterface::startedScript, &started,
		[&started](const QString &, int) { started.quit(); }, Qt::QueuedConnection);
	scriptRunner().run("var web = {};"
			   "web.myNum = 42;"
			   "web.myStr = 'hello';"
			   "web.myBool = true;"
			   "web.myNull = null;"
			   "Threading.startThread(\"worker\", function() { script.run(); });"
			   "script.run();",
		"_.js");
	started.exec();

	// Connect to the variables server via event loop (non-blocking).
	QTcpSocket socket;
	QEventLoop connectedLoop;
	QTimer connectTimeout;
	connectTimeout.setSingleShot(true);
	QObject::connect(&socket, &QTcpSocket::connected, &connectedLoop, &QEventLoop::quit);
	QObject::connect(&connectTimeout, &QTimer::timeout, &connectedLoop, &QEventLoop::quit);
	socket.connectToHost(QHostAddress::LocalHost, 10000);
	connectTimeout.start(1000);
	connectedLoop.exec();
	connectTimeout.stop();

	if (socket.state() != QAbstractSocket::ConnectedState) {
		scriptRunner().abort();
		GTEST_SKIP() << "Variables server port 10000 not available";
	}

	// waitForReadyRead polling instead of QEventLoop + readyRead signal:
	// On Windows, readyRead can fire with empty data on connection close
	// before the async signal chain completes. Polling is reliable everywhere.
	// Use 15s timeout for slow CI runners (QEMU ARM, macOS, RockyLinux).
	QByteArray response;
	socket.write("GET /web/ HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
	// Use a local event loop to flush the write buffer AND allow the full
	// cross-thread signal chain to complete: TrikVariablesServer emits
	// getVariables (queued -> worker thread), the worker emits
	// variablesReady (queued -> main thread), then sendHTTPResponse writes.
	// flush() and waitForBytesWritten cannot trigger the queued signal
	// delivery needed for the response; waitForReadyRead may also skip
	// Qt meta-calls under ASan. A manual loop with processEvents works but
	// a full QEventLoop propagates all queued signals correctly.
	QEventLoop loop;
	QTimer pollTimer;
	pollTimer.setSingleShot(true);
	QObject::connect(&socket, &QTcpSocket::readyRead, &loop, &QEventLoop::quit);
	QObject::connect(&pollTimer, &QTimer::timeout, &loop, &QEventLoop::quit);
	pollTimer.start(15000);
	while (response.indexOf("\r\n\r\n") < 0) {
		response += socket.readAll();
		if (response.contains("\r\n\r\n")) break;
		loop.exec();
		if (!pollTimer.isActive()) break;
	}
	pollTimer.stop();

	scriptRunner().abort();

	std::cerr << "=== CAPTURED LOG ===\n" << mLogCapture.toStdString() << "\n=== END LOG ===\n";

	int bodyStart = response.indexOf("\r\n\r\n");
	ASSERT_GT(bodyStart, 0) << "No HTTP response (size=" << response.size() << ")";
	QByteArray body = response.mid(bodyStart + 4);

	QJsonDocument doc = QJsonDocument::fromJson(body);
	ASSERT_TRUE(doc.isObject()) << "Response not JSON: " << body.toStdString();
	QJsonObject obj = doc.object();

	ASSERT_EQ(obj["myNum"].toString().toStdString(), "42");
	ASSERT_EQ(obj["myStr"].toString().toStdString(), "hello");
	ASSERT_EQ(obj["myBool"].toString().toStdString(), "true");
	// null.toString() becomes "null" (string) in the variables server
	ASSERT_TRUE(obj["myNull"].isNull() || obj["myNull"].isUndefined()
		    || obj["myNull"].toString().toStdString() == "null");
}
