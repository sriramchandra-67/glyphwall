pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Files

ApplicationWindow {
    id: app
    visible: true
    title: "Glyphfall"
    width: 860
    height: 580
    minimumWidth: 600
    minimumHeight: 440
    readonly property bool compact: height < 515
    readonly property bool connected: picker.online && !picker.busy
    readonly property bool navigating: connected && picker.playlistCount > 1

    font.pixelSize: 13
    color: "#14171c"
    palette.window: color
    palette.windowText: "#edf0f4"
    palette.text: "#edf0f4"
    palette.base: "#111319"
    palette.button: "#262c35"
    palette.buttonText: "#edf0f4"
    palette.mid: "#444d5b"
    palette.dark: "#adb6c4"
    palette.light: "#363c46"
    palette.highlight: "#ffa86b"
    palette.highlightedText: "#21160f"

    Files.FileDialog {
        id: openFile
        title: "Open an image or video"
        nameFilters: ["Images and videos (*.png *.jpg *.jpeg *.webp *.mp4 *.mkv *.webm)", "All files (*)"]
        onAccepted: library.openFile(selectedFile)
    }
    FolderPicker { id: browse }
    Shortcut { enabled: !browse.visible; sequences: [StandardKey.Open]; onActivated: openFile.open() }
    Shortcut { enabled: !browse.visible; sequence: "Ctrl+Shift+O"; onActivated: browse.open() }
    Shortcut { enabled: !browse.visible; sequence: "Ctrl+,"; onActivated: settings.toggleDrawer() }
    Shortcut {
        sequence: "Escape"
        enabled: drawer.visible && !confirmPlaylist.opened && !browse.visible
        onActivated: settings.toggleDrawer()
    }

    header: ToolBar {
        implicitHeight: app.compact ? 46 : 56
        background: Rectangle {
            color: app.color
            Rectangle { width: parent.width; height: 1; anchors.bottom: parent.bottom; color: "#282e36" }
        }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 9
            Image { source: "icons/glyphfall.svg"; sourceSize: Qt.size(24, 24) }
            Label { text: "Glyphfall"; font.pixelSize: 18; font.weight: Font.DemiBold }
            Item { Layout.fillWidth: true }
            ActionButton {
                objectName: "stopWallpaper"
                text: app.width < 750 ? "Stop" : "Stop wallpaper"
                visible: Qt.platform.os === "windows" && picker.online
                enabled: app.connected
                hint: "Restore your Windows background and stop playback"
                onClicked: picker.playback("stop")
            }
            ActionButton {
                objectName: "openFile"
                text: "Open File"
                symbol: "file"
                hint: "Open a local image or video  ·  Ctrl+O"
                onClicked: openFile.open()
            }
            ActionButton {
                objectName: "browseFolder"
                text: "Browse Folder"
                symbol: "folder"
                hint: "Browse without changing your desktop  ·  Ctrl+Shift+O"
                onClicked: browse.open()
            }
            ActionButton {
                id: settings
                objectName: "settings"
                text: "Settings"
                symbol: "settings"
                hint: "Toggle settings  ·  Ctrl+,"
                checked: drawer.visible
                function toggleDrawer() {
                    drawer.visible = !drawer.visible
                    if (drawer.visible)
                        drawer.focusFirst()
                    else
                        forceActiveFocus(Qt.TabFocusReason)
                }
                onClicked: toggleDrawer()
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.fillHeight: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 8
            spacing: 0
            RowLayout {
                Layout.preferredHeight: app.compact ? 26 : 33
                Layout.fillWidth: true
                spacing: 9
                Label {
                    text: "ASCII preview"
                    font.weight: Font.DemiBold
                }
                Caption {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: picker.sourceName
                    hint: picker.source
                    elide: Text.ElideMiddle
                }
                Caption {
                    visible: picker.stale || picker.rendering
                    color: app.palette.highlight
                    text: picker.stale ? "Stale" : "Rendering  " + Math.round(picker.progress * 100) + "%"
                    font.weight: Font.DemiBold
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 64
                radius: 8
                color: "#020304"
                border.color: "#2c323b"
                Image {
                    anchors.fill: parent
                    anchors.margins: 1
                    source: picker.frameUrl
                    mipmap: true
                    smooth: true
                    cache: false
                    fillMode: Image.PreserveAspectFit
                }
                Caption {
                    objectName: "blankHint"
                    visible: picker.settings.spaces && !!picker.frameUrl && !picker.stale
                    anchors.centerIn: parent
                    width: parent.width - 20
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: "Blank glyphs enabled. Turn off Spaces in Settings → Advanced to show text."
                    color: app.palette.highlight
                }
                Column {
                    anchors.centerIn: parent
                    spacing: 7
                    visible: !picker.frameUrl
                    Image {
                        visible: parent.parent.height > 126
                        anchors.horizontalCenter: parent.horizontalCenter
                        source: "icons/glyphfall.svg"
                        sourceSize: Qt.size(36, 36)
                    }
                    Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        font.pixelSize: 16
                        font.weight: Font.Medium
                        text: picker.rendering ? "Preparing preview…" : picker.source
                              ? "Ready to apply" : "Choose a wallpaper"
                    }
                    Caption {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: picker.rendering ? "Rendering offscreen" : picker.source
                              ? "Apply now or preview here first."
                              : "Open a file or browse a folder to begin."
                    }
                }
                Rectangle {
                    visible: picker.rendering
                    anchors.bottom: parent.bottom
                    width: parent.width * picker.progress
                    height: 3
                    color: app.palette.highlight
                }
            }
            Caption {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: 23
                text: [picker.reference, picker.note, picker.target || Qt.platform.os === "windows" ? "" : "Other displays adapt independently"]
                      .filter(Boolean).join("   ·   ")
            }
            Sources {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: app.compact ? 82 : 100
                Layout.maximumHeight: Layout.preferredHeight
            }
        }
        SettingsPanel {
            id: drawer
            visible: false
            Layout.preferredWidth: 268
            Layout.fillHeight: true
        }
    }

    footer: ColumnLayout {
        width: parent.width
        spacing: 0
        Rectangle {
            color: "#1b1f26"
            Layout.fillWidth: true
            implicitHeight: app.compact ? 50 : 56
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 8
                Image {
                    visible: app.width > 710
                    source: "icons/desktop.svg"
                    sourceSize: Qt.size(20, 20)
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: 2
                    Caption {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        font.weight: Font.Medium
                        color: app.palette.windowText
                        text: picker.online ? (picker.paused ? "Paused" : "Online") + "  ·  "
                                              + (picker.activeName || "No active wallpaper")
                                            : "Offline · Apply will start Glyphfall"
                    }
                    Caption {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        text: "Desktop  ·  " + picker.reference
                    }
                }
                Row {
                    enabled: !picker.busy
                    spacing: 3
                    ActionButton {
                        objectName: "previous"
                        symbol: "previous"
                        enabled: app.navigating || library.count > 1
                        hint: app.navigating ? "Previous wallpaper in the active playlist" : "Previous source in the folder"
                        onClicked: app.navigating ? picker.playback("prev") : library.step(-1)
                    }
                    ActionButton {
                        objectName: "pause"
                        enabled: app.connected
                        symbol: picker.paused ? "play" : "pause"
                        hint: picker.paused ? "Resume all outputs" : "Pause all outputs"
                        onClicked: picker.playback(picker.paused ? "resume" : "pause")
                    }
                    ActionButton {
                        objectName: "next"
                        symbol: "next"
                        enabled: app.navigating || library.count > 1
                        hint: app.navigating ? "Next wallpaper in the active playlist" : "Next source in the folder"
                        onClicked: app.navigating ? picker.playback("next") : library.step(1)
                    }
                }
                Label {
                    text: "Shuffle"
                    visible: app.width >= 755
                }
                SpinBox {
                    objectName: "interval"
                    id: intervalControl
                    Accessible.name: "Shuffle interval in minutes"
                    from: 0
                    to: 525600
                    value: picker.intervalMinutes
                    enabled: !picker.busy
                    editable: true
                    Layout.preferredWidth: app.width >= 755 ? 134 : 114
                    Layout.preferredHeight: 34
                    textFromValue: n => n ? n + " min" : "Off"
                    valueFromText: text => text === "Off" ? 0 : parseInt(text, 10)
                    validator: RegularExpressionValidator { regularExpression: /^(Off|[0-9]{1,6}( min)?)$/ }
                    onValueModified: picker.setIntervalMinutes(value)
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    ToolTip.text: "Shuffle every N minutes. Set 0 for manual changes only."
                    background: Rectangle {
                        color: "#262c35"
                        border.color: intervalControl.visualFocus ? palette.highlight : "#3b434f"
                        radius: 6
                    }
                }
                ActionButton {
                    objectName: "playlist"
                    text: app.width >= 835 ? "Start playlist from folder" : "Start playlist"
                    symbol: app.width >= 835 ? "playlist" : ""
                    enabled: app.connected && !!library.folder && library.current >= 0
                    hint: "Immediately select the first supported file in daemon order."
                    onClicked: confirmPlaylist.open()
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.preferredHeight: app.compact ? 50 : 60
            spacing: 8
            Caption {
                objectName: "message"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: picker.message || "Choose a file to apply or preview."
                color: picker.error ? app.palette.highlight : "#b6bfcc"
                wrapMode: Text.Wrap
                maximumLineCount: 2
            }
            ActionButton {
                objectName: "preview"
                text: picker.rendering ? "Cancel" : "Preview"
                symbol: picker.rendering ? "cancel" : "play"
                enabled: picker.rendering || (!!picker.source && !picker.busy)
                hint: picker.rendering ? "Stop this preview" : "Render in this window only"
                onClicked: picker.rendering ? picker.cancel() : picker.preview()
            }
            ActionButton {
                objectName: "replay"
                text: "Replay"
                symbol: "replay"
                enabled: picker.canReplay && !picker.busy
                hint: "Replay this preview only"
                onClicked: picker.replay()
            }
            ActionButton {
                objectName: "apply"
                text: app.width < 710 ? "Apply" : "Apply wallpaper"
                symbol: "apply"
                primary: true
                enabled: picker.canApply && !picker.busy
                hint: picker.canApply ? "Apply the selected file to " + (picker.target || (Qt.platform.os === "windows" ? "primary display" : "all outputs"))
                                      : "Choose a readable file and an available output."
                onClicked: picker.apply(!!library.folder)
            }
        }
    }

    Dialog {
        id: confirmPlaylist
        modal: true
        anchors.centerIn: parent
        title: "Start playlist from folder?"
        width: Math.min(420, app.width - 60)
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: Label {
            textFormat: Text.PlainText
            text: "This immediately selects the first supported file." +
                (picker.intervalMinutes ? " Shuffle every " + picker.intervalMinutes + " min without repeats." :
                                          " Use Next and Previous to switch manually.") +
                "\n\n" + library.folder
            wrapMode: Text.Wrap
        }
        onAccepted: picker.playlist(library.folder)
    }
}
