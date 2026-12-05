/* Copyright 2016 Anna Kudryashova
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

#pragma once

#include <QtCore/qglobal.h>
#include <QObject>

#include <controller.h>

namespace trikGui {

/// A label that shows gamepad connection status.
class GamepadIndicator : public QObject
{
	Q_OBJECT
	Q_PROPERTY(bool isConnected READ isConnected NOTIFY isConnectedChanged)
public:
	/// @param controller is used to get the current gamepad info
	explicit GamepadIndicator(Controller &controller, QObject *parent = nullptr);

public Q_SLOTS:
	/// Updates the status to 'connect'.
	void setOn();

	/// Updates the status to 'disconnect'.
	void setOff();

	/// Updates the status according to connected parameters.
	void connected(bool connected);

private:
	Controller &mController;
	bool isConnected() const;
	bool mIsConnected {false};
Q_SIGNALS:
	/// Emitted when connected status changed
	void isConnectedChanged();
};

}
