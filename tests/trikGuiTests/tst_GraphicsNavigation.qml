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
            width: 320
            height: 240
            initialItem: "qrc:/qml/MainMenu.qml"
        }
    }

    TestCase {
        name: "GraphicsNavigation"
        when: windowShown
        property var navigation

        function init() {
            // Keep the stack detached from the test window: navigation needs no rendering.
            navigation = createTemporaryObject(stackFixture, null)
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

        // Hide graphics while a Studio command covers it.
        // Completing the command must return to the menu without another hide signal.
        function test_hideCoveredGraphicsClosesWhenExposed() {
            var menu = navigation.currentItem
            openCoveredGraphics()
            GraphicsWidget.hidden()
            compare(navigation.depth, 3)
            RunningCode.hideRunningCodeComponent()
            tryCompare(navigation, "depth", 1)
            compare(navigation.currentItem, menu)
        }

        // Send the next show request either while graphics is still covered
        // or after it is exposed but before the deferred close can run.
        function test_newShowCancelsPendingHide_data() {
            return [{tag: "while covered", showWhileCovered: true},
                    {tag: "after exposure", showWhileCovered: false}]
        }

        // A newer show must keep the same graphics page open in both event orders.
        // An explicit hide after that must still close it.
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

        // Hiding graphics from a running script must reveal its running page.
        // Redrawing can reopen graphics, but repeated redraws must not stack pages.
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

        // While graphics is covered, send hide, show, then hide again.
        // The final hide must take effect when the command page closes.
        function test_hideShowHideClosesCoveredGraphics() {
            openCoveredGraphics()
            GraphicsWidget.hidden()
            GraphicsWidget.shown()
            GraphicsWidget.hidden()
            RunningCode.hideRunningCodeComponent()
            tryCompare(navigation, "depth", 1)
        }

        // Stopping a script with graphics on top must return to the menu.
        // The next script must still be able to open graphics and finish normally.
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
