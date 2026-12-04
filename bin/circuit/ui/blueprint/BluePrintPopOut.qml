pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.VectorImage

Item {
    id: root
    anchors.margins: 0
    anchors.fill: parent

    Rectangle {
        anchors.fill: root
        color: "transparent" //#f0f0f0"

        clip: true
        border.color: "cornflowerblue"

        Column {
            spacing: 0
            anchors.fill: parent

            Repeater {
                id: columns
                anchors.fill: parent
                model: 6
                Row {
                    spacing: 0
                    Repeater {
                        id: rows
                        model: 8
                        PinGridLines {}
                    }
                }
            }
        }   //  contentItem
    }

    VectorImage {
        id: image

        z: -1
        anchors.fill: parent
        anchors.margins: 0

        source: "qrc:/or"
        fillMode: Image.PreserveAspectFit
        preferredRendererType: VectorImage.CurveRenderer
    }
    //}   //  Pane
}   //  Item
