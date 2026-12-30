pragma Singleton
import QtQml 2.15

QtObject {
    signal showRunningCodeComponent(string programName)
    signal hideRunningCodeComponent()
    signal hideScriptComponent()
    signal showErrorRunningCodeComponent(string error)
}
