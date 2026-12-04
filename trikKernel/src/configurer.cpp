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

#include "configurer.h"

#include <functional>

#include <QtCore/qglobal.h>
#include <QtXml/QDomElement>
#include "exceptions/malformedConfigException.h"
#include "fileUtils.h"

using QDomNamedNodeMapLengthType = int;
using namespace trikKernel;

Configurer::Configurer(const QString &systemConfigFileName, const QString &modelConfigFileName)
{
	const QDomElement systemConfig = trikKernel::FileUtils::readXmlFile(systemConfigFileName);
	const QDomElement modelConfig = trikKernel::FileUtils::readXmlFile(modelConfigFileName);

	auto parseSection = [&systemConfig](const QString &sectionName,
				    const std::function<void(const QDomElement &)> &action) {
		const QDomNodeList section = systemConfig.elementsByTagName(sectionName);
		if (section.size() != 1) {
			throw MalformedConfigException(
				"'" + sectionName + "' element shall appear exactly once in config");
		}

		action(section.at(0).toElement());
	};

	if (systemConfig.tagName() != "config") {
		throw MalformedConfigException("'config' tag shall be the root attribute of system config");
	}

	mVersion = systemConfig.attribute("version", "");

	parseSection("deviceClasses", [this](const QDomElement &element) { parseDeviceClasses(element); });
	parseSection("devicePorts", [this](const QDomElement &element) { parseDevicePorts(element); });
	parseSection("deviceTypes", [this](const QDomElement &element) { parseDeviceTypes(element); });
	parseSection("deviceGroups", [this](const QDomElement &element) { parseDeviceGroups(element); });

	parseSection("initScript", [this](const QDomElement &element) { parseInitScript(element); });

	parseAdditionalConfigurations(systemConfig);

	parseModelConfig(modelConfig);
}

QString Configurer::attributeByDevice(const QString &deviceClass, const QString &attributeName) const
{
	if (mAdditionalModelConfiguration.contains(deviceClass)
		&& mAdditionalModelConfiguration[deviceClass].attributes.contains(attributeName)) {
		return mAdditionalModelConfiguration[deviceClass].attributes[attributeName];
	}

	if (mAdditionalConfiguration.contains(deviceClass)
		&& mAdditionalConfiguration[deviceClass].attributes.contains(attributeName)) {
		return mAdditionalConfiguration[deviceClass].attributes[attributeName];
	}

	if (mDevices.contains(deviceClass) && mDevices[deviceClass].attributes.contains(attributeName)) {
		return mDevices[deviceClass].attributes[attributeName];
	}

	throw MalformedConfigException(
		QString("Unknown attribute '%1' of device '%2'").arg(attributeName, deviceClass));
}

QString Configurer::getDefaultOrException(QString *defaultValue, const QString &error) const
{
	if (defaultValue) {
		return *defaultValue;
	}
	throw MalformedConfigException(error);
}

QString Configurer::attribute(const QString &port, const QString &deviceType, const QString &attributeName,
	QString *defaultValue) const
{
	if (mDeviceTypes.contains(deviceType)) {
		if (mDeviceTypes[deviceType].attributes.contains(attributeName)) {
			return mDeviceTypes[deviceType].attributes[attributeName];
		}

		const QString deviceClass = mDeviceTypes[deviceType].deviceClass;
		if (mDevices.contains(deviceClass)) {
			const Device &device = mDevices[deviceClass];
			if (device.portSpecificAttributes.contains(port)) {
				if (device.portSpecificAttributes[port].contains(attributeName)) {
					return device.portSpecificAttributes[port][attributeName];
				}
			}

			if (device.attributes.contains(attributeName)) {
				return device.attributes[attributeName];
			}

			if (!device.portSpecificAttributes.contains(port)) {
				return getDefaultOrException(defaultValue,
					QString("Device type '%1' is not allowed on port %2.").arg(deviceType, port));
			}
		} else {
			return getDefaultOrException(defaultValue,
				QString("Device type '%1' has device class '%2' which is not listed in 'deviceClasses' "
			                "section.")
					.arg(deviceType, deviceClass));
		}
	}

	if (mDevices.contains(deviceType)) {
		const Device &device = mDevices[deviceType];
		if (device.portSpecificAttributes.contains(port)) {
			if (device.portSpecificAttributes[port].contains(attributeName)) {
				return device.portSpecificAttributes[port][attributeName];
			}
		}

		if (device.attributes.contains(attributeName)) {
			return device.attributes[attributeName];
		}
	}

	return getDefaultOrException(defaultValue,
		QString("Unknown attribute '%1' of device '%2' on port '%3'").arg(attributeName, deviceType, port));
}

QString Configurer::childAttributeByPort(const QString &port, const QString &childDeviceClass,
	const QString &attributeName, QString *defaultValue) const
{
	auto it = mModelConfiguration.find(port);

	if (it == mModelConfiguration.end()) {
		return getDefaultOrException(defaultValue, QString("Port '%1' is not configured").arg(port));
	}

	const auto &groupOwnerDeviceClassName = it->deviceType;

	if (!mGroupsDevices.contains(groupOwnerDeviceClassName)) {
		return getDefaultOrException(defaultValue,
			QString("Device class '%1' does not own a device group, so it has no child device '%2'")
				.arg(groupOwnerDeviceClassName, childDeviceClass));
	}

	for (const auto &childDeviceType : mGroupsDevices.value(groupOwnerDeviceClassName)) {
		const auto typeIt = mDeviceTypes.constFind(childDeviceType);
		const auto &childDeviceClassName =
			typeIt != mDeviceTypes.cend() ? typeIt->deviceClass : childDeviceType;
		if (childDeviceClassName == childDeviceClass) {
			return attribute(port, childDeviceType, attributeName, defaultValue);
		}
	}

	return getDefaultOrException(defaultValue, QString("Device class '%1' is not a child of device group '%2'")
							   .arg(childDeviceClass, groupOwnerDeviceClassName));
}

QString Configurer::attributeByPort(const QString &port, const QString &attributeName, QString *defaultValue) const
{
	if (!mModelConfiguration.contains(port)) {
		return getDefaultOrException(defaultValue, QString("Port '%1' is not configured").arg(port));
	}

	if (mModelConfiguration[port].attributes.contains(attributeName)) {
		return mModelConfiguration[port].attributes[attributeName];
	}

	const QString &deviceType = mModelConfiguration.value(port).deviceType;

	return attribute(port, deviceType, attributeName, defaultValue);
}

bool Configurer::isEnabled(const QString &deviceName) const
{
	if (mAdditionalModelConfiguration.contains(deviceName)) {
		return true;
	}

	if (mDevices.contains(deviceName) && !mDevices.value(deviceName).isOptional) {
		return true;
	}

	return false;
}

QStringList Configurer::ports() const
{
	return mModelConfiguration.keys();
}

QString Configurer::deviceType(const QString &port) const
{
	if (!mModelConfiguration.contains(port)) {
		throw MalformedConfigException(QString("Port '%1' is not configured").arg(port));
	}

	const QString &deviceType = mModelConfiguration.value(port).deviceType;

	return deviceType;
}

QString Configurer::deviceClass(const QString &port) const
{
	if (!mModelConfiguration.contains(port)) {
		throw MalformedConfigException(QString("Port '%1' is not configured").arg(port));
	}

	const QString &deviceType = mModelConfiguration.value(port).deviceType;
	if (mDeviceTypes.contains(deviceType)) {
		return mDeviceTypes.value(deviceType).deviceClass;
	}

	if (!mDevices.contains(deviceType)) {
		throw MalformedConfigException(
			QString("Port '%1' is configured to use unknown device class '%2'").arg(port, deviceType));
	}

	return deviceType;
}

QStringList Configurer::initScripts() const
{
	return mInitScripts;
}

void Configurer::configure(const QString &portName, const QString &deviceName)
{
	mModelConfiguration[portName] = {portName, deviceName, {}};
}

QString Configurer::version() const
{
	return mVersion;
}

void Configurer::parseDeviceClasses(const QDomElement &element)
{
	const QDomNodeList deviceClasses = element.childNodes();
	for (int i = 0; i < deviceClasses.size(); ++i) {
		const QDomElement deviceNode = deviceClasses.item(i).toElement();
		if (!deviceNode.isNull()) {
			Device device;
			device.name = deviceNode.tagName();
			device.isOptional = deviceNode.attribute("optional", "false") == "true";
			const QDomNamedNodeMap &attributes = deviceNode.attributes();
			for (QDomNamedNodeMapLengthType j = 0; j < attributes.length(); ++j) {
				const QDomAttr &attribute = attributes.item(j).toAttr();
				device.attributes.insert(attribute.name(), attribute.value());
			}

			mDevices.insert(device.name, device);
		}
	}
}

void Configurer::parseDevicePorts(const QDomElement &element)
{
	const QDomNodeList devicePorts = element.childNodes();
	for (int i = 0; i < devicePorts.size(); ++i) {
		const QDomElement devicePortNode = devicePorts.item(i).toElement();
		if (!devicePortNode.isNull()) {
			const QString deviceName = devicePortNode.tagName();
			if (!mDevices.contains(deviceName)) {
				throw MalformedConfigException("Device is not listed in 'DeviceClasses' section",
					devicePortNode);
			}

			const QString port = devicePortNode.attribute("port");
			if (port.isEmpty()) {
				throw MalformedConfigException("Port map shall have non-empty 'port' attribute",
					devicePortNode);
			}

			const QDomNamedNodeMap &attributes = devicePortNode.attributes();
			for (QDomNamedNodeMapLengthType j = 0; j < attributes.length(); ++j) {
				const QDomAttr &attribute = attributes.item(j).toAttr();
				mDevices[deviceName].portSpecificAttributes[port].insert(attribute.name(),
					attribute.value());
			}
		}
	}
}

void Configurer::parseDeviceTypes(const QDomElement &element)
{
	const QDomNodeList deviceTypes = element.childNodes();
	for (int i = 0; i < deviceTypes.size(); ++i) {
		const QDomElement deviceTypeNode = deviceTypes.item(i).toElement();
		if (!deviceTypeNode.isNull()) {
			DeviceType deviceType;
			deviceType.name = deviceTypeNode.tagName();
			deviceType.deviceClass = deviceTypeNode.attribute("class");
			if (deviceType.deviceClass.isEmpty()) {
				throw MalformedConfigException("Device type shall have 'class' attribute",
					deviceTypeNode);
			}

			if (!mDevices.contains(deviceType.deviceClass)) {
				throw MalformedConfigException("Device is not listed in 'DeviceClasses' section",
					deviceTypeNode);
			}

			const QDomNamedNodeMap &attributes = deviceTypeNode.attributes();
			for (QDomNamedNodeMapLengthType j = 0; j < attributes.length(); ++j) {
				const QDomAttr &attribute = attributes.item(j).toAttr();
				deviceType.attributes.insert(attribute.name(), attribute.value());
			}

			mDeviceTypes.insert(deviceType.name, deviceType);
		}
	}
}

QList<QDomElement> Configurer::parseDeviceClassChildList(const QDomElement &element)
{
	QList<QDomElement> deviceClassesList;
	QHash<QString, bool> exist;

	const auto &deviceClasses = element.childNodes();

	for (auto i = 0; i < deviceClasses.size(); ++i) {
		const auto &deviceClassNode = deviceClasses.item(i).toElement();

		if (deviceClassNode.isNull()) {
			continue;
		}

		const auto &deviceClassName = deviceClassNode.tagName();
		const auto &deviceTypeIt = mDeviceTypes.find(deviceClassName);

		if (deviceTypeIt == mDeviceTypes.end()) {
			const auto it = mDevices.find(deviceClassName);

			if (it == mDevices.end()) {
				throw MalformedConfigException(
					"Device '%1' is not listed in 'deviceClasses' or 'deviceTypes' section",
					deviceClassNode);
			}
		}

		if (exist.contains(deviceClassNode.tagName())) {
			throw MalformedConfigException("Duplicate device '%1' in the group", deviceClassNode);
		}

		exist.insert(deviceClassNode.tagName(), true);
		deviceClassesList.append(deviceClassNode);
	}

	return deviceClassesList;
}

void Configurer::parseDeviceGroups(const QDomElement &element)
{
	const auto &deviceClassesList = parseDeviceClassChildList(element);
	for (auto &&deviceClass : deviceClassesList) {
		const auto &deviceClassName = deviceClass.tagName();
		const auto &childDeviceClassesList = parseDeviceClassChildList(deviceClass);
		QStringList childDeviceClassesStringList;
		for (auto &&childDeviceClass : childDeviceClassesList) {
			childDeviceClassesStringList.append(childDeviceClass.tagName());
		}
		mGroupsDevices.insert(deviceClassName, childDeviceClassesStringList);
	}
}

void Configurer::parseInitScript(const QDomElement &element)
{
	mInitScripts.append(element.text());
}

void Configurer::parseAdditionalConfigurations(const QDomElement &element)
{
	const QDomNodeList tags = element.childNodes();
	for (int i = 0; i < tags.size(); ++i) {
		const QDomElement tag = tags.item(i).toElement();
		if (!tag.isNull()) {
			if (tag.tagName() == "initScript" || tag.tagName() == "deviceClasses"
				|| tag.tagName() == "devicePorts" || tag.tagName() == "deviceTypes") {
				continue;
			}

			Device additionalDevice;
			additionalDevice.name = tag.tagName();
			const QDomNamedNodeMap &attributes = tag.attributes();
			for (QDomNamedNodeMapLengthType j = 0; j < attributes.length(); ++j) {
				const QDomAttr &attribute = attributes.item(j).toAttr();
				additionalDevice.attributes.insert(attribute.name(), attribute.value());
			}

			mAdditionalConfiguration.insert(additionalDevice.name, additionalDevice);
		}
	}
}

void Configurer::parseModelConfig(const QDomElement &element)
{
	const QDomNodeList tags = element.childNodes();
	for (int i = 0; i < tags.size(); ++i) {
		const QDomElement tag = tags.item(i).toElement();
		if (!tag.isNull()) {
			if (tag.tagName() == "initScript") {
				parseInitScript(tag);
			} else if (tag.hasChildNodes()) {
				ModelConfigurationElement port;
				port.port = tag.tagName();
				const QDomNodeList devices = tag.childNodes();
				if (devices.count() > 1) {
					throw MalformedConfigException("Only one device can be configured on a port",
						tag);
				}

				const QDomElement device = devices.item(0).toElement();
				if (!device.isNull()) {
					port.deviceType = device.tagName();
					const QDomNamedNodeMap &attributes = device.attributes();
					for (QDomNamedNodeMapLengthType j = 0; j < attributes.length(); ++j) {
						const QDomAttr &attribute = attributes.item(j).toAttr();
						port.attributes.insert(attribute.name(), attribute.value());
					}

					mModelConfiguration.insert(port.port, port);
				}
			} else {
				AdditionalModelConfigurationElement e;
				e.deviceClass = tag.tagName();
				if (!mDevices.contains(e.deviceClass)) {
					throw MalformedConfigException(
						"Device shall be listed in 'deviceClasses' section in system config",
						tag);
				}

				if (tag.attribute("disabled", "false") == "false") {
					const QDomNamedNodeMap &attributes = tag.attributes();
					for (QDomNamedNodeMapLengthType j = 0; j < attributes.length(); ++j) {
						const QDomAttr &attribute = attributes.item(j).toAttr();
						e.attributes.insert(attribute.name(), attribute.value());
					}

					mAdditionalModelConfiguration.insert(e.deviceClass, e);
				}
			}
		}
	}
}
