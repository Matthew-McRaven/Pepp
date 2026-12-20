pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Item {
    id: root

    property string gateImage: ""
    property string gateType: ""
    property string typeName: ""

    //
    property int selectedFamilyIndex: -1
    property int selectedTypeIndex: -1

    //  Temporary model for laying out screen
    ListModel {
        id: gateModel
        ListElement {
            family: "And"
            familyIcon: "qrc:/and"
            types: [
                ListElement {
                    typeName: "2 x 1"
                }
            ]
        }
        ListElement {
            family: "Or"
            familyIcon: "qrc:/or"
            types: [
                ListElement {
                    typeName: "2 x 1"
                },
                ListElement {
                    typeName: "3 x 1"
                }
            ]
        }
        ListElement {
            family: "Inverter"
            familyIcon: "qrc:/inverter"
            types: [
                ListElement {
                    typeName: "2 x 1"
                },
                ListElement {
                    typeName: "4 x 1"
                }
            ]
        }
        ListElement {
            family: "Nand"
            familyIcon: "qrc:/nand"
            types: [
                ListElement {
                    typeName: "2 x 1"
                },
                ListElement {
                    typeName: "3 x 1"
                },
                ListElement {
                    typeName: "4 x 1"
                }
            ]
        }
        ListElement {
            family: "Nor"
            familyIcon: "qrc:/nor"
            types: [
                ListElement {
                    typeName: "2 x 1"
                },
                ListElement {
                    typeName: "5 x 1"
                }
            ]
        }
        ListElement {
            family: "Xor"
            familyIcon: "qrc:/xor"
            types: [
                ListElement {
                    typeName: "3 x 1"
                },
                ListElement {
                    typeName: "4 x 1"
                }
            ]
        }
    }

    Component {
        id: displayDelegate

        Rectangle {
            id: gate
            required property int index
            required property string family
            required property string familyIcon
            required property var types

            height: 100
            width: gateList.width

            Column {
                id: gateParent
                anchors.fill: parent
                anchors.margins: 10 //  ai recommendation
                Text {
                    id: nameID
                    text: gate.family
                    font.pixelSize: 18
                    font.bold: true
                    width: gateParent.width
                    wrapMode: Text.WrapAnywhere
                }

                Row {
                    spacing: 10
                    Repeater {
                        model: gate.types
                        Button {
                            id: button
                            implicitHeight: 60
                            implicitWidth: 75
                            display: AbstractButton.TextUnderIcon

                            required property int index
                            required property string typeName

                            // True only if BOTH the outer ListView row and inner Repeater index match
                            readonly property bool isSelected: (root.selectedFamilyIndex === gate.index) && (root.selectedTypeIndex === button.index)

                            contentItem: ColumnLayout {
                                spacing: 0
                                Image {
                                    Layout.alignment: Qt.AlignHCenter
                                    source: gate.familyIcon
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter

                                    text: button.typeName
                                    //  Highlight color used for button down
                                    color: (button.down || button.isSelected) ? palette.highlightedText : palette.buttonText
                                }
                            }

                            background: Rectangle {
                                //  Highlight color used for button down
                                color: (button.down || button.isSelected) ? palette.highlight : palette.button
                                opacity: .7
                                border.width: 2
                                //  Highlight color used for button down
                                border.color: (button.hovered || button.isSelected) ? palette.highlight : palette.placeholderText
                                radius: 5
                            }

                            onClicked: {
                                //  Update index in nested model
                                gateList.currentIndex = gate.index;
                                root.selectedFamilyIndex = gate.index;
                                root.selectedTypeIndex = button.index;

                                //  Update global variables
                                root.gateType = gate.family.toUpperCase();
                                root.gateImage = gate.familyIcon;
                                root.typeName = button.typeName;
                            }
                        }  //   Button
                    }   //  Repeater
                }   //  Row
            }   //  Column
        }   //  Rectangle
    }   //  Component

    ListView {
        id: gateList
        anchors.fill: parent
        model: gateModel
        delegate: displayDelegate
    }
}
