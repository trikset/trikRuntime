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

#pragma once

#include <QtCore/QObject>
#include <QtCore/QScopedPointer>
#include <QtCore/QString>

#include <trikWiFi/trikWifiDeclSpec.h>

struct sockaddr_un;

namespace trikWiFi {

/// Allows communication with wpa_supplicant daemon.
class TRIKWIFI_EXPORT WpaSupplicantCommunicator : public QObject
{
	Q_OBJECT

	static constexpr char successReplyText[] = "OK\n";

public:
	/// Exact acknowledgement returned by wpa_supplicant after accepting a command.
	static constexpr QLatin1String successReply {successReplyText, sizeof(successReplyText) - 1};

	/// Constructor.
	/// @param interfaceFile - file that is used by this library to communicate with wpa_supplicant.
	/// @param daemonFile - file that wpa_supplicant uses to communicate with clients, something like
	///        /run/wpa_supplicant/wlan0.
	/// @param parent - parent QObject.
	WpaSupplicantCommunicator(const QString &interfaceFile, const QString &daemonFile, QObject *parent = nullptr);

	/// Destructor.
	~WpaSupplicantCommunicator() override;

	/// Handle of a file
	int fileDescriptor() const;

	/// Attach communicator to wpa_supplicant to be able to receive network events.
	int attach() const;

	/// Detach communicator from wpa_supplicant.
	void detach() const;

	/// Send a request to wpa_supplicant.
	/// @param command - command to wpa_supplicant. List of available commands is here:
	///        http://hostap.epitest.fi/wpa_supplicant/devel/ctrl_iface_page.html
	/// @param reply - reply from wpa_supplicant.
	int request(const QString &command, QString &reply) const;

	/// Reads one datagram without blocking; false means the queue is empty or a read failed.
	bool receive(QString &message) const;

private:
	bool sendCommand(const QString &command) const;
	int mSocket;
	QScopedPointer<sockaddr_un> mLocal;
	QScopedPointer<sockaddr_un> mDest;
};

}
