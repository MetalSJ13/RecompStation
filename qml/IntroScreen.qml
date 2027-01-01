import QtQuick

// The intro screen (mockup Intro-Screen, option A, user 2027-01-01): covers
// the whole window while the Library loads its games and the covers on
// screen, so nobody sees empty views and wonders where their games went.
// The logo builds itself: its trail of pixels flies in and joins the d-pad,
// then a progress bar and one plain line say what is happening. Main.qml
// drives `stage`, `progress` and `finish()`.
//
// The motion uses Animators (x, y, opacity, scale), which run on the render
// thread, so it keeps moving while the app is busy building the Library.
Item {
    id: intro

    property QtObject themeTokens: null
    property bool reducedMotion: false
    // "library", "games" or "covers"; "" before anything starts.
    property string stage: "library"
    property int gameCount: 0
    property real progress: 0
    // Main.qml shows the progress and status once the logo has built itself.
    property bool statusShown: false
    // Set by Main.qml once the window is really on screen, so the logo's
    // build plays where it can be seen, start to finish.
    property bool started: false
    // How long the logo takes to build itself (the last pixel lands at about
    // 0.99 s), plus a moment to see it whole before anything else appears.
    readonly property int buildDuration: reducedMotion ? 0 : 1740
    readonly property bool finished: state === "done"

    anchors.fill: parent
    z: 10000
    visible: opacity > 0

    readonly property string statusText: stage === "games"
        ? (gameCount === 1 ? "Loading your game…" : "Loading your " + gameCount + " games…")
        : stage === "covers" ? "Getting the covers ready…"
        : "Loading your library…"

    function finish() {
        if (state === "done")
            return
        state = "done"
        // Not shown (first-time setup): nothing to fade.
        if (opacity > 0)
            fadeOut.start()
    }

    // Clicks and the wheel stay off the Library underneath.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: function(wheel) { wheel.accepted = true }
    }

    RetroBackground {
        anchors.fill: parent
        pattern: "gradient"
        accent: intro.themeTokens ? intro.themeTokens.accent : "#55a8f5"
        topColor: intro.themeTokens ? intro.themeTokens.backgroundTop : "#172b40"
        midColor: intro.themeTokens ? Qt.lighter(intro.themeTokens.windowBackground, 1.12) : "#121b28"
        bottomColor: intro.themeTokens ? intro.themeTokens.backgroundBottom : "#0b111b"
    }

    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -Math.round(intro.height * 0.03)
        spacing: 0

        // The mark, drawn in the logo's own 64-unit grid.
        Item {
            id: markBox
            anchors.horizontalCenter: parent.horizontalCenter
            readonly property real size: Math.round(Math.max(120, Math.min(200, intro.height * 0.17)))
            readonly property real unit: size / 64
            width: size
            height: size

            Image {
                id: dpad
                anchors.fill: parent
                source: "qrc:/qt/qml/RecompStation/assets/logo/recompstation-dpad.svg"
                sourceSize: Qt.size(markBox.size * 2, markBox.size * 2)
                smooth: true
                opacity: intro.reducedMotion ? 1 : 0
                scale: intro.reducedMotion ? 1 : 0.86
            }

            // The pixel trail: x, y, size and opacity from the logo's SVG.
            Repeater {
                id: trail
                model: [
                    [16.5, 24, 7.5, 1], [16.5, 32.5, 7.5, 1],
                    [9.5, 25, 5.5, 0.8], [9.5, 33.5, 5.5, 0.8],
                    [4, 26.5, 4, 0.55], [4, 33.5, 4, 0.4], [0, 30, 2.8, 0.3]
                ]
                delegate: Rectangle {
                    id: pixel
                    required property var modelData
                    required property int index
                    readonly property real homeX: modelData[0] * markBox.unit
                    readonly property real homeY: modelData[1] * markBox.unit
                    readonly property real homeOpacity: modelData[3]
                    // Where it starts: far to the left, scattered up and down.
                    readonly property real startX: homeX - markBox.size * (1.6 + index * 0.35)
                    readonly property real startY: homeY + ((index % 3) - 1) * markBox.unit * (9 + index * 4)
                    width: modelData[2] * markBox.unit
                    height: width
                    radius: width * 0.16
                    color: "#55a8f5"
                    x: intro.reducedMotion ? homeX : startX
                    y: intro.reducedMotion ? homeY : startY
                    opacity: intro.reducedMotion ? homeOpacity : 0

                    // Fly in, the nearest pixels first.
                    ParallelAnimation {
                        id: flyIn
                        XAnimator {
                            target: pixel; from: pixel.startX; to: pixel.homeX
                            duration: 620; easing.type: Easing.OutCubic
                        }
                        YAnimator {
                            target: pixel; from: pixel.startY; to: pixel.homeY
                            duration: 620; easing.type: Easing.OutCubic
                        }
                        OpacityAnimator {
                            target: pixel; from: 0; to: pixel.homeOpacity
                            duration: 380
                        }
                    }
                    // Then a gentle shimmer along the trail while loading, so
                    // the screen shows it is still working.
                    SequentialAnimation {
                        id: shimmer
                        loops: Animation.Infinite
                        PauseAnimation { duration: pixel.index * 90 }
                        OpacityAnimator {
                            target: pixel; from: pixel.homeOpacity; to: pixel.homeOpacity * 0.35
                            duration: 420; easing.type: Easing.InOutSine
                        }
                        OpacityAnimator {
                            target: pixel; from: pixel.homeOpacity * 0.35; to: pixel.homeOpacity
                            duration: 420; easing.type: Easing.InOutSine
                        }
                        PauseAnimation { duration: (6 - pixel.index) * 90 + 500 }
                    }
                    Timer {
                        running: intro.started && !intro.reducedMotion
                        interval: 20 + pixel.index * 55
                        onTriggered: flyIn.start()
                    }
                    Timer {
                        running: intro.started && !intro.reducedMotion && !intro.finished
                        interval: 1440
                        onTriggered: shimmer.start()
                    }
                    Connections {
                        target: intro
                        function onFinishedChanged() {
                            if (intro.finished)
                                shimmer.stop()
                        }
                    }
                }
            }

            // The d-pad appears as the first pixels arrive.
            ParallelAnimation {
                id: dpadIn
                OpacityAnimator { target: dpad; from: 0; to: 1; duration: 420; easing.type: Easing.OutCubic }
                ScaleAnimator { target: dpad; from: 0.86; to: 1; duration: 520; easing.type: Easing.OutBack }
            }
            Timer {
                running: intro.started && !intro.reducedMotion
                interval: 270
                onTriggered: dpadIn.start()
            }
        }

        Text {
            id: wordmark
            anchors.horizontalCenter: parent.horizontalCenter
            topPadding: Math.round(markBox.size * 0.10)
            text: "RecompStation"
            color: intro.themeTokens ? intro.themeTokens.textPrimary : "#f4f5fb"
            font.pixelSize: Math.round(markBox.size * 0.2)
            font.bold: true
            // Drawn (unseen) from the start, so its letters are ready before
            // it fades in instead of being prepared mid-animation.
            opacity: intro.reducedMotion ? 1 : 0.001
            OpacityAnimator {
                id: wordmarkIn
                target: wordmark; from: 0.001; to: 1; duration: 420
            }
            Timer {
                running: intro.started && !intro.reducedMotion
                interval: 540
                onTriggered: wordmarkIn.start()
            }
        }

        // Progress and what is happening, once the logo has built itself.
        Item {
            id: statusBlock
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.round(markBox.size * 1.5)
            height: statusColumn.height + Math.round(markBox.size * 0.14)
            // Drawn (unseen) from the start, as the name is.
            opacity: 0.001
            OpacityAnimator {
                id: statusIn
                target: statusBlock; from: 0.001; to: 1
                duration: intro.reducedMotion ? 0 : 360
            }
            Connections {
                target: intro
                function onStatusShownChanged() {
                    if (intro.statusShown)
                        statusIn.start()
                }
            }

            Column {
                id: statusColumn
                y: Math.round(markBox.size * 0.14)
                width: parent.width
                spacing: 12

                Rectangle {
                    width: parent.width
                    height: 4
                    radius: 2
                    color: intro.themeTokens
                        ? Qt.rgba(intro.themeTokens.textPrimary.r, intro.themeTokens.textPrimary.g,
                                  intro.themeTokens.textPrimary.b, 0.12)
                        : Qt.rgba(1, 1, 1, 0.12)
                    Rectangle {
                        height: parent.height
                        radius: parent.radius
                        width: Math.max(parent.height, parent.width * Math.max(0, Math.min(1, intro.progress)))
                        color: intro.themeTokens ? intro.themeTokens.accent : "#55a8f5"
                        Behavior on width {
                            enabled: !intro.reducedMotion
                            NumberAnimation { duration: 320; easing.type: Easing.OutCubic }
                        }
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: intro.statusText
                    color: intro.themeTokens ? intro.themeTokens.textSecondary : "#b5bbcd"
                    font.pixelSize: Math.round(14 * (intro.themeTokens ? intro.themeTokens.fontScale : 1))
                }
            }
        }
    }

    OpacityAnimator {
        id: fadeOut
        target: intro
        from: 1
        to: 0
        duration: intro.reducedMotion ? 0 : 520
        easing.type: Easing.InOutCubic
    }
}
