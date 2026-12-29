pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.VectorImage
import "../pins" as Pins
import CircuitDesign

Item {
    id: root
    anchors.margins: 0
    anchors.fill: parent

    //  Background grid dimensions
    property int rowGridHeight: 3
    property int colGridWidth: 5
    property string gateType: "qrc:/xor"

    Pins.BlueprintPinModel {
        id: pinModel
    }

    Rectangle {
        anchors.fill: root
        color: "transparent"

        clip: true
        border.color: "cornflowerblue"

        Column {
            id: gridCol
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
                    }   //  Repeater
                }   //  Row
            }   //  Repeater
        }   //  Column
    }

    //  Mouse area overlay
    Column {
        id: mouseArea
        spacing: 0
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        width: root.width / root.colGridWidth
        Repeater {
            anchors.fill: parent
            model: pinModel

            MouseArea {
                required property int index
                onClicked: {
                    console.log("clicked index:", index);
                    //pinModel.setCurrentIndex = index;
                }
            }   //  Repeater
        }   //  Column
    }

    //  Leave last so that grid and lines are under image.
    VectorImage {
        id: image

        //z: -1 //  For gridlines to appear above image
        anchors.fill: parent
        anchors.margins: 0

        source: root.gateType //"qrc:/xor"
        //fillMode: Image.PreserveAspectFit
        preferredRendererType: VectorImage.CurveRenderer
    }
}   //  Item
