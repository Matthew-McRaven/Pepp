pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes

Shape {
    id: root
    implicitWidth: 100
    implicitHeight: 100

    //  Pin indicators
    property bool isActive: false
    property bool rowClicked: false
    property bool rowHovered: false
    property bool mainGridLine: true

    /*  Pins cannot be set at very top or bottom (corners) of gate. It is ambigious which
        side the pin relates too. If pins must be in these locations, remove logic related
        to ignorePin, and add logic to trigger bottom edge line. There is no mouse area for
        very bottom row since mouse areas are shifted up to be centered on line coordiate.
    */
    property bool ignorePin: false

    //  Grid properties
    property color lineColor: "cornflowerblue" // "gainsboro", "cornflowerblue", "blue"
    property color subLineColor: "skyblue" // "gainsboro", "cornflowerblue", "blue"

    property color rowLineColor: mainGridLine ? "cornflowerblue" : "skyblue"
    property var rowStrokeStyle: mainGridLine ? ShapePath.SolidLine : subStrokeStyle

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
        strokeWidth: (root.rowClicked || root.rowHovered) ? root.pinWidth : 1
        strokeColor: (root.rowClicked && root.rowHovered) ? root.rowLineColor : root.rowHovered ? root.hoverlineColor : root.rowClicked ? root.selectedlineColor : root.rowLineColor
        strokeStyle: (root.rowClicked || root.rowHovered) ? ShapePath.SolidLine : root.rowStrokeStyle
        capStyle: ShapePath.FlatCap
        startX: 0
        startY: root.height
        PathLine {
            x: root.width
            y: root.height
        }
    }
}
