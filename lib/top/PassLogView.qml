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

ColumnLayout {
    property alias model: treeView.model
    spacing: 0

    HorizontalHeaderView {
        syncView: treeView
        clip: true
        Layout.fillWidth: true
    }
    TreeView {
        id: treeView
        readonly property int valueWidth: 120
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        alternatingRows: false
        boundsBehavior: Flickable.StopAtBounds
        editTriggers: TableView.NoEditTriggers
        columnWidthProvider: column => column === 0 ? width - 3 * valueWidth : valueWidth
        onWidthChanged: forceLayout()
        ScrollBar.vertical: ScrollBar {}
        delegate: TreeViewDelegate {
            id: cell
            // A remark can be wider than the Name column.
            ToolTip.visible: hovered && (contentItem as Label)?.truncated
            ToolTip.text: cell.text
        }
    }
}
