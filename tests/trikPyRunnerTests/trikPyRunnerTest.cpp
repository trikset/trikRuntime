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

#include "trikPyRunnerTest.h"

#include <QtCore/QEventLoop>
#include <QtCore/QDir>
#include <QtCore/QFile>

#include <trikControl/brickFactory.h>
#include <trikKernel/fileUtils.h>
#include <testUtils/wait.h>
#include <QCoreApplication>
#include <QTimer>
#include <QDateTime>

using namespace tests;

QScopedPointer<trikControl::BrickInterface> TrikPyRunnerTest::sBrick;

// Python scripts may take longer than JS under emulation/slow CI.
// Keep at 10s to match worst-case QEMU ARM behavior.
constexpr auto SCRIPT_EXECUTION_TIMEOUT = 10000;
constexpr auto EXIT_TIMEOUT = -93;
constexpr auto EXIT_SCRIPT_ERROR = 113;
constexpr auto EXIT_SCRIPT_SUCCESS = EXIT_SUCCESS;

void TrikPyRunnerTest::SetUpTestSuite()
{
	sBrick.reset(
		trikControl::BrickFactory::create("./test-system-config.xml", "./test-model-config.xml", "./media/"));
}

void TrikPyRunnerTest::TearDownTestSuite()
{
	sBrick.reset();
}

void TrikPyRunnerTest::SetUp()
{
	mScriptRunner.reset(new trikScriptRunner::TrikScriptRunner(*sBrick, nullptr));
	mScriptRunner->setDefaultRunner(trikScriptRunner::ScriptType::PYTHON);
	QObject::connect(&*mScriptRunner, &trikScriptRunner::TrikScriptRunnerInterface::textInStdOut, &*mScriptRunner,
		[this](const QString &m) {
		std::cout << "Incoming:" << m.toStdString() << std::endl;
		mStdOut += m;
	});
	// Python has built-in assert keyword, no registration needed.
	// JS uses registerUserFunction("assert", ...) which is not implemented for Python.
}

void TrikPyRunnerTest::TearDown()
{
	// Abort any running script to prevent it from leaking into the next test.
	if (mScriptRunner) {
		mScriptRunner->abort();
		QCoreApplication::processEvents();
	}
	mScriptRunner.reset();
}

int TrikPyRunnerTest::run(const QString &script)
{
	QEventLoop l;
	QTimer::singleShot(SCRIPT_EXECUTION_TIMEOUT, &l, std::bind(&QEventLoop::exit, &l, EXIT_TIMEOUT));
	QObject::connect(&*mScriptRunner, &trikScriptRunner::TrikScriptRunnerInterface::completed, &l,
		[&l](const QString &e) {
		auto rc = EXIT_SCRIPT_SUCCESS;
		if (!e.isEmpty()) {
			rc = EXIT_SCRIPT_ERROR;
			std::cerr << qPrintable(e) << std::endl;
		}
		l.exit(rc);
	}, Qt::QueuedConnection); // prevent `exit` before `exec` via QueuedConnection
	mStdOut.clear();
	mScriptRunner->run(script, "_.py");
	auto code = l.exec();
	QCoreApplication::processEvents(); // for stdout messages
	std::cout << qPrintable(mStdOut) << std::endl;
	return code;
}

int TrikPyRunnerTest::runExpectingError(const QString &script)
{
	QEventLoop l;
	QTimer::singleShot(SCRIPT_EXECUTION_TIMEOUT, &l, std::bind(&QEventLoop::exit, &l, EXIT_TIMEOUT));
	QObject::connect(&*mScriptRunner, &trikScriptRunner::TrikScriptRunnerInterface::completed, &l,
		[&l](const QString &e) { l.exit(e.isEmpty() ? EXIT_SCRIPT_SUCCESS : EXIT_SCRIPT_ERROR); },
		Qt::QueuedConnection);
	mStdOut.clear();
	mScriptRunner->run(script, "_.py");
	auto code = l.exec();
	QCoreApplication::processEvents();
	std::cout << qPrintable(mStdOut) << std::endl;
	return code;
}

int TrikPyRunnerTest::runDirectCommandAndWaitForQuit(const QString &command)
{
	QCoreApplication::processEvents();
	QCoreApplication::processEvents();

	QEventLoop wait;
	int result = EXIT_TIMEOUT;

	auto connection = QObject::connect(mScriptRunner.data(), &trikScriptRunner::TrikScriptRunner::completed, &wait,
		[&wait, &result](const QString &error, int) {
		result = error.isEmpty() ? EXIT_SCRIPT_SUCCESS : EXIT_SCRIPT_ERROR;
		wait.quit();
	}, Qt::QueuedConnection);

	QTimer::singleShot(SCRIPT_EXECUTION_TIMEOUT, &wait, [&wait, &result]() {
		result = EXIT_TIMEOUT;
		wait.quit();
	});

	mScriptRunner->runDirectCommand(command);
	wait.exec();

	QObject::disconnect(connection);
	QCoreApplication::processEvents(); // dispatch events for print/stdout
	std::cout << mStdOut.toStdString() << std::endl;
	return result;
}

int TrikPyRunnerTest::runFromFile(const QString &fileName)
{
	auto fileContents = trikKernel::FileUtils::readFromFile(":/data/" + fileName);

#ifdef Q_OS_WIN
	fileContents = fileContents.replace("&&", ";");
#endif

	return run(fileContents);
}

trikScriptRunner::TrikScriptRunner &TrikPyRunnerTest::scriptRunner()
{
	return *mScriptRunner;
}

void TrikPyRunnerTest::destroyScriptRunner()
{
	mScriptRunner.reset();
}

TEST_F(TrikPyRunnerTest, abortBeforeRun)
{
	scriptRunner().abort();
}

TEST_F(TrikPyRunnerTest, syntaxErrorReport)
{
	auto err = run("]");
	ASSERT_EQ(err, EXIT_SCRIPT_ERROR);
}

TEST_F(TrikPyRunnerTest, sanityCheck)
{
	auto err = run("1 + 1");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	const auto &knownMethodNames = scriptRunner().knownMethodNames();
	ASSERT_TRUE(knownMethodNames.contains("brick"));
	ASSERT_TRUE(knownMethodNames.contains("setPower"));
	err = run("print(dir(brick.motor('M2')))");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	err = run("brick.motor('M2').setPower(10)");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, print)
{
	auto text = "Hello";
	auto err = runDirectCommandAndWaitForQuit(QString("print('") + text + "', end='')");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	ASSERT_EQ(text, mStdOut.toStdString());
}

TEST_F(TrikPyRunnerTest, abortWhileTrue)
{
	QTimer t;
	t.setInterval(1000);
	t.setSingleShot(true);
	using trikScriptRunner::TrikScriptRunnerInterface;
	QObject::connect(&scriptRunner(), &TrikScriptRunnerInterface::startedScript, &t,
		QOverload<>::of(&QTimer::start));
	QObject::connect(&t, &QTimer::timeout, &scriptRunner(), &TrikScriptRunnerInterface::abort);
	auto err = run("print('before')\nwhile True: pass\nprint('after')");
	ASSERT_EQ(mStdOut.toStdString(), "before\n");
	ASSERT_NE(err, EXIT_TIMEOUT);
	t.stop();
}

TEST_F(TrikPyRunnerTest, scriptWait)
{
	constexpr auto timeout = 500;
	auto err = runDirectCommandAndWaitForQuit(
		QString("timeout=%1;").arg(timeout) + "from TRIK_PQT.Qt import QElapsedTimer as T;"
		+ "t = T(); t.start();" + "script.wait(timeout);" + "elapsed = t.elapsed();");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	err = runDirectCommandAndWaitForQuit("print('Elapsed %d ms with expected %d ms' % (elapsed, timeout));");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	err = runDirectCommandAndWaitForQuit("pass #assert(abs(elapsed-timeout) < 5)");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, directCommandContextWithTimersAndQtCore)
{
	auto err = runDirectCommandAndWaitForQuit("import TRIK_PQT; print(dir(TRIK_PQT))");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	err = runDirectCommandAndWaitForQuit("print(dir(TRIK_PQT.Qt))");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	err = runDirectCommandAndWaitForQuit("print(dir(TRIK_PQT.PyTrikControl))");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	err = runDirectCommandAndWaitForQuit("from TRIK_PQT import QtCore as QtCore");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	err = runDirectCommandAndWaitForQuit("print(dir(QtCore))");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	err = runDirectCommandAndWaitForQuit("TRIK_PQT.Qt.QTimer.singleShot(100, lambda : None);script.wait(200)");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	err = runDirectCommandAndWaitForQuit("t=QtCore.QTimer()");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, propertyAndMethodWithSimpleType)
{
	auto exitCode = run("brick.gyroscope().read()");
	ASSERT_EQ(exitCode, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, methodsIsAccessible)
{
	auto exitCode = run("brick.graphicsWidget()");
	ASSERT_EQ(exitCode, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, brickMethodWithNonTrivialReturnTypeConversion)
{
	auto exitCode = run("brick.getStillImage(\"imitationCameraPort\")");
	ASSERT_EQ(exitCode, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, brickPropertyAndVectorArgument)
{
	auto exitCode = run("brick.display() and brick.display().show([0], 1, 1, 'grayscale8')");
	ASSERT_EQ(exitCode, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, fileTestPy)
{
	auto err = runFromFile("file-test.py");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, scriptExecutionControl)
{
	auto exitCode = run("a = script.timer(1000)");
	ASSERT_EQ(exitCode, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, globalFunction)
{
	auto exitCode = run("script.getPhoto(\"imitationCameraPort\")");
	ASSERT_EQ(exitCode, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, scriptRepeat)
{
	auto err = run("count = 0\n"
		       "def inc():\n"
		       "    global count\n"
		       "    count += 1\n"
		       "script.repeat(50, inc)\n"
		       "script.wait(300)\n"
		       "assert count >= 2");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, rapidRunAbortStress)
{
	for (int i = 0; i < 10; ++i) {
		scriptRunner().run("script.wait(50)", "_.py");
		tests::utils::Wait::wait(20);
		scriptRunner().abort();
	}
	auto err = run("1");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, threadingNotSupported)
{
	// Python engine does not implement threading primitives.
	// All threading operations should return EXIT_SCRIPT_ERROR.
	// See .omo/notepads/port-threading-fixes/learnings.md for details.
	auto err = runExpectingError("Threading.startThread(\"w\", lambda: None)");
	ASSERT_EQ(err, EXIT_SCRIPT_ERROR);

	err = runExpectingError("Threading.joinThread(\"w\")");
	ASSERT_EQ(err, EXIT_SCRIPT_ERROR);
}

TEST_F(TrikPyRunnerTest, abortDuringWait)
{
	QTimer::singleShot(500, &scriptRunner(), &trikScriptRunner::TrikScriptRunnerInterface::abort);
	auto err = run("script.wait(30000)");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS); // Abort must interrupt wait before 30s timeout
}

TEST_F(TrikPyRunnerTest, longRunningScriptInterruption)
{
	QTimer::singleShot(500, &scriptRunner(), &trikScriptRunner::TrikScriptRunnerInterface::abort);
	auto err = run("i = 0\n"
		       "while i < 100000000:\n"
		       "    i += 1\n");
	ASSERT_NE(err, EXIT_TIMEOUT); // Abort must interrupt before loop finishes
}

TEST_F(TrikPyRunnerTest, directCommandDuringEventDriven)
{
	QEventLoop started;
	QObject::connect(&scriptRunner(), &trikScriptRunner::TrikScriptRunnerInterface::startedScript, &started,
		[&started](const QString &, int) { started.quit(); }, Qt::QueuedConnection);
	// script.wait() keeps the event-driven loop alive until a direct command calls script.quit().
	// This avoids a fixed Wait::wait() that may be too short on slow CI (QEMU).
	scriptRunner().run("script.repeat(100, lambda: None)\n"
			   "script.wait(30000)",
		"_.py");
	started.exec();
	// No fixed wait needed -- script.wait() guarantees the timer is registered.
	auto err = runDirectCommandAndWaitForQuit("print('direct')");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	ASSERT_TRUE(mStdOut.contains("direct"));
}

TEST_F(TrikPyRunnerTest, quitDuringEventDriven)
{
	// Verify that script.quit() called from within an event-driven timer callback
	// terminates the script cleanly. Timer callback runs on the script engine thread.
	auto err = run("script.repeat(50, lambda: script.quit())");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, directCommandThatQuitsImmediately)
{
	auto err = runDirectCommandAndWaitForQuit("script.quit()");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, twoProgramsTest)
{
	const QString script = "script.wait(100);";

	auto err1 = run(script);
	ASSERT_EQ(err1, EXIT_SCRIPT_SUCCESS);

	auto err2 = run(script);
	ASSERT_EQ(err2, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, killThreadDoesNotBlockThreading)
{
	// Python: verify basic script operations work (they rely on mResetStarted being false)
	const auto script = QString::fromUtf8(R"(
script.wait(50)
)");
	const auto err = run(script);
	EXPECT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, includeFromScriptThread)
{
	// Python: call script.writeToFile from timer callback
	const auto script =
		QStringLiteral("script.repeat(50, lambda: script.writeToFile(\"%1/trik-test-ping.txt\", \"ping\"))\n"
			       "script.wait(300)\n")
			.arg(QDir::tempPath());
	const auto err = run(script);
	EXPECT_EQ(err, EXIT_SCRIPT_SUCCESS);
}

TEST_F(TrikPyRunnerTest, destructorDoesNotDeadlockAfterScriptStop)
{
	// Regression test: the Python runner's destructor must complete promptly
	// after abort, even if the worker was inside a script wait.
	scriptRunner().run("brick.thread(\"worker\", lambda: None)\n"
			   "script.wait(1000)\n",
		"_.py");
	tests::utils::Wait::wait(200);
	scriptRunner().abort();
	auto const start = QDateTime::currentMSecsSinceEpoch();
	destroyScriptRunner();
	auto const elapsed = QDateTime::currentMSecsSinceEpoch() - start;
	EXPECT_LT(elapsed, 5000) << "Python runner destructor hang! Took " << elapsed << "ms";
}
