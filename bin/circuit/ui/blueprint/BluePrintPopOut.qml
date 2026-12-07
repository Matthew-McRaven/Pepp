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
        color: "transparent"

        clip: true
        border.color: "cornflowerblue"

        //anchors.topMargin: 7
        //anchors.bottomMargin: 7

        Column {
            spacing: 0
            anchors.top: parent.top
            anchors.left: parent.left
            Repeater {
                id: rows
                anchors.fill: parent
                model: 3
                Row {
                    spacing: 0
                    Repeater {
                        id: cols
                        model: 6

                        PinGridLines {
                            required property int index

                            height: root.height / 3
                            width: root.width / 6
                            isActive: index === 0 || index === 5
                        }
                    }
                }
            }
        }   //  contentItem
    }

    VectorImage {
        id: image

        //z: -1 //  For gridlines to appear above image
        anchors.fill: parent
        anchors.margins: 0
        //anchors.topMargin: 7
        //anchors.bottomMargin: 7

        source: "qrc:/or"
        fillMode: Image.PreserveAspectFit
        preferredRendererType: VectorImage.CurveRenderer
    }
    //}   //  Pane
}   //  Item
