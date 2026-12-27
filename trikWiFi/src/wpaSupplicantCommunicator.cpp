/* Copyright 2013 Roman Kurbatov, Yurii Litvinov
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

#include "wpaSupplicantCommunicator.h"

#include <cstdio>
#include <cstring>
#include <cerrno>
#include <poll.h>
#include <unistd.h>

#include <sys/socket.h>
#include <sys/un.h>

#include <QtCore/QDeadlineTimer>
#include <QtCore/QString>

#include "QsLog.h"

using namespace trikWiFi;

WpaSupplicantCommunicator::WpaSupplicantCommunicator(const QString &interfaceFile, const QString &daemonFile,
	QObject *parent)
	: QObject(parent)
	, mLocal(new sockaddr_un())
	, mDest(new sockaddr_un())
{
	mSocket = socket(PF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);

	if (mSocket < 0) {
		QLOG_ERROR() << __PRETTY_FUNCTION__ << "Cannot create a socket:" << strerror(errno);
		return;
	}

	mLocal->sun_family = AF_UNIX;
	snprintf(mLocal->sun_path, sizeof(mLocal->sun_path), "%s", interfaceFile.toStdString().c_str());
	unlink(mLocal->sun_path);
	if (bind(mSocket, static_cast<sockaddr *>(static_cast<void *>(mLocal.data())), sizeof(*(mLocal.data()))) != 0) {
		QLOG_ERROR() << __PRETTY_FUNCTION__ << "Cannot bind a name to a socket:" << strerror(errno);
		close(mSocket);
		mSocket = -1;
		return;
	}

	mDest->sun_family = AF_UNIX;
	snprintf(mDest->sun_path, sizeof(mDest->sun_path), "%s", daemonFile.toStdString().c_str());
	if (::connect(mSocket, static_cast<sockaddr *>(static_cast<void *>(mDest.data())), sizeof(*(mDest.data())))
		!= 0) {
		QLOG_ERROR() << __PRETTY_FUNCTION__ << "Cannot connect a socket:" << strerror(errno);
		unlink(mLocal->sun_path);
		close(mSocket);
		mSocket = -1;
		return;
	}
}

WpaSupplicantCommunicator::~WpaSupplicantCommunicator()
{
	if (mSocket >= 0) {
		if (close(mSocket) != 0) {
			QLOG_ERROR() << "Cannot close socket:" << strerror(errno);
		}

		if (unlink(mLocal->sun_path) != 0) {
			QLOG_ERROR() << "Cannot unlink:" << strerror(errno);
		}
	}
}

int WpaSupplicantCommunicator::fileDescriptor() const
{
	return mSocket;
}

int WpaSupplicantCommunicator::attach() const
{
	QString reply;
	return request(QStringLiteral("ATTACH"), reply) == 0 && reply == successReply ? 0 : -1;
}

void WpaSupplicantCommunicator::detach() const
{
	sendCommand(QStringLiteral("DETACH"));
}

bool WpaSupplicantCommunicator::sendCommand(const QString &command) const
{
	if (mSocket < 0) {
		return false;
	}
	const auto bytes = command.toUtf8();
	if (send(mSocket, bytes.constData(), size_t(bytes.size()), 0) < 0) {
		QLOG_ERROR() << "Cannot send to wpa_supplicant:" << strerror(errno);
		return false;
	}
	return true;
}

int WpaSupplicantCommunicator::request(const QString &command, QString &reply) const
{
	reply.clear();
	if (!sendCommand(command)) {
		return -1;
	}
	constexpr auto replyTimeoutMs = 10000;
	const auto deadline = QDeadlineTimer(replyTimeoutMs, Qt::PreciseTimer);
	pollfd descriptor {mSocket, POLLIN, 0};
	while (!deadline.hasExpired()) {
		const auto ready = poll(&descriptor, 1, int(deadline.remainingTime()));
		if (ready < 0 && errno == EINTR) {
			continue;
		}
		if (ready <= 0 || !(descriptor.revents & POLLIN) || !receive(reply)) {
			break;
		}
		if (!reply.startsWith('<') && !reply.startsWith(QLatin1String("IFNAME="))) {
			return 0;
		}
	}
	reply.clear();
	QLOG_ERROR() << "No reply from wpa_supplicant for" << command.section(' ', 0, 0);
	return -1;
}

bool WpaSupplicantCommunicator::receive(QString &message) const
{
	constexpr auto bufferSize = 4096; // Reply buffer in the supplicant control interface.
	char buffer[bufferSize];
	const auto length = recv(mSocket, buffer, sizeof(buffer), MSG_TRUNC);
	if (length < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
		QLOG_ERROR() << "Cannot receive from wpa_supplicant:" << strerror(errno);
	}
	if (length < 0 || length > bufferSize) {
		return false;
	}
	message = QString::fromUtf8(buffer, int(length));
	return true;
}
