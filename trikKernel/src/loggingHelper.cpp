/* Copyright 2015 CyberTech Labs Ltd.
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

#include "loggingHelper.h"
#include <iostream>
#include <iomanip>
#include <QtCore/QDir>

#include <QsLog.h>
#include <QsLogDestConsole.h>

using namespace trikKernel;

QsLogging::Level LoggingHelper::sConsoleLogLevel = QsLogging::TraceLevel;

LoggingHelper::LoggingHelper(const QString &pathToLog, QsLogging::Level consoleLogLevel)
{
	const QString correctedPath = pathToLog.endsWith(QDir::separator())
			? pathToLog
			: pathToLog + QDir::separator();

	QDir logDir(correctedPath);
	if (!logDir.exists()) {
		logDir.mkpath(correctedPath);
	}

	const int maxLogSize = 10 * 1024 * 1024;
	QsLogging::Logger::instance().setLoggingLevel(QsLogging::TraceLevel);
	QsLogging::Logger::instance().addDestination(QsLogging::DestinationFactory::MakeFileDestination(
			correctedPath + "trik.log"
			, QsLogging::LogRotationOption::EnableLogRotation
			, QsLogging::MaxSizeBytes(maxLogSize)
			, QsLogging::MaxOldLogCount(2)));

	sConsoleLogLevel = consoleLogLevel;
	QsLogging::Logger::instance().addDestination(QsLogging::DestinationFactory::MakeFunctorDestination(
			[](const QString &message, QsLogging::Level level) {
				if (level >= LoggingHelper::sConsoleLogLevel) {
					std::cerr << qPrintable(message) << std::endl << std::flush;
				}
			}
			));
}

LoggingHelper::~LoggingHelper()
{
    // NOT =default: GCC 13 and Clang 17 skip typeinfo emission for
    // unique_ptr<QsLogging::Destination> with =default destructors,
    // causing link errors on RockyLinux 9 (GCC 13.3.1) and macOS 15
    // (Apple Clang 17.0.0). GCC 15 (Ubuntu 26.04) still emits it.
    Q_UNUSED(mFileDestination);
}