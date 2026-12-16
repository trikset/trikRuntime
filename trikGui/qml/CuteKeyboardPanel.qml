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

import QtQuick 2.15
import QtQuick.CuteKeyboard 1.0

// On-screen keyboard panel from CuteKeyboard. Position and size are applied
// both at load time and after reparenting by the CuteKeyboard plugin, so the
// panel stays at the bottom of the screen.
InputPanel {
    function syncGeometry() {
        if (!parent) {
            return;
        }
        width = parent.width;
        height = Math.round(root.height * root.keyboardHeightRatio);
        x = 0;
        y = parent.height - height;
    }

    Component.onCompleted: syncGeometry()
    onParentChanged: syncGeometry()

    visible: Qt.inputMethod.visible

    backgroundColor: activeTheme.backgroundColor
    btnBackgroundColor: activeTheme.elementsOfGridColor
    btnSpecialBackgroundColor: activeTheme.buttonsColor
    btnEnterBackgroundColor: activeTheme.trikColor
    btnTextColor: activeTheme.textColor
}
