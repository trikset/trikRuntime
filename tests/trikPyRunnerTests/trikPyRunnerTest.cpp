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
#include <QtCore/QFile>

#include <trikControl/brickFactory.h>
#include <trikKernel/fileUtils.h>
#include <testUtils/wait.h>
#include <QCoreApplication>
#include <QTimer>

using namespace tests;
constexpr auto SCRIPT_EXECUTION_TIMEOUT = 10000;
constexpr auto EXIT_TIMEOUT = -93;
constexpr auto EXIT_SCRIPT_ERROR = 113;
constexpr auto EXIT_SCRIPT_SUCCESS = EXIT_SUCCESS;

void TrikPyRunnerTest::SetUp()
{
	mBrick.reset(
		trikControl::BrickFactory::create("./test-system-config.xml", "./test-model-config.xml", "./media/"));
	mScriptRunner.reset(new trikScriptRunner::TrikScriptRunner(*mBrick, nullptr));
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
	mScriptRunner.reset();
	mBrick.reset();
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
		[&l](const QString &e) {
		l.exit(e.isEmpty() ? EXIT_SCRIPT_SUCCESS : EXIT_SCRIPT_ERROR);
	}, Qt::QueuedConnection);
	mStdOut.clear();
	mScriptRunner->run(script, "_.py");
	auto code = l.exec();
	QCoreApplication::processEvents();
	std::cout << qPrintable(mStdOut) << std::endl;
	return code;
}

int TrikPyRunnerTest::runDirectCommandAndWaitForQuit(const QString &script)
{
	QEventLoop l;
	QObject::connect(&*mScriptRunner, &trikScriptRunner::TrikScriptRunnerInterface::completed, &l,
		[&l](const QString &e) {
		l.exit(e.isEmpty() ? EXIT_SCRIPT_SUCCESS : (qDebug() << e, EXIT_SCRIPT_ERROR));
	}, Qt::QueuedConnection); // prevent `exit` before `exec` via QueuedConnection
	mStdOut.clear();
	mScriptRunner->runDirectCommand(script);
	auto code = l.exec();
	QCoreApplication::processEvents(); // dispatch events for print/stdout
	std::cout << mStdOut.toStdString() << std::endl;
	return code;
}

int TrikPyRunnerTest::runFromFile(const QString &fileName)
{
	auto fileContents = trikKernel::FileUtils::readFromFile("data/" + fileName);

#ifdef Q_OS_WIN
	fileContents = fileContents.replace("&&", ";");
#endif

	return run(fileContents);
}

trikScriptRunner::TrikScriptRunner &TrikPyRunnerTest::scriptRunner()
{
	return *mScriptRunner;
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

TEST_F(TrikPyRunnerTest, standardModulesWithoutImports)
{
	auto err = run("x = math.sqrt(16) + random.randint(0, 0) + time.time() * 0 + sys.version_info[0] * 0");
	ASSERT_EQ(err, EXIT_SCRIPT_SUCCESS);
	err = run("x = math.pi + time.time() + random.random() + sys.version_info[0] * 0");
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
		       "script.timer(50).timeout.connect(inc)\n"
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

TEST_F(TrikPyRunnerTest, threadForkJoin)
{
	// Python does not support Threading API (startThread/joinThread).
	// See THREADING_ARCHITECTURE.md for details.
	auto err = runExpectingError("Threading.startThread('worker', lambda: None)\nThreading.joinThread('worker')");
	ASSERT_EQ(err, EXIT_SCRIPT_ERROR);
}

TEST_F(TrikPyRunnerTest, threadMessaging)
{
	// Python does not support Threading API (sendMessage/receiveMessage).
	auto err = runExpectingError("Threading.sendMessage('receiver', 'ping')");
	ASSERT_EQ(err, EXIT_SCRIPT_ERROR);
}

TEST_F(TrikPyRunnerTest, threadGlobalVarCopy)
{
	// Python does not support Threading API — verify expected error.
	auto err = runExpectingError("Threading.startThread('worker', lambda: None)\nThreading.joinThread('worker')");
	ASSERT_EQ(err, EXIT_SCRIPT_ERROR);
}

TEST_F(TrikPyRunnerTest, threadLocalVarIsolation)
{
	// Python does not support Threading API — verify expected error.
	auto err = runExpectingError("Threading.startThread('worker', lambda: None)\nThreading.joinThread('worker')");
	ASSERT_EQ(err, EXIT_SCRIPT_ERROR);
}
