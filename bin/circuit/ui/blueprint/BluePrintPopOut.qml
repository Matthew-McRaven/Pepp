pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.VectorImage
import CircuitDesign

Item {
    id: root
    anchors.margins: 0
    anchors.fill: parent

    //  Background grid dimensions
    property int rowGridHeight: 3
    property int colGridWidth: 5
    property string gateType: "qrc:/xor"

    BlueprintPinModel {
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
                            isActive: false//cols.index === 0 || (cols.index === 4 && rows.index === 1)

                            //  Only applies to top row
                            ignorePin: false //rows.index === 0 || (cols.index === 4 && rows.index === 1)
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
        z: 10
        Repeater {
            anchors.fill: parent
            model: pinModel

            MouseArea {
                id: ma
                required property int index

                height: root.height / (root.rowGridHeight * 4)
                width: root.width / root.colGridWidth
                onClicked: mouse => {
                    console.log("clicked index:", index);
                    const topHalf = mouse.y < height / 2;
                    //console.log(topHalf ? "Top" : "Bottom");

                    //   If use clicks on bottom half, they are clicking lower cell.
                    if (!topHalf)
                        index = index + 1;
                    console.log("adjusted index:", index);
                /*if (test.color === "black")
                        test.color = "red";
                    else
                        test.color = "black";*/
                //pinModel.setCurrentIndex = index;
                }
                Rectangle {
                    id: test
                    anchors.fill: parent
                    color: ma.index % 2 ? "green" : "blue"
                    opacity: .25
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
