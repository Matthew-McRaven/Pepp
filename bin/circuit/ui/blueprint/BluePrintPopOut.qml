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

        Column {
            spacing: 0
            anchors.top: parent.top
            anchors.left: parent.left
            Repeater {
                anchors.fill: parent
                model: 3
                Row {
                    id: rows
                    required property int index
                    spacing: 0
                    Repeater {
                        id: cols
                        model: 6

                        PinGridLines {
                            id: pins
                            required property int index

                            height: root.height / 3
                            width: root.width / 6
                            //  Applies to first and last column. Note, output has limited pin lines
                            isActive: pins.index === 0 || (pins.index === 5 && rows.index === 1)

                            //  Only applies to top row
                            ignorePin: rows.index === 0 || (pins.index === 5 && rows.index === 1)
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

        source: "qrc:/or"
        fillMode: Image.PreserveAspectFit
        preferredRendererType: VectorImage.CurveRenderer
    }
}   //  Item
