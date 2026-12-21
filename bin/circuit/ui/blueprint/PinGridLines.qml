pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes

Shape {
    id: root
    implicitWidth: 100
    implicitHeight: 100

    //  Pin indicators
    property bool row1Clicked: false
    property bool row2Clicked: false
    property bool row3Clicked: false
    property bool row4Clicked: false
    property bool isActive: false
    property bool row1Hovered: false
    property bool row2Hovered: false
    property bool row3Hovered: false
    property bool row4Hovered: false

    /*  Pins cannot be set at very top or bottom (corners) of gate. It is ambigious which
        side the pin relates too. If pins must be in these locations, remove logic related
        to ignorePin, and add logic to trigger bottom edge line. There is no mouse area for
        very bottom row since mouse areas are shifted up to be centered on line coordiate.
    */
    property bool ignorePin: false

    //  Grid properties
    property color lineColor: "cornflowerblue" // "gainsboro", "cornflowerblue", "blue"
    property color subLineColor: "skyblue" // "gainsboro", "cornflowerblue", "blue"
    property var strokeStyle: ShapePath.SolidLine
    property var subStrokeStyle: ShapePath.DashLine // ShapePath.SolidLine
    property var dashPattern: [1, 5] // [ 1, 3 ], [1, 6]

    property int pinWidth: 9
    property color selectedlineColor: "black"
    property color hoverlineColor: "silver"

    //  Vertical lines
    ShapePath {
        strokeWidth: 1
        strokeColor: root.lineColor
        strokeStyle: root.strokeStyle
        dashPattern: root.dashPattern
        startX: 0
        startY: 0
        PathLine {
            x: 0
            y: root.height          // 100
        }
    }
    ShapePath {
        strokeWidth: 1
        strokeColor: root.subLineColor
        strokeStyle: root.subStrokeStyle
        dashPattern: root.dashPattern
        startX: root.width / 4      // 25
        startY: 0
        PathLine {
            x: root.width / 4       // 25
            y: root.height          // 100
        }
    }
    ShapePath {
        strokeWidth: 1
        strokeColor: root.subLineColor
        strokeStyle: root.subStrokeStyle
        dashPattern: root.dashPattern
        startX: root.width / 2      // 50
        startY: 0
        PathLine {
            x: root.width / 2       // 50
            y: root.height          // 100
        }
    }
    ShapePath {
        strokeWidth: 1
        strokeColor: root.subLineColor
        strokeStyle: root.subStrokeStyle
        dashPattern: root.dashPattern
        startX: root.width * .75    // 75
        startY: 0
        PathLine {
            x: root.width * .75     // 75
            y: root.height          // 100
        }
    }
    //  Horizontal lines
    ShapePath {
        id: r0
        strokeWidth: (root.row1Clicked || root.row1Hovered) ? root.pinWidth : 1
        strokeColor: (root.row1Clicked && root.row1Hovered) ? root.lineColor : root.row1Hovered ? root.hoverlineColor : root.row1Clicked ? root.selectedlineColor : root.lineColor
        strokeStyle: (root.row1Clicked || root.row1Hovered) ? ShapePath.SolidLine : root.strokeStyle
        capStyle: ShapePath.FlatCap
        startX: 0
        startY: 0
        PathLine {
            x: root.width       // 100
            y: 0
        }
    }
    ShapePath {
        id: r1
        strokeWidth: (root.row2Clicked || root.row2Hovered) ? root.pinWidth : 1
        strokeColor: (root.row2Clicked && root.row2Hovered) ? root.lineColor : root.row2Hovered ? root.hoverlineColor : root.row2Clicked ? root.selectedlineColor : root.subLineColor
        strokeStyle: (root.row2Clicked || root.row2Hovered) ? ShapePath.SolidLine : root.subStrokeStyle
        dashPattern: root.dashPattern
        capStyle: ShapePath.FlatCap
        startX: 0
        startY: root.height / 4 // 25
        PathLine {
            x: root.width       // 100
            y: root.height / 4  // 25
        }
    }
    ShapePath {
        id: r2
        strokeWidth: (root.row3Clicked || root.row3Hovered) ? root.pinWidth : 1
        strokeColor: (root.row3Clicked && root.row3Hovered) ? root.lineColor : root.row3Hovered ? root.hoverlineColor : root.row3Clicked ? root.selectedlineColor : root.subLineColor
        strokeStyle: (root.row3Clicked || root.row3Hovered) ? ShapePath.SolidLine : root.subStrokeStyle
        dashPattern: root.dashPattern
        capStyle: ShapePath.FlatCap
        startX: 0
        startY: root.height / 2 // 50
        PathLine {
            x: root.width       // 100
            y: root.height / 2  // 50
        }
    }
    ShapePath {
        id: r3
        strokeWidth: (root.row4Clicked || root.row4Hovered) ? root.pinWidth : 1
        strokeColor: (root.row4Clicked && root.row4Hovered) ? root.lineColor : root.row4Hovered ? root.hoverlineColor : root.row4Clicked ? root.selectedlineColor : root.subLineColor
        strokeStyle: (root.row4Clicked || root.row4Hovered) ? ShapePath.SolidLine : root.subStrokeStyle
        dashPattern: root.dashPattern
        capStyle: ShapePath.FlatCap
        startX: 0
        startY: root.height * .75   // 75
        PathLine {
            x: root.width           // 100
            y: root.height * .75    // 75
        }
    }

    //  Mouse areas
    MouseArea {
        id: m1
        enabled: root.isActive && !root.ignorePin

        height: root.height / 4

        y: parent.y - m1.height / 2
        anchors.left: parent.left
        anchors.right: parent.right

        hoverEnabled: true
        onEntered: {
            root.row1Hovered = true;
        }
        onExited: {
            root.row1Hovered = false;
        }

        onClicked: {
            root.row1Clicked = !root.row1Clicked;
        }
    }
    MouseArea {
        id: m2
        enabled: root.isActive

        height: root.height / 4

        anchors.top: m1.bottom
        anchors.left: parent.left
        anchors.right: parent.right

        hoverEnabled: true
        onEntered: {
            root.row2Hovered = true;
        }
        onExited: {
            root.row2Hovered = false;
        }

        onClicked: {
            root.row2Clicked = !root.row2Clicked;
        }
    }
    MouseArea {
        id: m3
        enabled: root.isActive

        height: root.height / 4

        anchors.top: m2.bottom
        anchors.left: parent.left
        anchors.right: parent.right

        hoverEnabled: true
        onEntered: {
            root.row3Hovered = true;
        }
        onExited: {
            root.row3Hovered = false;
        }

        onClicked: {
            root.row3Clicked = !root.row3Clicked;
        }
    }
    MouseArea {
        id: m4
        enabled: root.isActive

        height: root.height / 4

        anchors.top: m3.bottom
        anchors.left: parent.left
        anchors.right: parent.right

        hoverEnabled: true
        onEntered: {
            root.row4Hovered = true;
        }
        onExited: {
            root.row4Hovered = false;
        }

        onClicked: {
            root.row4Clicked = !root.row4Clicked;
        }
    }
}
