pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: browser
    objectName: "folderPicker"
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(800, parent.width - 32)
    height: Math.min(620, parent.height - 32)
    padding: 16
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    Overlay.modal: Rectangle { color: "#ad050608" }
    background: Rectangle { color: "#191d24"; radius: 12; border.color: "#39404b" }

    function navigate(path) {
        folderBrowser.browse(path)
        syncPath()
    }
    function syncPath() {
        search.clear()
        location.text = folderBrowser.folder
        location.cursorPosition = location.length
        search.forceActiveFocus()
    }
    onOpened: navigate(library.folder || (picker.source ? picker.source.slice(0, picker.source.lastIndexOf("/") + 1) : "~"))
    onClosed: folderBrowser.dismiss()

    Shortcut {
        sequence: "Ctrl+L"
        enabled: browser.visible
        onActivated: {
            location.forceActiveFocus()
            location.selectAll()
        }
    }
    Shortcut {
        sequence: "Alt+Up"
        enabled: browser.visible
        onActivated: browser.navigate("..")
    }

    component Field: TextField {
        Layout.preferredHeight: 34
        Layout.minimumWidth: 0
        leftPadding: 10
        rightPadding: 10
        color: "#edf0f4"
        placeholderTextColor: "#abb4c3"
        selectByMouse: true
        background: Rectangle {
            color: "#111419"
            border.color: parent.activeFocus ? "#ffa86b" : "#373e49"
            radius: 6
        }
    }

    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: "Browse Folder"
                font.pixelSize: 18
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }
            Field {
                id: search
                objectName: "folderSearch"
                Layout.preferredWidth: Math.min(260, browser.width * 0.4)
                rightPadding: 32
                placeholderText: "Search this folder"
                ActionButton {
                    visible: search.length > 0
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    anchors.verticalCenter: parent.verticalCenter
                    compact: true
                    quiet: true
                    symbol: "cancel"
                    hint: "Clear search"
                    onClicked: {
                        search.clear()
                        folderBrowser.filter("")
                        search.forceActiveFocus()
                    }
                }
                Accessible.name: placeholderText
                onTextEdited: folderBrowser.filter(text)
                onAccepted: if (grid.count) grid.activate(Math.max(0, grid.currentIndex))
                Keys.onDownPressed: if (grid.count) grid.forceActiveFocus()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            ActionButton {
                text: "Home"
                onClicked: browser.navigate("~")
            }
            ActionButton {
                objectName: "upFolder"
                text: "Up"
                hint: "Parent folder  ·  Alt+Up"
                enabled: folderBrowser.folder !== "/"
                onClicked: browser.navigate("..")
            }
            Field {
                id: location
                objectName: "folderPath"
                Layout.fillWidth: true
                Accessible.name: "Folder path"
                onAccepted: browser.navigate(text)
            }
            ActionButton {
                symbol: "right"
                hint: "Open path  ·  Enter"
                onClicked: browser.navigate(location.text)
            }
        }
        GridView {
            id: grid
            objectName: "folderContents"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 0
            clip: true
            activeFocusOnTab: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            model: folderBrowser
            readonly property int columns: Math.max(1, Math.floor((width - 10) / 138))
            cellWidth: Math.floor((width - 10) / columns)
            cellHeight: 106
            function activate(row) {
                currentIndex = row
                folderBrowser.select(row)
                if (folderBrowser.scanning)
                    browser.syncPath()
            }
            function viewport() {
                const first = Math.floor((contentY - originY) / cellHeight) * columns
                folderBrowser.viewport(first, first + (Math.ceil(height / cellHeight) + 1) * columns - 1)
            }
            onContentYChanged: viewport()
            onHeightChanged: viewport()
            onColumnsChanged: viewport()
            onCountChanged: {
                positionViewAtBeginning()
                viewport()
            }
            Keys.onReturnPressed: activate(currentIndex)
            Keys.onEnterPressed: activate(currentIndex)
            Keys.onSpacePressed: activate(currentIndex)
            delegate: Item {
                id: tile
                required property int index
                required property string filename
                required property bool isFolder
                required property bool video
                required property bool unreadable
                required property string thumbnail
                width: grid.cellWidth
                height: grid.cellHeight
                readonly property bool chosen: folderBrowser.current === index
                Accessible.name: filename
                Accessible.role: Accessible.Button
                Accessible.onPressAction: grid.activate(index)
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 4
                    radius: 7
                    color: hover.hovered ? "#303845" : "#232932"
                    border.width: 2
                    border.color: grid.activeFocus && tile.GridView.isCurrentItem ? "white"
                                  : tile.chosen ? "#ffa86b" : "transparent"
                    Item {
                        anchors.fill: parent
                        anchors.margins: 4
                        anchors.bottomMargin: 26
                        clip: true
                        Image {
                            anchors.fill: parent
                            source: tile.thumbnail
                            cache: false
                            fillMode: Image.PreserveAspectCrop
                        }
                        Image {
                            visible: tile.isFolder
                            anchors.centerIn: parent
                            source: "icons/folder.svg"
                            sourceSize: Qt.size(34, 34)
                        }
                        Caption { anchors.centerIn: parent; visible: tile.unreadable; text: "Unreadable" }
                        Rectangle {
                            visible: tile.video
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 4
                            width: 24
                            height: 20
                            color: "#dd14171c"
                            radius: 4
                            Image {
                                anchors.centerIn: parent
                                source: "icons/play.svg"
                                sourceSize: Qt.size(14, 14)
                            }
                        }
                    }
                    Caption {
                        anchors.bottom: parent.bottom
                        anchors.horizontalCenter: parent.horizontalCenter
                        horizontalAlignment: Text.AlignHCenter
                        width: parent.width - 14
                        height: 26
                        color: tile.isFolder ? "#ffa86b" : "#edf0f4"
                        elide: Text.ElideMiddle
                        text: tile.filename
                    }
                }
                HoverHandler { id: hover }
                TapHandler { onTapped: grid.activate(tile.index) }
            }
            Caption {
                visible: !grid.count
                anchors.centerIn: parent
                text: folderBrowser.scanning ? "Reading folder…" : folderBrowser.notice ||
                      (search.text ? "No matches in this folder." : "No subfolders or wallpapers here.")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Caption {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                readonly property int folders: folderBrowser.directoryCount
                readonly property int wallpapers: folderBrowser.count - folders
                text: folderBrowser.scanning ? "" : folders + (folders === 1 ? " folder" : " folders")
                      + "  ·  " + wallpapers + (wallpapers === 1 ? " wallpaper" : " wallpapers")
            }
            ActionButton { text: "Cancel"; onClicked: browser.close() }
            ActionButton {
                objectName: "useFolder"
                primary: true
                symbol: "folder"
                text: "Use this folder"
                enabled: !folderBrowser.scanning && !folderBrowser.notice && !!folderBrowser.folder
                         && location.text === folderBrowser.folder
                onClicked: {
                    folderBrowser.useFolder()
                    browser.close()
                }
            }
        }
    }
}
