#pragma once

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

#include "displayInterface.h"
#include "displayWidgetInterface.h"

namespace trikControl {

/// An interface for accessing internal infrastructure.
class TRIKCONTROL_EXPORT InternalDisplayInterface : public DisplayInterface
{
	Q_OBJECT
public:
	/// Returns a widget on which display output is drawn.
	Q_INVOKABLE virtual trikControl::DisplayWidgetInterface &graphicsWidget() = 0;
};

}

Q_DECLARE_METATYPE(trikControl::InternalDisplayInterface *)
