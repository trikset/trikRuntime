/* Copyright 2014 - 2021 CyberTech Labs Ltd.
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

#include "mailbox.h"
#include "mailboxServer.h"

#include <QtCore/QEventLoop>

#include <trikKernel/configurer.h>
#include <trikKernel/exceptions/malformedConfigException.h>
#include <trikKernel/threadDispatch.h>

using namespace trikNetwork;

using trikKernel::ensureOnThread;

Mailbox::Mailbox(int port)
{
	init(port);
}

Mailbox::Mailbox(const trikKernel::Configurer &configurer)
{
	bool ok = false;
	const int port = configurer.attributeByDevice("mailbox", "port").toInt(&ok);
	if (!ok) {
		throw trikKernel::MalformedConfigException("Incorrect mailbox port");
	}

	init(port);
}

Mailbox::~Mailbox()
{
	if (mWorkerThread.isRunning()) {
		mWorkerThread.quit();
		mWorkerThread.wait();
	}
}

// NOLINTNEXTLINE(google-default-arguments)
void Mailbox::joinNetwork(const QString &ip, int port, int hullNumber)
{
	ensureOnThread(mWorker.data(), [=]() { mWorker->joinNetwork(ip, port, hullNumber); });
}

bool Mailbox::isConnected() const
{
	return ensureOnThread(mWorker.data(), [this]() { return mWorker->isConnected(); });
}

void Mailbox::setHullNumber(int hullNumber)
{
	if (isEnabled()) {
		ensureOnThread(mWorker.data(), [this, hullNumber]() { mWorker->setHullNumber(hullNumber); });
	}
}

void Mailbox::reset()
{
	stopWaiting();
	clearQueue();
	Q_EMIT resetCompleted();
}

int Mailbox::myHullNumber() const
{
	return ensureOnThread(mWorker.data(), [this]() { return mWorker->hullNumber(); });
}

bool Mailbox::hasServer() const
{
	return ensureOnThread(mWorker.data(), [this]() { return mWorker->hasServer(); });
}

void Mailbox::renewIp()
{
	ensureOnThread(mWorker.data(), [this]() { mWorker->renewIp(); });
}

QString Mailbox::serverIp() const
{
	return ensureOnThread(mWorker.data(), [this]() { return mWorker->serverIp(); }).toString();
}

QString Mailbox::myIp() const
{
	return ensureOnThread(mWorker.data(), [this]() { return mWorker->myIp(); }).toString();
}

void Mailbox::clearQueue()
{
	while (!receive(false).isNull()) {
		/// If no messages in queue, receive returns just QString()
	}
}

void Mailbox::stopWaiting()
{
	Q_EMIT stopWaitingSignal();
}

bool Mailbox::isEnabled()
{
	return ensureOnThread(mWorker.data(), [this]() { return !mWorker.isNull(); });
}

void Mailbox::connect(const QString &ip, int port)
{
	ensureOnThread(mWorker.data(), [=]() { mWorker->connectTo(ip, port); });
}

void Mailbox::connect(const QString &ip)
{
	ensureOnThread(mWorker.data(), [=]() { mWorker->connectTo(ip); });
}

void Mailbox::send(int hullNumber, const QString &message)
{
	ensureOnThread(mWorker.data(), [=]() { mWorker->send(hullNumber, message); });
}

void Mailbox::send(const QString &message)
{
	ensureOnThread(mWorker.data(), [=]() { mWorker->send(message); });
}

bool Mailbox::hasMessages()
{
	return ensureOnThread(mWorker.data(), [this]() { return mWorker->hasMessages(); });
}

// NOLINTNEXTLINE(google-default-arguments)
QString Mailbox::receive(bool wait)
{
	QString result;

	if (wait && !hasMessages()) {
		QEventLoop loop;
		QObject::connect(this, &Mailbox::stopWaitingSignal, &loop, &QEventLoop::quit, Qt::QueuedConnection);
		loop.exec();
	}

	if (hasMessages()) {
		result = ensureOnThread(mWorker.data(), [this]() { return mWorker->receive(); });
	}

	return result;
}

void Mailbox::init(int port)
{
	mWorker.reset(new MailboxServer(port));
	mWorker->moveToThread(&mWorkerThread);
	QObject::connect(mWorker.data(), &MailboxServer::newMessage, this, &Mailbox::newMessage);
	QObject::connect(mWorker.data(), &MailboxServer::newMessage, this, &Mailbox::stopWaitingSignal);
	QObject::connect(mWorker.data(), &MailboxServer::connected, this, &Mailbox::updateConnectionStatus);
	QObject::connect(mWorker.data(), &MailboxServer::disconnected, this, &Mailbox::updateConnectionStatus);

	QLOG_INFO() << "Starting Mailbox worker thread" << &mWorkerThread;

	mWorkerThread.setObjectName(mWorker->metaObject()->className());
	mWorkerThread.start();

	ensureOnThread(mWorker.data(), [this]() { mWorker->start(); });
}

void Mailbox::updateConnectionStatus()
{
	const int activeConnections = ensureOnThread(mWorker.data(), [this]() { return mWorker->activeConnections(); });
	Q_EMIT connectionStatusChanged(activeConnections > 0);
}
