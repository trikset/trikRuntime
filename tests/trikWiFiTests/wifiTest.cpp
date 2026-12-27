/* Copyright 2026 CyberTech Labs Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License. */

// clazy:excludeall=returning-void-expression,non-pod-global-static
// GoogleTest's ASSERT and TEST macros generate these constructs.
#include <gtest/gtest.h>

#include <QtCore/QTemporaryDir>
#include <QtTest/QSignalSpy>

#include <cstdio>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "trikWiFiWorker.h"
#include "wpaSupplicantCommunicator.h"

namespace {

using trikWiFi::TrikWiFiWorker;
using trikWiFi::WpaSupplicantCommunicator;

/// A local datagram peer that can queue replies without starting wpa_supplicant.
class WiFiTransport : public testing::Test
{
protected:
	QTemporaryDir directory;
	int daemon = -1;

	void SetUp() override
	{
		ASSERT_TRUE(directory.isValid());
		daemon = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
		ASSERT_GE(daemon, 0);
		const auto address = socketAddress(QStringLiteral("daemon"));
		ASSERT_EQ(bind(daemon, reinterpret_cast<const sockaddr *>(&address), sizeof(address)), 0);
	}

	void TearDown() override
	{
		if (daemon >= 0) {
			close(daemon);
		}
	}

	sockaddr_un socketAddress(const QString &name) const
	{
		sockaddr_un address {};
		address.sun_family = AF_UNIX;
		const auto path = directory.filePath(name).toUtf8();
		EXPECT_LT(size_t(path.size()), sizeof(address.sun_path));
		std::snprintf(address.sun_path, sizeof(address.sun_path), "%s", path.constData());
		return address;
	}

	void queueReply(const QByteArray &payload) const
	{
		const auto peer = socketAddress(QStringLiteral("client"));
		ASSERT_EQ(sendto(daemon, payload.constData(), size_t(payload.size()), 0,
				  reinterpret_cast<const sockaddr *>(&peer), sizeof(peer)),
			payload.size());
	}
};

TEST_F(WiFiTransport, ReadsQueuedEventsAndStopsAtAnEmptySocket)
{
	WpaSupplicantCommunicator client(directory.filePath(QStringLiteral("client")),
		directory.filePath(QStringLiteral("daemon")));
	ASSERT_GE(client.fileDescriptor(), 0);
	ASSERT_NO_FATAL_FAILURE(queueReply("<3>CTRL-EVENT-SCAN-RESULTS"));
	ASSERT_NO_FATAL_FAILURE(queueReply("<3>CTRL-EVENT-DISCONNECTED"));
	QString message;
	const auto scanResults = QStringLiteral("<3>CTRL-EVENT-SCAN-RESULTS");
	const auto disconnected = QStringLiteral("<3>CTRL-EVENT-DISCONNECTED");
	ASSERT_TRUE(client.receive(message));
	EXPECT_EQ(message, scanResults);
	ASSERT_TRUE(client.receive(message));
	EXPECT_EQ(message, disconnected);
	EXPECT_FALSE(client.receive(message));
}

TEST_F(WiFiTransport, RequestIgnoresAnUnsolicitedEventBeforeItsReply)
{
	WpaSupplicantCommunicator client(directory.filePath(QStringLiteral("client")),
		directory.filePath(QStringLiteral("daemon")));
	ASSERT_GE(client.fileDescriptor(), 0);
	ASSERT_NO_FATAL_FAILURE(queueReply("<3>CTRL-EVENT-SCAN-RESULTS"));
	ASSERT_NO_FATAL_FAILURE(queueReply("wpa_state=COMPLETED\n"));
	QString reply;
	const auto status = QStringLiteral("STATUS");
	ASSERT_EQ(client.request(status, reply), 0);
	const auto completed = QStringLiteral("wpa_state=COMPLETED\n");
	EXPECT_EQ(reply, completed);
	char command[32];
	const auto length = recv(daemon, command, sizeof(command), 0);
	ASSERT_GT(length, 0);
	EXPECT_EQ(QByteArray(command, int(length)), QByteArray("STATUS"));
}

TEST(WiFiWorker, QueuedControlRequestsAfterDisposeFailWithoutASocket)
{
	TrikWiFiWorker worker({}, {});
	QSignalSpy errors(&worker, &TrikWiFiWorker::error);
	ASSERT_TRUE(QMetaObject::invokeMethod(&worker, &TrikWiFiWorker::dispose, Qt::QueuedConnection));
	ASSERT_TRUE(QMetaObject::invokeMethod(&worker, &TrikWiFiWorker::statusRequest, Qt::QueuedConnection));
	ASSERT_TRUE(QMetaObject::invokeMethod(&worker, &TrikWiFiWorker::scanRequest, Qt::QueuedConnection));
	QCoreApplication::sendPostedEvents(&worker, QEvent::MetaCall);
	ASSERT_EQ(errors.size(), 2);
	const auto statusError = QStringLiteral("statusRequest");
	const auto scanError = QStringLiteral("scanRequest");
	EXPECT_EQ(errors.at(0).at(0).toString(), statusError);
	EXPECT_EQ(errors.at(1).at(0).toString(), scanError);
}

TEST(WiFiWorker, ConnectWithoutMonitorReportsServiceFailureWithoutStartingAnAttempt)
{
	TrikWiFiWorker worker({}, {});
	QSignalSpy errors(&worker, &TrikWiFiWorker::error);
	QSignalSpy started(&worker, &TrikWiFiWorker::connectionStarted);
	worker.connect(QStringLiteral("Test Wi-Fi"));
	ASSERT_EQ(errors.size(), 1);
	const auto monitorError = QStringLiteral("wpaSupplicantMonitor");
	EXPECT_EQ(errors.first().first().toString(), monitorError);
	EXPECT_TRUE(started.isEmpty());
}

}
