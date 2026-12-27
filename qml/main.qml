// SPDX-License-Identifier: MIT
// Jelly. Qt 5.1: QtQuick 2.0 and ES5 only; no QtQuick.Controls.
import QtQuick 2.0

Item {
    id: root
    width: 768
    height: 1024

    // Set by the kit's host.
    property int placeX: 0
    property int placeY: 0
    property int placeWidth: 0
    property int placeHeight: 0
    property int banner: 0
    property int full: 0

    // Set by host/jelly.c. nativeReady stays zero in the PC-only page test.
    property int fps: 0
    property int triangles: 0
    property int nativeReady: 0
    property string status: "waiting for GLES 2"
    property int look: 0
    property var lookNames: ["Jelly", "Soap bubble", "Liquid metal", "Stress map"]

    // The native viewport and this area use the same margins as host/jelly.c.
    property int jellyTop: root.full ? 92 : 76
    property int jellyBottom: root.full ? 104 : 88
    property int jellyX: root.placeX
    property int jellyY: root.placeY + root.jellyTop
    property int jellyWidth: root.placeWidth
    property int jellyHeight: Math.max(0, root.placeHeight - root.jellyTop - root.jellyBottom)

    property int quality: 0
    property var qualityNames: ["full quality", "plain edges", "fewer bubbles", "smaller picture"]

    signal wantsFullScreen()
    signal nextLook()
    // Absolute screen coordinates; action 1 press, 2 drag, 0 release.
    signal touched(int action, int x, int y)

    Rectangle {
        x: root.placeX
        y: root.placeY - root.banner
        width: root.placeWidth
        height: root.banner
        visible: root.banner > 0
        color: "#101820"
        Image { id: logo; x: 26; anchors.verticalCenter: parent.verticalCenter; source: "logo.png" }
        Text {
            anchors.left: logo.right
            anchors.leftMargin: 20
            anchors.verticalCenter: parent.verticalCenter
            text: "Jelly"
            color: "#ffffff"
            font.pixelSize: 44
        }
        Text {
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.verticalCenter: parent.verticalCenter
            text: "beta"
            color: "#8fb7c4"
            font.pixelSize: 22
        }
    }

    Rectangle {
        x: root.placeX
        y: root.placeY
        width: root.placeWidth
        height: root.placeHeight
        color: "#101820"
        clip: true
    }

    Text {
        x: root.placeX + 24
        y: root.placeY + 12
        width: Math.max(0, root.placeWidth - 280)
        text: root.nativeReady ? root.lookNames[root.look] : "Jelly"
        color: "#ffffff"
        font.pixelSize: 30
        elide: Text.ElideRight
    }
    Text {
        x: root.placeX + 24
        y: root.placeY + 50
        width: Math.max(0, root.placeWidth - 280)
        text: root.status
        color: "#8fa3ad"
        font.pixelSize: 19
        elide: Text.ElideRight
    }
    Button {
        objectName: "nextLook"
        x: root.placeX + root.placeWidth - 240
        y: root.placeY + 10
        width: 220
        height: 60
        visible: root.nativeReady !== 0
        label: "Next look"
        pixels: 24
        base: "#2a3640"
        onTapped: root.nextLook()
    }

    Item {
        id: jellyArea
        x: root.jellyX
        y: root.jellyY
        width: root.jellyWidth
        height: root.jellyHeight
        visible: width > 0 && height > 0

        Rectangle { anchors.fill: parent; color: "#101820" }

        Item {
            id: fallback
            objectName: "fallback"
            anchors.fill: parent
            visible: root.nativeReady === 0
            Rectangle {
                anchors.centerIn: parent
                width: Math.max(1, Math.min(parent.width, parent.height) * 0.60)
                height: width * 0.82
                radius: width / 2
                color: "#b3203c"
                opacity: 0.88
                Rectangle {
                    x: parent.width * 0.18
                    y: parent.height * 0.12
                    width: parent.width * 0.22
                    height: parent.height * 0.30
                    radius: width / 2
                    color: "#ffd9dc"
                    opacity: 0.48
                    rotation: 28
                }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                text: "No picture: OpenGL ES 2 did not start"
                color: "#8fb7c4"
                font.pixelSize: 18
            }
        }

        MouseArea {
            id: touchArea
            objectName: "jellyTouch"
            anchors.fill: parent
            onPressed: root.touched(1, root.jellyX + mouse.x, root.jellyY + mouse.y)
            onPositionChanged: if (pressed) root.touched(2, root.jellyX + mouse.x, root.jellyY + mouse.y)
            onReleased: root.touched(0, root.jellyX + mouse.x, root.jellyY + mouse.y)
            // the unit took the finger away (another view came): let go, or the jelly stays held
            onCanceled: root.touched(0, root.jellyX, root.jellyY)
        }
    }

    Text {
        x: root.placeX + 24
        y: root.placeY + root.placeHeight - 68
        width: Math.max(0, root.placeWidth - (root.full ? 48 : 280))
        text: "Not for use while driving"
        color: "#8fa3ad"
        font.pixelSize: 20
        elide: Text.ElideRight
    }
    Text {
        x: root.placeX + 24
        y: root.placeY + root.placeHeight - 38
        width: Math.max(0, root.placeWidth - (root.full ? 48 : 280))
        text: root.fps + " fps  |  " + root.qualityNames[root.quality]
        color: "#5f727c"
        font.pixelSize: 17
        elide: Text.ElideRight
    }
    Button {
        objectName: "fullScreen"
        x: root.placeX + root.placeWidth - 240
        y: root.placeY + root.placeHeight - 78
        width: 220
        height: 64
        visible: !root.full
        label: "Full screen"
        pixels: 24
        base: "#2a3640"
        onTapped: root.wantsFullScreen()
    }
}
