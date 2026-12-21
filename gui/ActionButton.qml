import QtQuick
import QtQuick.Controls

Button {
    id: button
    property string symbol
    property string hint: text
    property bool primary: false
    property bool quiet: false
    property bool compact: false

    Accessible.name: text || hint
    display: text ? AbstractButton.TextBesideIcon : AbstractButton.IconOnly
    icon.source: symbol ? "icons/" + symbol + ".svg" : ""
    icon.width: 16
    icon.height: 16
    icon.color: palette.buttonText
    palette.buttonText: primary && enabled ? "#23170f" : checked ? "#ffa86b" : "#edf0f4"
    opacity: enabled ? 1 : primary ? 0.78 : 0.51
    font.weight: Font.Medium
    spacing: 6
    horizontalPadding: text ? 11 : 6
    implicitHeight: compact ? 26 : 34
    implicitWidth: text ? implicitContentWidth + 2 * horizontalPadding : implicitHeight
    ToolTip.visible: hovered && hint !== ""
    ToolTip.delay: 550
    ToolTip.text: hint
    background: Rectangle {
        radius: 7
        color: button.primary && button.enabled
               ? button.down ? "#ed904f" : button.hovered ? "#ffbb8a" : button.palette.highlight
               : button.checked ? "#3c2e24" : button.down ? "#383e49"
               : button.hovered ? "#2e343e" : button.quiet ? "transparent" : "#222730"
        border.width: button.visualFocus ? 2 : 1
        border.color: button.visualFocus ? (button.primary ? "white" : button.palette.highlight)
                      : button.checked ? "#805138" : button.quiet || (button.primary && button.enabled)
                      ? "transparent" : "#373e49"
    }
}
