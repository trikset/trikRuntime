/* Copyright 2015 Yurii Litvinov, CyberTech Labs Ltd.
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

#include "trikWiFiWorker.h"

#include <QtCore/QStringList>
#include <QtCore/QRegularExpression>
#include <QtCore/QProcess>

#include <QsLog.h>

#include "wpaSupplicantCommunicator.h"

using namespace trikWiFi;

namespace {
/// Reads the network ID from a WRONG_KEY retry event; the reason must be outside the quoted SSID.
int wrongKeyNetworkId(const QString &message)
{
	const auto pattern = QRegularExpression(QStringLiteral(
		R"(^<\d+>CTRL-EVENT-SSID-TEMP-DISABLED id=(\d+) ssid=".*" auth_failures=\d+ duration=\d+ reason=WRONG_KEY\s*$)"));
	const auto match = pattern.match(message);
	bool valid = false;
	const auto id = match.captured(1).toInt(&valid);
	return valid ? id : -1;
}
}

TrikWiFiWorker::TrikWiFiWorker(QString interfaceFilePrefix, QString daemonFile)
	: mInterfaceFile(std::move(interfaceFilePrefix))
	, mDaemonFile(std::move(daemonFile))
{
	qRegisterMetaType<DisconnectReason>("DisconnectReason");
}

TrikWiFiWorker::~TrikWiFiWorker()
{
	dispose();
}

void TrikWiFiWorker::reinit()
{
	QLOG_INFO() << "Reinitializing WiFi";

	// Release the old socket paths before binding new communicators to them.
	dispose();
	mControlInterface.reset(new WpaSupplicantCommunicator(mInterfaceFile + "ctrl", mDaemonFile));
	mMonitorInterface.reset(new WpaSupplicantCommunicator(mInterfaceFile + "mon", mDaemonFile));

	mNetworkConfiguration.clear();

	mStatus.reset();
	mScanResult.reset();

	if (mMonitorInterface->attach() == 0) {
		const auto monitorFileDesc = mMonitorInterface->fileDescriptor();
		mMonitorFileSocketNotifier.reset(new QSocketNotifier(monitorFileDesc, QSocketNotifier::Read));
		QObject::connect(mMonitorFileSocketNotifier.data(), &QSocketNotifier::activated, this,
			&TrikWiFiWorker::receiveMessages);
	} else {
		QLOG_ERROR() << "Cannot subscribe to wpa_supplicant events";
		Q_EMIT error(QStringLiteral("wpaSupplicantMonitor"));
	}

	listKnownNetworks();
	statusRequest();

	QLOG_INFO() << "WiFi initialized";
}

void TrikWiFiWorker::dispose()
{
	mMonitorFileSocketNotifier.reset();
	if (!mMonitorInterface.isNull()) {
		mMonitorInterface->detach();
	}

	mControlInterface.reset();
	mMonitorInterface.reset();
}

int TrikWiFiWorker::request(const QString &command, QString &reply) const
{
	return mControlInterface ? mControlInterface->request(command, reply) : -1;
}

void TrikWiFiWorker::connect(const QString &ssid)
{
	if (!mMonitorFileSocketNotifier) {
		Q_EMIT error(QStringLiteral("wpaSupplicantMonitor"));
		return;
	}
	mPlannedDisconnect = true;

	// At first checking if we have this network in configuration.
	int networkId = findNetworkId(ssid);

	// If not, adding it, assuming that it is open wifi network.
	if (networkId == -1) {
		networkId = addOpenNetwork(ssid);
	}

	if (networkId == -1) {
		// wpa_supplicant failed for some reason.
		Q_EMIT error("connect");
		return;
	}

	QString reply;
	auto result = request(QStringLiteral("DISCONNECT"), reply);
	if (result < 0 || reply != WpaSupplicantCommunicator::successReply) {
		Q_EMIT error("connect");
		return;
	}

	result = request("SELECT_NETWORK " + QString::number(networkId), reply);
	if (result < 0 || reply != WpaSupplicantCommunicator::successReply) {
		Q_EMIT error("connect");
		return;
	}
	Q_EMIT connectionStarted(ssid);
}

void TrikWiFiWorker::disconnect()
{
	mPlannedDisconnect = true;

	QString reply;
	const auto result = request(QStringLiteral("DISCONNECT"), reply);
	if (result != 0 || reply != WpaSupplicantCommunicator::successReply) {
		Q_EMIT error("disconnect");
	}
}

void TrikWiFiWorker::scanRequest()
{
	QString reply;

	mIgnoreScanResults = false;
	const auto result = request(QStringLiteral("SCAN"), reply);
	if (result != 0 || reply != WpaSupplicantCommunicator::successReply) {
		Q_EMIT error("scanRequest");
	}
}

void TrikWiFiWorker::statusRequest()
{
	const QString command = "STATUS";
	QString reply;

	const auto result = request(command, reply);
	const auto parsedReply = parseReply(reply);
	if (result < 0 || !parsedReply.contains(QStringLiteral("wpa_state"))) {
		Q_EMIT error("statusRequest");
		return;
	}

	mStatus->connected = parsedReply.value(QStringLiteral("wpa_state")) == QLatin1String("COMPLETED");
	if (mStatus->connected) {
		mStatus->ipAddress = parsedReply["ip_address"];
		mStatus->ssid = parsedReply["ssid"];
	} else {
		mStatus->ipAddress = "";
		mStatus->ssid = "";
	}

	mStatus.sync();
	Q_EMIT statusReady();
}

Status TrikWiFiWorker::statusResult()
{
	return mStatus.get();
}

void TrikWiFiWorker::processScanResults()
{
	int index = 0;

	mIgnoreScanResults = true;

	Q_FOREVER
	{
		const QString command = "BSS " + QString::number(index++);
		QString reply;

		if (request(command, reply) < 0) {
			break;
		}

		const QHash<QString, QString> parsedReply = parseReply(reply);

		if (parsedReply.isEmpty()) {
			break;
		}

		ScanResult currentResult;

		if (parsedReply.contains("ssid")) {
			currentResult.ssid = parsedReply["ssid"];
		}

		if (parsedReply.contains("flags")) {
			if (parsedReply["flags"].contains("[WPA")) {
				currentResult.security = Security::wpa;
			} else if (parsedReply["flags"].contains("[WEP")) {
				currentResult.security = Security::wep;
			} else {
				currentResult.security = Security::none;
			}
		} else {
			currentResult.security = Security::none;
		}

		currentResult.known = findNetworkId(currentResult.ssid) != -1;

		mScanResult->append(currentResult);
	}

	mScanResult.sync();
	mScanResult->clear();

	Q_EMIT scanFinished();
}

QList<ScanResult> TrikWiFiWorker::scanResult()
{
	return mScanResult.get();
}

void TrikWiFiWorker::listKnownNetworks()
{
	QString reply;
	const auto result = request(QStringLiteral("LIST_NETWORKS"), reply);
	if (result < 0 || reply.isEmpty() || reply.startsWith("FAIL")) {
		Q_EMIT error("listNetworksRequest");
		return;
	}

	mNetworkConfiguration.clear();

	const QStringList lines = reply.split('\n');
	for (const QString &line : lines) {
		const QStringList values = line.split('\t');
		if (values.size() != 4) {
			continue;
		}

		NetworkConfiguration currentNetwork;
		bool ok = false;
		currentNetwork.id = values[0].toInt(&ok);
		if (!ok) {
			currentNetwork.id = -1;
		}

		currentNetwork.ssid = values[1];
		mNetworkConfiguration.insert(currentNetwork.ssid, currentNetwork);
	}
}

void TrikWiFiWorker::processMessage(const QString &message)
{
	const auto event = message.mid(message.indexOf('>') + 1).section(' ', 0, 0).trimmed();
	if (event == QLatin1String("CTRL-EVENT-SSID-TEMP-DISABLED")) {
		const auto id = wrongKeyNetworkId(message);
		if (id >= 0) {
			for (auto it = mNetworkConfiguration.cbegin(); it != mNetworkConfiguration.cend(); ++it) {
				if (it.value().id == id) {
					Q_EMIT wrongKeyReported(it.key());
					break;
				}
			}
		}
	} else if (event == QLatin1String("CTRL-EVENT-TERMINATING")) {
		dispose();
		mStatus.reset();
		Q_EMIT error(QStringLiteral("wpaSupplicantMonitor"));
	} else if (event == QLatin1String("CTRL-EVENT-SCAN-RESULTS") && !mIgnoreScanResults) {
		processScanResults();
	} else if (event == QLatin1String("CTRL-EVENT-CONNECTED")) {
		// Refresh connection status.
		statusRequest();
		mPlannedDisconnect = false;
		// hotfix: here we trying to get new ip for new connection
		QProcess dhcpProcess;
		dhcpProcess.start("udhcpc", {"-i", "wlan0"});
		dhcpProcess.waitForFinished(3000);
		statusRequest();
		Q_EMIT connected();
	} else if (event == QLatin1String("CTRL-EVENT-DISCONNECTED")) {
		mStatus.reset();
		Q_EMIT disconnected(mPlannedDisconnect ? DisconnectReason::planned : DisconnectReason::unplanned);
	}
}

void TrikWiFiWorker::receiveMessages()
{
	QString message;
	while (mMonitorInterface && mMonitorInterface->receive(message)) {
		processMessage(message);
	}
}

QHash<QString, QString> TrikWiFiWorker::parseReply(const QString &reply)
{
	QHash<QString, QString> result;

	if (reply.isEmpty() || reply.startsWith("FAIL")) {
		return result;
	}

	const QStringList lines = reply.split('\n');

	for (const QString &line : lines) {
		const int valuePos = line.indexOf('=') + 1;
		if (valuePos < 1) {
			continue;
		}

		const QString key = line.left(valuePos - 1);
		const QString value = line.mid(valuePos);

		result.insert(key, value);
	}

	return result;
}

int TrikWiFiWorker::addOpenNetwork(const QString &ssid)
{
	QString reply;

	if (request(QStringLiteral("ADD_NETWORK"), reply) < 0 || reply.startsWith(QLatin1String("FAIL"))) {
		return -1;
	}

	bool ok = false;
	const int id = reply.toInt(&ok);
	if (ok) {
		if (request(QStringLiteral("SET_NETWORK %1 ssid \"%2\"").arg(id).arg(ssid), reply) < 0
			|| reply != WpaSupplicantCommunicator::successReply) {
			return -1;
		}

		if (request(QStringLiteral("SET_NETWORK %1 key_mgmt NONE").arg(id), reply) < 0
			|| reply != WpaSupplicantCommunicator::successReply) {
			return -1;
		}

		// Enable all networks before saving config, to avoid accidentally turning off known networks.
		if (request(QStringLiteral("ENABLE_NETWORK all"), reply) < 0
			|| reply != WpaSupplicantCommunicator::successReply) {
			return -1;
		}

		if (request(QStringLiteral("SAVE_CONFIG"), reply) < 0
			|| reply != WpaSupplicantCommunicator::successReply) {
			return -1;
		}

		mNetworkConfiguration.insert(ssid, {id, ssid});

		return id;
	} else {
		return -1;
	}
}

int TrikWiFiWorker::findNetworkId(const QString &ssid) const
{
	return mNetworkConfiguration.value(ssid, {-1, ""}).id;
}
