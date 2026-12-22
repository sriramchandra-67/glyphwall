pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Files

ColumnLayout {
    id: section
    spacing: 5
    signal reveal(Item item)
    readonly property var config: performanceModel.values
    readonly property var actions: ["Keep running", "Pause", "Stop"]
    component Detail: Label {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: "#abb4c3"
        font.pixelSize: 12
    }
    component Selector: ComboBox {
        id: select
        Layout.minimumWidth: 0
        Layout.fillWidth: true
        Layout.preferredHeight: 31
        model: section.actions
        onActiveFocusChanged: if (activeFocus) section.reveal(this)
        background: Rectangle {
            radius: 5
            color: select.hovered ? "#303640" : "#262c35"
            border.color: select.visualFocus ? select.palette.highlight : "#3b434f"
        }
    }
    component Tool: ActionButton {
        compact: true
        onActiveFocusChanged: if (activeFocus) section.reveal(this)
    }

    Files.FileDialog {
        id: executable
        property int editing: -1
        title: "Choose an application"
        nameFilters: ["Windows applications (*.exe)"]
        onAccepted: performanceModel.choose(selectedFile, editing)
    }
    ActionButton {
        id: toggle
        objectName: "performance"
        text: "Performance"
        quiet: true
        checkable: true
        symbol: checked ? "down" : "right"
        onActiveFocusChanged: if (activeFocus) section.reveal(this)
    }
    Detail {
        visible: text.length > 0
        text: picker.performanceReason || ""
        color: palette.highlight
    }
    ColumnLayout {
        visible: toggle.checked
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        spacing: 5
        Repeater {
            model: [
                ["focused", "Focused"],
                ["maximized", "Maximized"],
                ["fullscreen", "Fullscreen"],
                ["covered", "Fully covered"],
                ["battery", "On battery"],
                ["saver", "Battery saver"]
            ]
            delegate: RowLayout {
                id: condition
                required property var modelData
                Layout.fillWidth: true
                Label { text: condition.modelData[1]; Layout.preferredWidth: 98 }
                Selector {
                    objectName: "playback-" + condition.modelData[0]
                    Accessible.name: condition.modelData[1]
                    currentIndex: section.config[condition.modelData[0]]
                    onActivated: performanceModel.setValue(condition.modelData[0], currentIndex)
                }
            }
        }
        RowLayout {
            Label { text: "Battery FPS"; Layout.preferredWidth: 98 }
            SpinBox {
                id: fps
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: 31
                from: 0
                to: 240
                value: section.config.batteryFps
                editable: true
                Accessible.name: "Battery FPS cap"
                onValueModified: performanceModel.setValue("batteryFps", value)
                onActiveFocusChanged: if (activeFocus) section.reveal(this)
            }
        }
        Detail { text: "0 keeps the usual FPS cap. A lower cap saves power during playback." }
        Detail { text: "Stop frees memory and reveals the Windows background. Lock, display off and sleep always suspend playback." }
        Label { text: "Application rules"; font.weight: Font.Medium; Layout.topMargin: 6 }
        Detail { text: "The first match overrides window settings. Power limits and manual pause still apply. Changes save immediately." }
        Detail {
            visible: text.length > 0
            color: "#ffa86b"
            text: performanceModel.error
        }
        Tool {
            visible: performanceModel.error.length > 0
            text: "Reload preferences"
            onClicked: performanceModel.reload()
        }
        Repeater {
            model: section.config.rules
            delegate: ColumnLayout {
                id: rule
                required property int index
                required property var modelData
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: "#3b434f" }
                CheckBox {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: (rule.index + 1) + ". " + rule.modelData.path.split("/").pop()
                    ToolTip.text: rule.modelData.path
                    ToolTip.visible: hovered
                    checked: rule.modelData.enabled
                    onClicked: performanceModel.edit(rule.index, "enabled", checked)
                    onActiveFocusChanged: if (activeFocus) section.reveal(this)
                }
                Caption {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    elide: Text.ElideMiddle
                    text: rule.modelData.path
                }
                Selector {
                    objectName: "match-" + rule.index
                    Accessible.name: "Match application by"
                    model: ["Full path", "Filename only"]
                    currentIndex: rule.modelData.filenameOnly ? 1 : 0
                    onActivated: performanceModel.edit(rule.index, "filenameOnly", currentIndex === 1)
                }
                RowLayout {
                    Label { text: "When"; Layout.preferredWidth: 70 }
                    Selector {
                        Accessible.name: "Application condition"
                        model: ["Running", "Focused", "Maximized", "Fullscreen"]
                        currentIndex: rule.modelData.when
                        onActivated: performanceModel.edit(rule.index, "when", currentIndex)
                    }
                }
                RowLayout {
                    Label { text: "Playback"; Layout.preferredWidth: 70 }
                    Selector {
                        Accessible.name: "Playback action"
                        currentIndex: rule.modelData.action
                        onActivated: performanceModel.edit(rule.index, "action", currentIndex)
                    }
                }
                RowLayout {
                    Tool {
                        text: "Change"
                        onClicked: {
                            executable.editing = rule.index
                            executable.open()
                        }
                    }
                    Tool {
                        text: "Up"
                        hint: "Raise priority"
                        enabled: rule.index > 0
                        onClicked: performanceModel.moveUp(rule.index)
                    }
                    Tool { text: "Delete"; onClicked: performanceModel.remove(rule.index) }
                }
            }
        }
        Tool {
            text: "Add application"
            symbol: "file"
            onClicked: {
                executable.editing = -1
                executable.open()
            }
        }
        Detail { text: "Choose a GPU for glyphfall.exe and glyphfall-gui.exe in Windows Settings → System → Display → Graphics. Exit and relaunch Glyphfall to apply." }
    }
}
