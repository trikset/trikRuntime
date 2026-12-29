import QtQuick 2.15
import QtQuick.Controls 2.15
import QtTest 1.2
import com.trikGui 1.0

Item {
    width: 320
    height: 240

    readonly property url iconsPath: "qrc:/resourcesQml/"
    readonly property var fontSizes: ({ body: 10, medium: 12 })
    readonly property var activeTheme: ({
        backgroundColor: "white", textColor: "black", confirmWindowColor: "white",
        delimeterLineColor: "black", lightOrStandartGreenColor: "green", elementsOfGridColor: "white"
    })

    Component {
        id: stackFixture
        StackView {
            id: stack
            anchors.fill: parent
            initialItem: "qrc:/qml/MainMenu.qml"
        }
    }

    TestCase {
        name: "GraphicsNavigation"
        when: windowShown
        property var navigation

        function init() {
            navigation = createTemporaryObject(stackFixture, parent)
            verify(navigation)
            compare(navigation.depth, 1)
        }

        function openCoveredGraphics() {
            GraphicsWidget.shown()
            compare(navigation.depth, 2)
            var graphics = navigation.currentItem
            RunningCode.showRunningCodeComponent("direct command")
            compare(navigation.depth, 3)
            return graphics
        }

        function test_hideCoveredGraphicsClosesWhenExposed() {
            var menu = navigation.currentItem
            openCoveredGraphics()
            GraphicsWidget.hidden()
            compare(navigation.depth, 3)
            RunningCode.hideRunningCodeComponent()
            // No second hide signal: exposing the pending page must be enough.
            tryCompare(navigation, "depth", 1)
            compare(navigation.currentItem, menu)
        }

        function test_newShowCancelsPendingHide_data() {
            return [{tag: "while covered", showWhileCovered: true},
                    {tag: "after exposure", showWhileCovered: false}]
        }

        function test_newShowCancelsPendingHide(data) {
            var graphics = openCoveredGraphics()
            GraphicsWidget.hidden()
            if (data.showWhileCovered)
                GraphicsWidget.shown()
            RunningCode.hideRunningCodeComponent()
            if (!data.showWhileCovered)
                GraphicsWidget.shown()

            // Let any deferred close run before checking the result.
            var settled = false
            Qt.callLater(function() { settled = true })
            tryVerify(function() { return settled })
            compare(navigation.depth, 2)
            compare(navigation.currentItem, graphics)

            GraphicsWidget.hidden()
            compare(navigation.depth, 1)
        }

        function test_scriptHideAndRedraw() {
            RunningCode.showRunningCodeComponent("script")
            var running = navigation.currentItem
            GraphicsWidget.shown()
            compare(navigation.depth, 3)
            GraphicsWidget.hidden()
            compare(navigation.currentItem, running)
            GraphicsWidget.shown()
            compare(navigation.depth, 3)
            verify(navigation.currentItem !== running)
            GraphicsWidget.shown()
            compare(navigation.depth, 3)
        }

        function test_hideShowHideClosesCoveredGraphics() {
            openCoveredGraphics()
            GraphicsWidget.hidden()
            GraphicsWidget.shown()
            GraphicsWidget.hidden()
            RunningCode.hideRunningCodeComponent()
            tryCompare(navigation, "depth", 1)
        }

        function test_stopAndStartAnotherScript() {
            RunningCode.showRunningCodeComponent("script")
            GraphicsWidget.shown()
            compare(navigation.depth, 3)
            RunningCode.hideScriptComponent()
            compare(navigation.depth, 1)

            RunningCode.showRunningCodeComponent("next script")
            GraphicsWidget.shown()
            compare(navigation.depth, 3)
            RunningCode.hideRunningCodeComponent()
            compare(navigation.depth, 1)
        }
    }
}
