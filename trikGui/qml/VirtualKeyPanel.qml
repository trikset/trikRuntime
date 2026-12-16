import QtQuick 2.15
import QtQuick.Layouts 1.15

Rectangle {
    implicitWidth: _layout.implicitWidth + 6
    implicitHeight: _layout.implicitHeight + 6
    color: activeTheme.backgroundColor
    opacity: 0.95
    border.color: activeTheme.delimeterLineColor
    border.width: 1

    RowLayout {
        id: _layout
        spacing: 8
        anchors.centerIn: parent

        VKeyButton { text: "▲"; key: Qt.Key_Up }
        VKeyButton { text: "▼"; key: Qt.Key_Down }
        VKeyButton { text: "◄"; key: Qt.Key_Left }
        VKeyButton { text: "►"; key: Qt.Key_Right }
        VKeyButton { text: "OK"; key: Qt.Key_Return }
    }

    component VKeyButton: Rectangle {
        id: _btn
        property string text
        property int key: Qt.Key_A
        implicitWidth: 48
        implicitHeight: 48
        radius: 8
        color: _ma.containsPress ? activeTheme.darkTrikColor : activeTheme.elementsOfListColor
        border.color: activeTheme.delimeterLineColor
        border.width: 1

        Text {
            text: _btn.text
            anchors.centerIn: parent
            font.pointSize: fontSizes.medium
            color: activeTheme.textColor
        }

        MouseArea {
            id: _ma
            anchors.fill: parent
            onClicked: {
                VirtualKeySender.sendKeyPress(_btn.key);
                if (typeof KeysController !== "undefined" && KeysController.emulateKeyPress) {
                    KeysController.emulateKeyPress(_btn.key);
                }
            }
        }
    }
}
