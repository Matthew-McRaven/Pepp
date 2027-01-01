pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import "./" as Bp
import CircuitDesign

SplitView {
    id: root
    property string gateType: bpLib.gateImage //"qrc:/xor"
    property int preferredWidth: 200

    orientation: Qt.Horizontal

    CustomGate {
        id: customGate
    }

    BluePrintPinModel {
        id: pinModel
    }

    Dialog {
        id: pinEditDialog
        modal: false
        standardButtons: Dialog.Save | Dialog.Cancel
        Bp.BluePrintPopOut {
            anchors.fill: parent
            gateType: root.gateType
            pinModel: pinModel
        }

        width: parent.width * .7
        height: parent.height * 3 / 4

        onAccepted: {
            //console.log("Gate type:", root.gateType);
            customGate.sourceGate = root.gateType;
            //  Hard code gates for testing
            //  Pins are on 12-line screen height
            customGate.addPin(1, 6);

            const inputPins = pinModel.pinList();
            for (const pin of inputPins) {
                console.log("Type:", pin.pinType, " location", pin.pinId);
                customGate.addPin(pin.pinType, pin.pinId);
            }

            //customGate.addPin(4, 4);
            //customGate.addPin(4, 8);

            customGate.createCustomGate("x:\\test.svg");

            close();
        }
        onRejected: close()
    }

    Bp.BluePrintLibrary {
        id: bpLib
        SplitView.fillHeight: true
        SplitView.fillWidth: true
    }

    ColumnLayout {
        SplitView.fillHeight: true
        SplitView.preferredWidth: root.preferredWidth
        SplitView.minimumWidth: 140

        Bp.BluePrintThumbNail {
            Layout.preferredWidth: root.preferredWidth
            Layout.preferredHeight: root.preferredWidth
            gateType: root.gateType
            MouseArea {
                anchors.fill: parent
                onClicked: {
                    console.log("Thumbnail clicked");
                    pinEditDialog.open();
                }
            }
        }

        Rectangle {
            id: tabs

            Layout.fillHeight: true
            Layout.preferredWidth: root.preferredWidth

            TabBar {
                id: tab
                width: tabs.width

                TabButton {
                    text: "Gate Editor"
                }
                TabButton {
                    text: "Pin Editor"
                }
            }

            StackLayout {
                id: view
                anchors.topMargin: tab.height + 1
                anchors.fill: parent
                currentIndex: tab.currentIndex

                //  Gate selection
                Bp.GateProperties {
                    Layout.fillWidth: true
                    gateType: bpLib.gateType
                    typeName: bpLib.typeName
                }

                //  Pin logic
                Bp.PinProperties {
                    Layout.fillWidth: true
                }
            }   //  StackLayout
        }   //  Rectangle
    }   //  ColumnLayout
}   //  SplitView
