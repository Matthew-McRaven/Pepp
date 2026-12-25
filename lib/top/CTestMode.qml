/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import edu.pepp 1.0

ColumnLayout {
    spacing: 5

    component TextPane: ScrollView {
        id: pane
        property alias text: area.text
        property alias readOnly: area.readOnly
        readonly property NuAppSettings settings: NuAppSettings {}
        TextArea {
            id: area
            readOnly: true
            textFormat: TextEdit.PlainText
            font: pane.settings.extPalette.baseMono.font
        }
    }

    CCompiler {
        id: compiler
    }

    TabBar {
        id: tabBar
        Layout.fillWidth: true
        TabButton {
            text: qsTr("C source")
        }
        TabButton {
            text: qsTr("IL")
        }
        TabButton {
            text: qsTr("Assembly")
        }
        TabButton {
            id: outputTab
            text: qsTr("Compiler output")
        }
    }

    StackLayout {
        currentIndex: tabBar.currentIndex
        Layout.fillWidth: true
        Layout.fillHeight: true

        TextPane {
            id: source
            readOnly: false
        }
        TextPane {
            text: compiler.il
        }
        TextPane {
            text: compiler.assembly
        }
        TextPane {
            text: compiler.diagnostics + compiler.statistics
        }
    }

    // The stack shows one tab at a time, so the diagnostics of the other tabs sit outside it.
    TextPane {
        text: compiler.diagnostics
        visible: text !== "" && tabBar.currentItem !== outputTab
        Layout.fillWidth: true
        Layout.preferredHeight: 120
    }

    RowLayout {
        spacing: 10
        Layout.alignment: Qt.AlignHCenter
        Layout.bottomMargin: 5
        Repeater {
            model: 3
            delegate: Button {
                required property int index
                text: qsTr("Compile (Optimize: %1)").arg(index)
                horizontalPadding: 20
                verticalPadding: 12
                onClicked: compiler.compile(source.text, index)
            }
        }
    }
}
