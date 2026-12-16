import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: _communication
    color: activeTheme.backgroundColor
    property var communicationSettings: CommunicationSettingsServer
    property var idList: _button

    property bool showIpError: false

    Connections {
        target: communicationSettings
        function onInvalidIpEntered() {
            _communication.showIpError = true;
        }
    }

    Component.onCompleted: communicationSettings.setQmlParent(_communication);

    function octet(index) {
        var value = parseInt(communicationSettings.thirdFourthIpPart.split(".")[index]);
        return isNaN(value) ? "0" : String(value);
    }

    function applyHullNumber() {
        var value = parseInt(_hullField.text);
        if (isNaN(value)) {
            _hullField.text = communicationSettings.hullNumber;
            return;
        }
        _hullField.text = (value < 10 ? "0" : "") + value;
        communicationSettings.setHullNumber(value);
    }

    function applyConnect() {
        var third = parseInt(_thirdField.text);
        var fourth = parseInt(_fourthField.text);
        showIpError = isNaN(third) || isNaN(fourth);
        if (showIpError) {
            return;
        }
        communicationSettings.connectToLeader(third + "." + fourth);
    }

    component NumberField: TextField {
        id: _field
        property int maxValue: 255
        Layout.preferredHeight: 52
        inputMethodHints: Qt.ImhDigitsOnly
        font.pointSize: fontSizes.medium
        color: activeTheme.textColor
        horizontalAlignment: TextInput.AlignHCenter
        selectByMouse: true
        validator: IntValidator {
            bottom: 0
            top: _field.maxValue
        }
        background: Rectangle {
            radius: 10
            color: activeTheme.cellsColor
            border.color: _field.activeFocus
                          ? activeTheme.lightOrStandartGreenColor
                          : activeTheme.commSettingsBorderColor
            border.width: _field.activeFocus ? 3 : 1
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 15
        spacing: 12

        Text {
            text: qsTr("Comm settings")
            font.pointSize: fontSizes.large
            font.bold: true
            color: activeTheme.textColor
        }
        Text {
            text: qsTr("Tap a value to edit")
            font.pointSize: fontSizes.small
            color: activeTheme.textColor
        }

        Text {
            text: qsTr("Hull number:")
            font.pointSize: fontSizes.large
            color: activeTheme.textColor
        }
        NumberField {
            id: _hullField
            Layout.preferredWidth: 140
            maxValue: 99
            maximumLength: 2
            text: communicationSettings.hullNumber
            onEditingFinished: _communication.applyHullNumber()
        }

        Text {
            text: qsTr("Leader IP:")
            font.pointSize: fontSizes.large
            color: activeTheme.textColor
        }
        Text {
            text: qsTr("(last two numbers)")
            font.pointSize: fontSizes.small
            color: activeTheme.textColor
        }
        RowLayout {
            spacing: 8
            NumberField {
                id: _thirdField
                Layout.preferredWidth: 120
                maximumLength: 3
                text: _communication.octet(0)
            }
            Text {
                text: "."
                font.pointSize: fontSizes.separator
                color: activeTheme.textColor
            }
            NumberField {
                id: _fourthField
                Layout.preferredWidth: 120
                maximumLength: 3
                text: _communication.octet(1)
            }
            Item {
                Layout.fillWidth: true
            }
        }

        Button {
            id: _button
            Layout.fillWidth: true
            Layout.preferredHeight: 60
            background: Rectangle {
                radius: 10
                color: {
                    if (_communication.showIpError)
                        return _button.focus ? activeTheme.errorColor : activeTheme.errorColorLight;
                    return _button.focus ? activeTheme.darkTrikColor : activeTheme.buttonsColor;
                }
            }
            contentItem: Text {
                text: _communication.showIpError ? qsTr("Invalid IP") : qsTr("Connect")
                font.pointSize: fontSizes.medium
                color: "white"
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: _communication.applyConnect()
        }

        Item {
            Layout.fillHeight: true
        }
    }
}
