import QtQuick
import QtQuick.Effects

// A screenshot thumbnail in its frame, shared by Game Details and the List
// preview (user, 2026-12-31): a 6 px brushed-silver mat, the same in Dark
// and Light and with every accent (mockup Details-Screenshot-Frame-Colour),
// a polished top edge, rounded screenshot corners with a fine dark line, a
// light shadow, and on focus an accent ring with a 2 px gap, a soft accent
// glow and a 3 px lift. The ring and the lift stay inside this item, so a
// page's edge never clips them. Size the item for the frame plus
// ringSpace * 2 across and ringSpace * 2 + lift down.
Item {
    id: root

    property string source: ""
    property bool focused: false
    property bool hovered: false
    // The screenshot a header is showing (List preview): a faint light ring.
    property bool current: false
    readonly property int ringSpace: 5
    readonly property int lift: 3

    Item {
        id: shotCard
        x: 0
        y: root.lift
        width: parent.width
        height: parent.height - root.lift
        transform: Translate {
            y: root.focused ? -root.lift : 0
            Behavior on y {
                enabled: !settingsManager.reducedMotion
                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
            }
        }

        Rectangle {
            id: shotFrameShadowSource
            anchors.fill: shotFrame
            radius: shotFrame.radius
            color: "black"
            visible: false
        }
        MultiEffect {
            source: shotFrameShadowSource
            anchors.fill: shotFrameShadowSource
            shadowEnabled: true
            shadowColor: Qt.rgba(theme.coverShadow.r, theme.coverShadow.g,
                                 theme.coverShadow.b, theme.coverShadow.a * 0.6)
            shadowBlur: 0.6
            blurMax: 20
            shadowVerticalOffset: 6
            autoPaddingEnabled: true
        }
        // Focus: an accent ring with a 2 px gap around the frame,
        // and a soft glow in the accent.
        Rectangle {
            id: shotFocusRing
            anchors.fill: parent
            radius: shotFrame.radius + root.ringSpace
            color: "transparent"
            border.width: 3
            border.color: theme.accent
            visible: root.focused
            layer.enabled: visible
            layer.effect: MultiEffect {
                shadowEnabled: true
                shadowColor: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.6)
                shadowBlur: 0.8
                blurMax: 24
                shadowHorizontalOffset: 0
                shadowVerticalOffset: 0
                autoPaddingEnabled: true
            }
        }
        // Brushed silver, the same in Dark and Light and with every
        // accent, so it never blends with the page (mockup
        // Details-Screenshot-Frame-Colour, option A, user 2026-12-31).
        Rectangle {
            id: shotFrame
            anchors.fill: parent
            anchors.margins: root.ringSpace
            radius: 12
            gradient: Gradient {
                GradientStop { position: 0.0; color: root.hovered ? "#ffffff" : "#f3f4f6" }
                GradientStop { position: 0.45; color: "#c9cdd3" }
                GradientStop { position: 0.7; color: "#e6e8eb" }
                GradientStop { position: 1.0; color: "#a9afb8" }
            }
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, 0.18)
            // The polish along the top edge.
            Rectangle {
                x: parent.radius
                y: 1
                width: parent.width - parent.radius * 2
                height: 1
                color: Qt.rgba(1, 1, 1, 0.6)
            }

            Item {
                id: shotScreen
                anchors.fill: parent
                anchors.margins: 6
                Rectangle {
                    id: shotCorners
                    anchors.fill: parent
                    radius: 7
                    visible: false
                    layer.enabled: true
                }
                Image {
                    anchors.fill: parent
                    source: root.source
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: true
                    layer.enabled: true
                    layer.effect: MultiEffect {
                        maskEnabled: true
                        maskSource: shotCorners
                    }
                }
                // A fine dark line where the screenshot meets the metal.
                Rectangle {
                    anchors.fill: parent
                    radius: 7
                    color: "transparent"
                    border.width: 1
                    border.color: Qt.rgba(0, 0, 0, 0.25)
                }
            }
        }
    }

    // Not focused, but the one shown above (List preview).
    Rectangle {
        anchors.fill: parent
        anchors.topMargin: root.lift
        radius: 12 + root.ringSpace
        color: "transparent"
        border.width: 2
        border.color: Qt.rgba(theme.textPrimary.r, theme.textPrimary.g, theme.textPrimary.b, 0.45)
        visible: root.current && !root.focused
    }
}
