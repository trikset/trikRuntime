import QtQuick 2.15
import QtQuick.Layouts 1.15
import com.trikGui 1.0

Rectangle {
    color: activeTheme.statusBarColor
    property var network: Network
    property bool backVisible: false
    property bool scriptRunning: false

    // Keep all status bar controls and icons at one consistent height, with
    // even leftover space so top and bottom margins are equal.
    readonly property int statusItemHeight: Math.round(height * 0.72)
            - (Math.round(height) - Math.round(height * 0.72)) % 2
    readonly property int backButtonWidth: Math.round(height * 0.95)

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: activeTheme.delimeterLineColor
    }

    Connections {
        target: WiFiIndicator
        function onModeChanged() {
            switch (WiFiIndicator.mode) {
            case Mode.Client:
                if (WiFiIndicator.isConnected()) {
                    _wiFiIndicator.source = iconsPath + "wiFiIndicator.png";
                    _wiFiIndicator.visible = true;
                } else {
                    _wiFiIndicator.source = "";
                    _wiFiIndicator.visible = false;
                }
                break;
            case Mode.AccessPoint:
                _wiFiIndicator.source = iconsPath + "accessPoint.png";
                _wiFiIndicator.visible = true;
                break;
            case Mode.Unknown:
                _wiFiIndicator.source = "";
                _wiFiIndicator.visible = false;
                break;
            }
        }
    }

    RowLayout {
        id: _rowLayout
        anchors.fill: parent
        spacing: 7
        anchors.rightMargin: 5
        anchors.leftMargin: 5
        Rectangle {
            visible: backVisible
            Layout.alignment: Qt.AlignVCenter
            Layout.leftMargin: 2
            Layout.rightMargin: 4
            Layout.preferredWidth: backButtonWidth
            Layout.preferredHeight: statusItemHeight
            radius: 10
            color: _backTap.pressed
                   ? activeTheme.darkTrikColor
                   : _backHover.hovered
                     ? Qt.lighter(activeTheme.buttonsColor, 1.12)
                     : activeTheme.buttonsColor
            Behavior on color {
                ColorAnimation {
                    duration: 120
                }
            }
            scale: _backTap.pressed ? 0.94 : 1.0
            Behavior on scale {
                NumberAnimation {
                    duration: 100
                }
            }

            Canvas {
                anchors.centerIn: parent
                width: Math.round(parent.width * 0.55)
                height: Math.round(parent.height * 0.55)
                onVisibleChanged: if (visible) requestPaint()
                onPaint: {
                    var ctx = getContext("2d");
                    ctx.reset();
                    var w = width;
                    var h = height;
                    var cy = h / 2;
                    ctx.strokeStyle = "white";
                    ctx.lineWidth = Math.max(3, Math.round(h * 0.16));
                    ctx.lineCap = "round";
                    ctx.lineJoin = "round";
                    ctx.beginPath();
                    ctx.moveTo(w * 0.9, cy);
                    ctx.lineTo(w * 0.1, cy);
                    ctx.moveTo(w * 0.42, cy - h * 0.32);
                    ctx.lineTo(w * 0.1, cy);
                    ctx.lineTo(w * 0.42, cy + h * 0.32);
                    ctx.stroke();
                }
            }

            TapHandler {
                id: _backTap
                onTapped: scriptRunning ? RunningCode.abortScript() : root.navigateBack()
            }

            HoverHandler {
                id: _backHover
                cursorShape: Qt.PointingHandCursor
            }
        }
        Text {
            id: _voltageValue
            text: BatteryIndicator ? BatteryIndicator.voltageValue : ""
            Layout.fillWidth: true
            Layout.preferredHeight: statusItemHeight
            Layout.alignment: Qt.AlignVCenter
            verticalAlignment: Text.AlignVCenter
            font.pointSize: fontSizes.medium
            color: activeTheme.textColor
        }

        Image {
            id: _communicatorIndicator
            source: CommunicatorIndicator.isConnected ? iconsPath + "communicatorConnected.png" : ""
            // source: iconsPath + "communicatorConnected.png"
            Layout.preferredHeight: statusItemHeight
            Layout.preferredWidth: statusItemHeight
            Layout.alignment: Qt.AlignVCenter
            fillMode: Image.PreserveAspectFit
            visible: CommunicatorIndicator.isConnected
        }
        Image {
            id: _gamepadIndicator
            source: GamepadIndicator.isConnected ? iconsPath + "gamepad.png" : ""
            // source: iconsPath + "gamepad.png"
            Layout.preferredHeight: statusItemHeight
            Layout.preferredWidth: statusItemHeight
            Layout.alignment: Qt.AlignVCenter
            fillMode: Image.PreserveAspectFit
            visible: GamepadIndicator.isConnected
        }
        Image {
            id: _mailboxIndicator
            source: MailboxIndicator.isConnected ? iconsPath + "mailbox.png" : ""
            // source: iconsPath + "mailbox.png"
            Layout.preferredHeight: statusItemHeight
            Layout.preferredWidth: statusItemHeight
            Layout.alignment: Qt.AlignVCenter
            fillMode: Image.PreserveAspectFit
            visible: MailboxIndicator.isConnected
        }
        Image {
            id: _wiFiIndicator
            source: ""
            // source: iconsPath + "wiFiIndicator.png"
            Layout.preferredHeight: statusItemHeight
            Layout.preferredWidth: statusItemHeight
            Layout.alignment: Qt.AlignVCenter
            fillMode: Image.PreserveAspectFit
            visible: false
        }
        Text {
            id: _hullNumber
            text: network !== null ? network.hullNumber : ""
            Layout.preferredHeight: statusItemHeight
            Layout.alignment: Qt.AlignVCenter
            verticalAlignment: Text.AlignVCenter
            font.pointSize: fontSizes.medium
            color: activeTheme.textColor
            visible: network !== null ? (network.hullNumber !== "" ? true : false) : false
        }
    }
    // Rectangle {
    //     anchors.bottom: parent.bottom
    //     anchors.right: parent.right
    //     anchors.left: parent.left
    //     height: 2
    //     color: activeTheme.delimeterLineColor
    //     anchors.bottomMargin: -1
    // }
}
