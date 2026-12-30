pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.VectorImage
import CircuitDesign

Item {
    id: root
    anchors.margins: 0
    anchors.fill: parent

    //  Background grid dimensions
    property int rowGridHeight: 3 * 4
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
                //model: root.rowGridHeight
                model: pinModel
                Row {
                    id: rows
                    required property int index
                    required property bool hasPin
                    required property bool hovered

                    spacing: 0
                    Repeater {
                        model: root.colGridWidth

                        PinGridLines {
                            id: cols
                            required property int index

                            //  Only first column has pins (for now).
                            rowClicked: cols.index === 0 ? rows.hasPin : false
                            rowHovered: cols.index === 0 ? rows.hovered : false

                            height: root.height / (root.rowGridHeight)
                            width: root.width / root.colGridWidth
                            mainGridLine: ((rows.index + 1) % 4) == 0
                            //  Applies to first and last column. Note, output has limited pin lines
                            isActive: cols.index === 0 //|| (cols.index === 4 && rows.index === 1)

                            //  Only applies to top row
                            ignorePin: rows.index === 0 //|| (cols.index === 4 && rows.index === 1)
                        }
                    }   //  Repeater
                }   //  Row
            }   //  Repeater
        }   //  Column
    }

    //  Mouse area overlay
    Column {
        //id: mouseArea
        spacing: 0
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        width: root.width / root.colGridWidth
        //z: 10
        Repeater {
            anchors.fill: parent
            model: pinModel

            Item {
                id: wrap
                required property int index
                required property bool hasPin

                height: root.height / root.rowGridHeight
                width: root.width / root.colGridWidth
                MouseArea {

                    anchors.fill: parent
                    hoverEnabled: true
                    z: 10

                    onClicked: mouse => {
                        //console.log("Adjusted index:", adjIndex);
                        pinModel.toggleSelected(adjustedIndex(mouse.y));
                    //console.log("Rows", pinModel.rowCount());
                    }

                    onPositionChanged: mouse => {
                        if (containsMouse) {
                            //console.log("Before OnEntered:", pinModel.currentIndex, "mouse.y", mouse.y);
                            pinModel.currentIndex = pinModel.index(adjustedIndex(mouse.y), 0);
                            //console.log("After OnEntered:", pinModel.currentIndex);
                        }
                    }

                    onExited: {
                        //console.log("Before OnExited:", pinModel.currentIndex);
                        pinModel.clearSelected();
                        //console.log("After OnExited:", pinModel.currentIndex);
                    }

                    //  Centralize upper/lower click calculation
                    function adjustedIndex(y) {
                        const topHalf = y < height / 2;
                        console.log("clicked index:", wrap.index);
                        //console.log(topHalf ? "Top" : "Bottom");

                        //   Adjust copy of index. Adjusting index directly
                        //   causes other index based behaviors to fail
                        let adjIndex = wrap.index;

                        //   If use clicks on bottom half, they are clicking lower cell.
                        if (wrap.index === 0) {
                            // Ignore adustment
                        } else
                        //    Always treat last row as click on top
                        if (wrap.index === pinModel.rowCount() - 1) {
                            adjIndex = adjIndex - 1;
                            //  Click on top have treated as click on top line.
                            //  by default, clicks are treated as related to bottom line.
                        } else if (topHalf) {
                            adjIndex = adjIndex - 1;
                        }

                        return adjIndex;
                    }
                }
                /*Rectangle { //  For testing only
                    anchors.fill: parent
                    //color: wrap.hasPin ? "green" : "red"
                    //opacity: .25
                }*/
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
