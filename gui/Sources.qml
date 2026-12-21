pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    spacing: 2
    RowLayout {
        Layout.fillWidth: true
        Label {
            text: "Sources" + (strip.count ? "  ·  " + strip.count : "")
            font.weight: Font.DemiBold
        }
        Caption {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            text: library.scanning ? "Reading folder…" : library.notice || library.folder
            elide: Text.ElideMiddle
        }
        ActionButton {
            visible: strip.contentWidth > strip.width
            enabled: !strip.atXBeginning
            compact: true
            quiet: true
            symbol: "left"
            hint: "Scroll sources left"
            onClicked: strip.scroll(-strip.width)
        }
        ActionButton {
            visible: strip.contentWidth > strip.width
            enabled: !strip.atXEnd
            compact: true
            quiet: true
            symbol: "right"
            hint: "Scroll sources right"
            onClicked: strip.scroll(strip.width)
        }
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: !strip.count
        color: "#1a1e24"
        radius: 7
        Caption {
            anchors.centerIn: parent
            text: library.scanning ? "Looking for images and videos…"
                                    : "PNG, JPEG, WebP  ·  MP4, MKV, WebM"
        }
    }
    ListView {
        id: strip
        objectName: "sources"
        visible: count > 0
        Layout.fillWidth: true
        Layout.fillHeight: true
        orientation: ListView.Horizontal
        spacing: 8
        readonly property int pitch: 116
        activeFocusOnTab: true
        clip: true
        model: library
        keyNavigationEnabled: false
        boundsBehavior: Flickable.StopAtBounds
        function updateViewport() {
            const first = Math.floor((contentX - originX) / pitch)
            library.viewport(first, first + Math.ceil(width / pitch))
        }
        function scroll(delta) {
            contentX = originX + Math.max(0, Math.min(contentWidth - width, contentX - originX + delta))
        }
        onContentXChanged: updateViewport()
        onWidthChanged: updateViewport()
        onCountChanged: {
            currentIndex = -1
            positionViewAtBeginning()
            updateViewport()
        }
        Keys.onLeftPressed: library.select(library.current - 1)
        Keys.onRightPressed: library.select(library.current + 1)
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
                library.select(event.key === Qt.Key_Home ? 0 : count - 1)
                event.accepted = true
            }
        }
        onActiveFocusChanged: if (activeFocus) positionViewAtIndex(library.current, ListView.Contain)
        Connections {
            target: library
            function onChanged() {
                if (library.current >= 0)
                    strip.positionViewAtIndex(library.current, ListView.Contain)
            }
        }
        WheelHandler {
            onWheel: event => {
                if (event.angleDelta.y)
                    strip.scroll(-event.angleDelta.y)
                else
                    event.accepted = false
            }
        }
        delegate: Item {
            id: card
            required property int index
            required property string filePath
            required property string filename
            required property bool video
            required property string thumbnail
            required property bool unreadable
            readonly property bool chosen: index === library.current
            width: strip.pitch - strip.spacing
            height: strip.height
            Accessible.name: filename
            Accessible.role: Accessible.ListItem
            Accessible.selected: chosen
            Rectangle {
                anchors.fill: poster
                anchors.margins: -3
                color: "#242933"
                radius: 6
                border.width: 2
                border.color: card.chosen ? (strip.activeFocus ? "white" : palette.highlight)
                                         : hover.hovered ? "#677281" : "transparent"
            }
            Image {
                id: poster
                anchors.fill: parent
                anchors.margins: 3
                anchors.bottomMargin: 21
                source: card.thumbnail
                cache: false
                fillMode: Image.PreserveAspectCrop
                clip: true
            }
            Rectangle {
                anchors.top: poster.top
                anchors.right: poster.right
                anchors.margins: 3
                visible: picker.activePath === card.filePath
                color: "#ed14171c"
                radius: 4
                width: 46
                height: 17
                Caption {
                    anchors.centerIn: parent
                    color: palette.highlight
                    text: "Active"
                    font.pixelSize: 11
                }
            }
            Caption {
                visible: card.unreadable
                anchors.centerIn: poster
                text: "Unreadable"
            }
            Rectangle {
                visible: card.video && !card.unreadable
                anchors.left: poster.left
                anchors.bottom: poster.bottom
                anchors.margins: 3
                width: 18
                height: 16
                color: "#cc101318"
                radius: 4
                Image {
                    source: "icons/play.svg"
                    sourceSize: Qt.size(12, 12)
                    anchors.centerIn: parent
                }
            }
            Caption {
                width: parent.width
                anchors.bottom: parent.bottom
                elide: Text.ElideMiddle
                color: card.chosen ? palette.highlight : "#b9c1cf"
                text: card.filename
            }
            HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
            TapHandler {
                onTapped: {
                    library.select(card.index)
                    strip.forceActiveFocus(Qt.MouseFocusReason)
                }
            }
        }
    }
}
