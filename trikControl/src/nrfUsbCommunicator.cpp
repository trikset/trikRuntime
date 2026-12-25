/* Copyright 2026 CyberTech Labs Ltd.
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

#include "nrfUsbCommunicator.h"

#include <limits> // Qt 5.15.2's QtEndian uses std::numeric_limits without including <limits>.
#include <QtCore/QtEndian>

#include <bitset>

#include <trikHal/usbDeviceInterface.h>
#include <QsLog.h>

using namespace trikControl;

namespace {

bool decodeSchema(const QByteArray &schema, nrfUsbProtocol::PortFormats &formats)
{
	using namespace nrfUsbProtocol;
	const auto *bytes = reinterpret_cast<const uint8_t *>(schema.constData());
	const auto size = static_cast<std::size_t>(schema.size());
	if (size < kPortSchemaHeaderSize) {
		QLOG_ERROR() << "NrfUsbCommunicator: truncated USB port schema header, bytes:" << size;
		return false;
	}
	if (bytes[0] != kPortSchemaVersion) {
		QLOG_ERROR() << "NrfUsbCommunicator: unsupported USB port schema version:" << int(bytes[0]);
		return false;
	}
	const auto count = bytes[1];
	if (!count || count > (size - kPortSchemaHeaderSize) / kPortSchemaEntrySize) {
		QLOG_ERROR() << "NrfUsbCommunicator: invalid USB port schema count:" << int(count) << "bytes:" << size;
		return false;
	}
	formats.fill({});
	for (std::size_t i = 0; i < count; ++i) {
		const auto *entry = bytes + kPortSchemaHeaderSize + i * kPortSchemaEntrySize;
		const auto id = entry[0];
		const auto kind = entry[1];
		const auto encoding = entry[2];
		if (id >= formats.size() || formats[id].encoding) {
			QLOG_ERROR() << "NrfUsbCommunicator: out-of-range or duplicate USB schema port:" << int(id);
			return false;
		}
		if (!kind || (encoding != kPortI16 && encoding != kPortI32)) {
			QLOG_ERROR() << "NrfUsbCommunicator: unsupported USB schema port" << int(id)
				     << "kind:" << int(kind) << "encoding:" << int(encoding);
			return false;
		}
		formats[id] = {kind, encoding};
	}
	return true;
}

/// Returns an error description, or nullptr on success. Each port may appear only once.
const char *decodeTelemetry(const uint8_t *payload, std::size_t size, const nrfUsbProtocol::PortFormats &formats,
	TelemetrySnapshot &snapshot)
{
	using namespace nrfUsbProtocol;
	if (size < kTelemetryPrefixSize) {
		return "truncated telemetry prefix";
	}
	if (payload[0] != kTelemetryType) {
		return "unexpected telemetry marker";
	}
	snapshot.timestampUs = qFromLittleEndian<uint64_t>(payload + kTelemetryTimestampOffset);
	snapshot.sequence = qFromLittleEndian<uint32_t>(payload + kTelemetrySequenceOffset);
	std::bitset<kTelemetryPortCount> seen;
	std::size_t offset = kTelemetryPrefixSize;
	while (offset < size) {
		constexpr std::size_t tlvHeaderSize = 2;
		if (size - offset < tlvHeaderSize) {
			return "truncated port record header";
		}
		const auto id = payload[offset];
		const std::size_t length = payload[offset + 1];
		offset += tlvHeaderSize;
		if (!length || length > size - offset) {
			return "invalid port record length";
		}
		if (id >= formats.size() || !formats[id].encoding) {
			return "unregistered telemetry port";
		}
		if (seen.test(id)) {
			return "duplicate telemetry port";
		}
		seen.set(id);
		const auto *record = payload + offset;
		offset += length;
		switch (formats[id].encoding) {
		case kPortI16:
			if (length != sizeof(int16_t)) {
				return "incorrect i16 port record length";
			}
			snapshot.values[id] = qFromLittleEndian<int16_t>(record);
			break;
		case kPortI32:
			if (length != sizeof(int32_t)) {
				return "incorrect i32 port record length";
			}
			snapshot.values[id] = qFromLittleEndian<int32_t>(record);
			break;
		default:
			return "unsupported telemetry port encoding";
		}
	}
	return seen.any() ? nullptr : "telemetry frame contains no port records";
}

} // namespace

NrfUsbCommunicator::NrfUsbCommunicator(std::unique_ptr<trikHal::UsbDeviceInterface> usb, uint32_t telemetryPeriodUs)
	: mUsb(std::move(usb))
	, mTelemetryPeriodUs(telemetryPeriodUs)
	, mState(QStringLiteral("NrfUsbCommunicator"))
{
}

NrfUsbCommunicator::~NrfUsbCommunicator()
{
	disconnect();
}

bool NrfUsbCommunicator::connect()
{
	if (mSchemaReady.load(std::memory_order_acquire)) {
		return true;
	}
	mUsb->setDataCallback(&NrfUsbCommunicator::onUsbData, this);
	if (!mUsb->connect()) {
		QLOG_ERROR() << "NrfUsbCommunicator: USB connect failed";
		mState.fail();
		return false;
	}
	QByteArray schema(static_cast<int>(nrfUsbProtocol::kPortSchemaMaxSize), '\0');
	constexpr int schemaTimeoutMs = 1000;
	const auto schemaRead = mUsb->controlRead(nrfUsbProtocol::kUsbRawReqGetPortSchema, schema, schemaTimeoutMs);
	if (!schemaRead) {
		QLOG_ERROR() << "NrfUsbCommunicator: USB port schema control request failed";
	}
	if (!schemaRead || !decodeSchema(schema, mPortFormats)) {
		mUsb->disconnect();
		mUsb->setDataCallback(nullptr, nullptr);
		mState.fail();
		return false;
	}
	mSchemaReady.store(true, std::memory_order_release);

	{
		QByteArray ctrlData(static_cast<int>(nrfUsbProtocol::kTelemetryControlDataSize), '\0');
		ctrlData[0] = static_cast<char>(mTelemetryPeriodUs & 0xFF);
		ctrlData[1] = static_cast<char>((mTelemetryPeriodUs >> 8) & 0xFF);
		ctrlData[2] = static_cast<char>((mTelemetryPeriodUs >> 16) & 0xFF);
		ctrlData[3] = static_cast<char>((mTelemetryPeriodUs >> 24) & 0xFF);
		ctrlData[4] = static_cast<char>(1);
		if (!mUsb->controlWrite(nrfUsbProtocol::kUsbRawReqSetTelemetry, ctrlData)) {
			QLOG_ERROR() << "NrfUsbCommunicator: failed to set telemetry period via control endpoint";
			disconnect();
			mState.fail();
			return false;
		}
	}

	mState.ready();
	QLOG_INFO() << "NrfUsbCommunicator: connected, telemetry period" << mTelemetryPeriodUs << "us";
	return true;
}

void NrfUsbCommunicator::disconnect()
{
	mUsb->disconnect();
	mUsb->setDataCallback(nullptr, nullptr);
	mSchemaReady.store(false, std::memory_order_release);
	mState.off();
}

int NrfUsbCommunicator::send(const QByteArray &data)
{
	return sendFramed(data, nrfUsbProtocol::kReqIdFireAndForget);
}

int NrfUsbCommunicator::sendBatch(const QByteArray &payload)
{
	return sendFramed(payload, nrfUsbProtocol::kReqIdBatch);
}

int NrfUsbCommunicator::sendFramed(const QByteArray &data, uint8_t reqId)
{
	if (!mState.isReady()) {
		return 0;
	}
	QByteArray frame(static_cast<int>(nrfUsbProtocol::kHeaderSize) + data.size(), '\0');
	auto *hdr = reinterpret_cast<nrfUsbProtocol::CommHeader *>(frame.data());
	hdr->type = nrfUsbProtocol::kTypePeriphery;
	hdr->reqId = reqId;
	hdr->len = static_cast<uint16_t>(data.size());
	frame.replace(static_cast<int>(nrfUsbProtocol::kHeaderSize), data.size(), data);
	// All outgoing commands go through the bulk OUT endpoint, both regular
	// and batch ones.
	bool ok = mUsb->sendBulk(frame);
	return ok ? data.size() : 0;
}

int NrfUsbCommunicator::read(const QByteArray &data)
{
	if (!mState.isReady()) {
		return 0;
	}

	if (data.size() >= 2) {
		const auto portIdx =
			static_cast<uint16_t>(static_cast<uint8_t>(data[0]) | (static_cast<uint8_t>(data[1]) << 8));
		const auto snap = latest();
		if (snap && portIdx < static_cast<uint16_t>(snap->values.size())) {
			return snap->values[portIdx];
		}
	}

	return 0;
}

NrfUsbCommunicator::Status NrfUsbCommunicator::status() const
{
	return mState.status();
}

SnapshotPtr NrfUsbCommunicator::latest() const
{
	return std::atomic_load(&mLatestSnapshot);
}

void NrfUsbCommunicator::onUsbData(const QByteArray &data, void *userData)
{
	auto *self = static_cast<NrfUsbCommunicator *>(userData);
	self->handleData(data);
}

void NrfUsbCommunicator::handleData(const QByteArray &data)
{
	using namespace nrfUsbProtocol;
	const auto size = static_cast<std::size_t>(data.size());
	if (!mSchemaReady.load(std::memory_order_acquire)) {
		return;
	}
	if (size < kHeaderSize) {
		logDroppedTelemetry("truncated USB frame header");
		return;
	}
	const auto *bytes = reinterpret_cast<const uint8_t *>(data.constData());
	const auto payloadSize = qFromLittleEndian<uint16_t>(bytes + offsetof(CommHeader, len));
	if (payloadSize != size - kHeaderSize) {
		logDroppedTelemetry("USB payload length does not match frame size");
		return;
	}
	if (bytes[offsetof(CommHeader, type)] != kTypePeriphery
		|| bytes[offsetof(CommHeader, reqId)] != kReqIdTelemetry) {
		logDroppedTelemetry("unexpected USB frame type or request ID");
		return;
	}
	TelemetrySnapshot snapshot;
	if (const auto *error = decodeTelemetry(bytes + kHeaderSize, payloadSize, mPortFormats, snapshot)) {
		logDroppedTelemetry(error);
		return;
	}
	publishSnapshot(snapshot);
}

void NrfUsbCommunicator::logDroppedTelemetry(const char *reason)
{
	constexpr qint64 warningIntervalMs = 1000;
	if (!mTelemetryWarningTimer.isValid() || mTelemetryWarningTimer.hasExpired(warningIntervalMs)) {
		mTelemetryWarningTimer.start();
		QLOG_WARN() << "NrfUsbCommunicator: dropped telemetry frame:" << reason;
	}
}

void NrfUsbCommunicator::publishSnapshot(TelemetrySnapshot snapshot)
{
	snapshot.generation = std::atomic_load(&mLatestSnapshot)->generation + 1;
	std::atomic_store(&mLatestSnapshot, std::make_shared<const TelemetrySnapshot>(snapshot));
}
