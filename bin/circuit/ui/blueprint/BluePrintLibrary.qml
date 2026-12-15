pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Item {
    id: root

    property string gateType: "qrc:/xor"

    //  Temporary model for laying out screen
    ListModel {
        id: gateModel
        ListElement {
            family: "And"
            familyIcon: "qrc:/and"
            types: [
                ListElement {
                    typeName: "2x1"
                }
            ]
        }
        ListElement {
            family: "Or"
            familyIcon: "qrc:/or"
            types: [
                ListElement {
                    typeName: "2x1"
                },
                ListElement {
                    typeName: "3x1"
                }
            ]
        }
        ListElement {
            family: "Inverter"
            familyIcon: "qrc:/inverter"
            types: [
                ListElement {
                    typeName: "2x1"
                },
                ListElement {
                    typeName: "4x1"
                }
            ]
        }
        ListElement {
            family: "Nand"
            familyIcon: "qrc:/nand"
            types: [
                ListElement {
                    typeName: "2x1"
                },
                ListElement {
                    typeName: "3x1"
                },
                ListElement {
                    typeName: "4x1"
                }
            ]
        }
        ListElement {
            family: "Nor"
            familyIcon: "qrc:/nor"
            types: [
                ListElement {
                    typeName: "2x1"
                },
                ListElement {
                    typeName: "5x1"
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

            Column {
                id: gateParent
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                Text {
                    id: nameID
                    text: gate.family
                    font.pixelSize: 18
                    font.bold: true
                    width: gateParent.width //60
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
                            property string familyIcon: gate.familyIcon

                            //Component.onCompleted: console.log("Gate index: ", gate.index)

                            contentItem: ColumnLayout {
                                spacing: 0
                                Image {
                                    Layout.alignment: Qt.AlignHCenter
                                    source: button.familyIcon
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter

                                    text: button.typeName
                                    //  Highlight color used for button down
                                    color: button.down ? palette.highlightedText : palette.buttonText
                                }
                            }

                            background: Rectangle {
                                //  Highlight color used for button down
                                color: button.down ? palette.highlight : palette.button
                                opacity: .7
                                border.width: 2
                                //  Highlight color used for button down
                                border.color: button.hovered ? palette.highlight : palette.placeholderText //"gray"
                                radius: 5
                            }

                            onClicked: {
                                console.log("Family Icon: ", button.familyIcon);
                                root.gateType = button.familyIcon;
                                //console.log("Gate index: ", button.index);
                                //Listview.model.currentIndex = button.index;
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

        /*onCurrentIndexChanged: {
            console.log("current index: " & currentIndex);

            if (currentIndex >= 0 && currentIndex < count) {
                const curItem = model.get(currentIndex);
                //  Is if nothing is selected
                if (curItem === null)
                    root.gateType = "";
                else
                    root.gateType = curItem.familyIcon;
            }
        }*/
    }
}
