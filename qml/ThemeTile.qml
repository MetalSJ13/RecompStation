import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A theme choice in Settings > Appearance, as in the mockup
// Themes-Appearance (user, 2026-12-30): the tile is drawn in the theme's own
// panel colour with its accent as a round swatch, its name and a short line
// about its mood. The theme in use has an accent border and "✓ In use"; the
// focused tile gets a light ring. Activating it applies the theme straight
// away; the preview pane beside follows the focused tile.
Button {
    id: tile

    property string themeId
    property string title
    property string description
    property bool inUse: false
    readonly property var colors: theme.paletteFor(themeId)

    activeFocusOnTab: true
    focusPolicy: Qt.StrongFocus
    // The focus ring is drawn inside the tile's own area, around a panel
    // inset by `ringSpace`, so the page's edges never clip it (user report).
    readonly property int ringSpace: 6
    implicitHeight: Math.max(92, content.implicitHeight + 28) + ringSpace * 2
    leftPadding: 16 + ringSpace
    rightPadding: 16 + ringSpace
    topPadding: 14 + ringSpace
    bottomPadding: 14 + ringSpace
    Accessible.name: title + (inUse ? ", in use" : "")

    background: Item {
        Rectangle {
            anchors.fill: parent
            radius: 14 + tile.ringSpace
            color: "transparent"
            border.width: 3
            border.color: theme.textPrimary
            visible: tile.activeFocus
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: tile.ringSpace
            radius: 14
            color: tile.hovered && !tile.activeFocus ? Qt.lighter(tile.colors.surface, 1.12)
                : tile.colors.surface
            // In Light the white tiles need a fine outline on the light page.
            border.width: tile.inUse ? 2 : theme.light ? 1 : 0
            border.color: tile.inUse ? theme.accent : theme.divider
        }
    }

    contentItem: RowLayout {
        id: content
        spacing: 12

        Rectangle {
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredWidth: 36
            Layout.preferredHeight: 36
            radius: 18
            color: tile.colors.accent
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.alignment: Qt.AlignVCenter
            spacing: 2
            Label {
                Layout.fillWidth: true
                // Room on the right for "✓ In use".
                Layout.rightMargin: tile.inUse ? inUseLabel.implicitWidth - 4 : 0
                text: tile.title
                color: theme.textPrimary
                font.pixelSize: 14 * theme.fontScale
                font.bold: true
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                text: tile.description
                color: tile.colors.textSecondary
                font.pixelSize: 11.5 * theme.fontScale
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
        }
    }

    Label {
        id: inUseLabel
        visible: tile.inUse
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.rightMargin: 10 + tile.ringSpace
        anchors.topMargin: 8 + tile.ringSpace
        text: "✓ In use"
        color: theme.accent
        font.pixelSize: 11 * theme.fontScale
        font.bold: true
    }
}
