import QtQuick
import QtQuick.Shapes

import org.streetpea.chiaking

// The mirror of the home page, with an account standing on it
Rectangle {
    id: stage
    property string name: ""
    property url picture
    property bool inUse: false
    property bool attention: false
    readonly property color stateColor: attention ? Theme.rest : (inUse ? Theme.light : Theme.off)
    readonly property real horizonY: Math.round(height * 0.74)
    readonly property real avatarSize: Math.max(0, Math.min(168, horizonY - 28))

    radius: Theme.surfaceRadius
    color: Theme.panel
    clip: true

    Shape {
        anchors.fill: parent
        opacity: stage.inUse || stage.attention ? 1.0 : 0.4
        ShapePath {
            strokeWidth: 0
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: stage.width / 2
                centerY: stage.horizonY
                focalX: centerX
                focalY: centerY
                centerRadius: Math.max(stage.width * 0.36, 200)
                GradientStop { position: 0.0; color: Qt.alpha(stage.stateColor, 0.30) }
                GradientStop { position: 0.55; color: Qt.alpha(stage.stateColor, 0.07) }
                GradientStop { position: 1.0; color: "transparent" }
            }
            PathRectangle {
                width: stage.width
                height: stage.horizonY
            }
        }
    }

    AccountAvatar {
        anchors.horizontalCenter: parent.horizontalCenter
        y: stage.horizonY - height - 10
        width: stage.avatarSize
        height: stage.avatarSize
        name: stage.name
        picture: stage.picture
        connected: stage.inUse
        attention: stage.attention
    }

    // Reflection, fading into the floor
    Item {
        anchors {
            left: parent.left
            right: parent.right
        }
        y: stage.horizonY + 3
        height: stage.height - y
        clip: true

        AccountAvatar {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 7
            width: stage.avatarSize
            height: stage.avatarSize
            name: stage.name
            picture: stage.picture
            connected: stage.inUse
            attention: stage.attention
            opacity: 0.25
            transform: Scale {
                origin.y: stage.avatarSize / 2
                yScale: -1
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: stage.radius
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.alpha(Theme.panel, 0.0) }
                GradientStop { position: 0.85; color: Theme.panel }
            }
        }
    }

    // The horizon
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: stage.horizonY
        width: parent.width * 0.86
        height: 3
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "transparent" }
            GradientStop { position: 0.3; color: stage.stateColor }
            GradientStop { position: 0.7; color: stage.stateColor }
            GradientStop { position: 1.0; color: "transparent" }
        }
    }
}
