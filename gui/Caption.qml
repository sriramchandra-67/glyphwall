import QtQuick
import QtQuick.Controls

Label {
    property string hint: text
    textFormat: Text.PlainText
    font.pixelSize: 12
    color: "#abb4c3"
    elide: Text.ElideRight
    verticalAlignment: Text.AlignVCenter
    HoverHandler { id: hover }
    ToolTip.visible: hover.hovered && (truncated || hint !== text) && hint !== ""
    ToolTip.delay: 400
    ToolTip.text: hint.replace(/&/g, "&amp;").replace(/</g, "&lt;")
}
