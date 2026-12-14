pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.VectorImage

Item {
    id: root
    anchors.margins: 0
    anchors.fill: parent

    //  Background grid dimensions
    property int rowGridHeight: 3
    property int colGridWidth: 5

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
                model: root.rowGridHeight
                Row {
                    id: rows
                    required property int index
                    spacing: 0
                    Repeater {
                        model: root.colGridWidth

                        PinGridLines {
                            id: cols
                            required property int index

                            height: root.height / root.rowGridHeight
                            width: root.width / root.colGridWidth
                            //  Applies to first and last column. Note, output has limited pin lines
                            isActive: cols.index === 0 || (cols.index === 4 && rows.index === 1)

                            //  Only applies to top row
                            ignorePin: rows.index === 0 || (cols.index === 4 && rows.index === 1)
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
        //fillMode: Image.PreserveAspectFit
        preferredRendererType: VectorImage.CurveRenderer
    }
}   //  Item
