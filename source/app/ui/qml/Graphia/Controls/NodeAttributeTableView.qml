/* Copyright © 2013-2025 Tim Angus
 * Copyright © 2013-2025 Tom Freeman
 *
 * This file is part of Graphia.
 *
 * Graphia is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Graphia is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Graphia.  If not, see <http://www.gnu.org/licenses/>.
 */

pragma ComponentBehavior: Bound

import QtQuick
import QtQml
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes

import Graphia.Controls
import Graphia.Plugins
import Graphia.Utils

Item
{
    id: root

    component HeaderDelegate: DropArea
    {
        property var modelColumn
        property int sourceColumn
    }

    component CellDelegate: Item
    {
        // For access from the outside
        property int modelColumn
        property int modelRow
    }

    property var model
    property int defaultColumnWidth: 120
    readonly property alias selectedRows: displayModel.selectedRows
    readonly property alias visibleRows: displayModel.sourceRows

    readonly property alias rowCount: displayModel.numRows
    property alias sortIndicatorColumn: displayModel.sortColumn
    property alias sortIndicatorOrder: displayModel.sortOrder
    property string exportBaseFileName: "attributes"

    property PluginContent pluginContent: null

    function initialise()
    {
        for(const columnName of root.model.columnNames)
        {
            if(root.model.columnIsHiddenByDefault(columnName))
                setColumnVisibility(columnName, false);
        }

        tableView._updateColumnVisibility();
    }

    function resizeColumnsToContents()
    {
        // Resizing columns to contents is difficult with TableView2. The solution here
        // is to connect the tableview delegates to a signal so they report their implicitWidths
        // when the fetchColumnSizes signal is emitted. This will only fetch the sizes for the delegates
        // currently on screen. We store previous widths calculated in the currentColumnWidths array
        // and partially update them each time this function is called to best-guess offscreen columns
        tableView.userColumnWidths = [];
        tableView.fetchColumnSizes();
        if(tableView.columnWidths.length > 0)
        {
            // Update array
            for(let i = 0; i < tableView.columns; i++)
            {
                let newValue = tableView.columnWidths[i];
                if(newValue !== undefined)
                    tableView.currentColumnWidths[i] = newValue;
            }

            let tempArr = tableView.currentColumnWidths;
            tableView.currentColumnWidths = [];
            tableView.currentColumnWidths = tempArr;

            tableView.columnWidths = [];
        }
        tableView.currentTotalColumnWidth = 0;
        for(let i = 0; i < tableView.columns; i++)
        {
            let tempCalculatedWidth = tableView.calculateMinimumColumnWidth(i);
            tableView.currentTotalColumnWidth += tempCalculatedWidth;
        }

        tableView.forceLayoutSafe();
    }

    property list<string> hiddenColumns: []
    function setHiddenColumns(hiddenColumns)
    {
        // Filter out any columns that don't exist in the table
        hiddenColumns = hiddenColumns.filter(v => root.model.columnNames.includes(v));

        root.hiddenColumns = hiddenColumns;
        tableView._updateColumnVisibility();
    }

    property alias columnOrder: displayModel.columnOrder

    property string _columnNameToKeepInView: ""

    property bool columnSelectionMode: false
    onColumnSelectionModeChanged:
    {
        let indexArray = Array.from(new Array(root.model.columnNames.length).keys());

        if(columnSelectionMode)
        {
            columnSelectionControls.show();
            headerView.saveScrollPosition();
            root._columnNameToKeepInView = "";
        }
        else
        {
            columnSelectionControls.hide();
            headerView.saveScrollPosition(root._columnNameToKeepInView);
        }

        tableView._updateColumnVisibility();
        tableView.forceLayoutSafe();
    }

    function setColumnVisibility(columnName, columnVisible)
    {
        let newHiddenColumns = [];
        if(columnVisible)
            newHiddenColumns = Utils.setRemove(hiddenColumns, columnName);
        else
            newHiddenColumns = Utils.setAdd(hiddenColumns, columnName);

        if(!Utils.arraysMatch(root.hiddenColumns, newHiddenColumns))
            root.hiddenColumns = newHiddenColumns;
    }

    function showAllColumns()
    {
        hiddenColumns = [];
    }

    function showAllCalculatedColumns()
    {
        let columns = hiddenColumns.slice();
        hiddenColumns = [];
        for(const columnName of root.model.columnNames)
        {
            if(root.model.columnIsCalculated(columnName))
                columns = Utils.setRemove(columns, columnName);
        }

        hiddenColumns = columns;
    }

    function hideAllColumns()
    {
        let columns = Array.from(root.model.columnNames);
        hiddenColumns = columns;
    }

    function hideAllCalculatedColumns()
    {
        let columns = hiddenColumns.slice();
        hiddenColumns = [];
        for(const columnName of root.model.columnNames)
        {
            if(root.model.columnIsCalculated(columnName))
                columns = Utils.setAdd(columns, columnName);
        }

        hiddenColumns = columns;
    }

    function addTableItemsTo(menu)
    {
        MenuUtils.addActionTo(menu, resizeColumnsToContentsAction);
        MenuUtils.addActionTo(menu, selectColumnsAction);
        MenuUtils.addActionTo(menu, exportTableAction);
        MenuUtils.addActionTo(menu, autoFocusAction);
        MenuUtils.addSeparatorTo(menu);
        MenuUtils.addActionTo(menu, selectAllTableAction);

        let selectSourcesMenuItem = MenuUtils.addActionTo(menu, selectSourcesTableAction);
        let selectTargetsMenuItem = MenuUtils.addActionTo(menu, selectTargetsTableAction);
        MenuUtils.showMenuItemWhen(menu, selectSourcesMenuItem, () => pluginContent.directed);
        MenuUtils.showMenuItemWhen(menu, selectTargetsMenuItem, () => pluginContent.directed);

        MenuUtils.addActionTo(menu, selectNeighboursTableAction);
        MenuUtils.addActionTo(menu, cropToSelectionAction);
        MenuUtils.addActionTo(menu, focusSelectionAction);
    }

    function populateTableMenu(menu)
    {
        if(menu === null)
            return;

        MenuUtils.clear(menu);
        menu.title = qsTr("&Table");
        addTableItemsTo(menu);
        tableView._tableMenu = menu;

        MenuUtils.clear(contextMenu);
        contextMenu.enabled = Qt.binding(() => menu.enabled);
        addTableItemsTo(contextMenu);

        MenuUtils.addSeparatorTo(contextMenu);
        MenuUtils.addActionTo(contextMenu, copyTableColumnToClipboardAction);
        MenuUtils.addSeparatorTo(contextMenu);
        MenuUtils.addActionTo(contextMenu, sortAscendingAction);
        MenuUtils.addActionTo(contextMenu, sortDescendingAction);
        MenuUtils.addSeparatorTo(contextMenu);

        MenuUtils.addActionTo(contextMenu, cloneSpecificAttributeAction);

        let editSpecificAttributeMenuItem = MenuUtils.addActionTo(contextMenu, editSpecificAttributeAction);
        MenuUtils.showMenuItemWhen(contextMenu, editSpecificAttributeMenuItem, () =>
            pluginContent.attributeIsEditable(root.lastClickedColumnName));

        let removeSpecificAttributeMenuItem = MenuUtils.addActionTo(contextMenu, removeSpecificAttributeAction);
        MenuUtils.showMenuItemWhen(contextMenu, removeSpecificAttributeMenuItem, () =>
            pluginContent.attributeIsEditable(root.lastClickedColumnName));
    }

    function selectAll() { if(displayModel.rowCount() > 0) selectRows(0, displayModel.rowCount() - 1); }

    function selectSources()    { displayModel.selectSourceRows(root.model.sourcesOf(root.selectedRows)); }
    function selectTargets()    { displayModel.selectSourceRows(root.model.targetsOf(root.selectedRows)); }
    function selectNeighbours() { displayModel.selectSourceRows(root.model.neighboursOf(root.selectedRows)); }

    signal aboutToCrop();

    function cropToSelection()
    {
        root.aboutToCrop();
        root.model.cropTo(root.selectedRows);
    }

    function focusSelection()
    {
        root.model.moveFocusToNodesForRowIndices(root.selectedRows);
    }

    function autoFocusSelection()
    {
        if(autoFocusAction.checked)
            root.focusSelection();
    }

    onSelectedRowsChanged:
    {
        if(root.selectedRows.length < root.rowCount)
            root.autoFocusSelection();
    }

    Preferences
    {
        id: misc
        section: "misc"

        property string fileSaveInitialFolder
        property alias autoFocusSelectedNodes: autoFocusAction.checked
    }

    SaveFileDialog
    {
        id: exportTableFileDialog

        title: qsTr("Export Table")
        nameFilters: [qsTr("CSV File (*.csv)"), qsTr("TSV File (*.tsv)")]

        onAccepted:
        {
            misc.fileSaveInitialFolder = exportTableFileDialog.currentFolder.toString();
            root.pluginContent.writeTableModelToFile(tableView.model, exportTableFileDialog.selectedFile,
                exportTableFileDialog.selectedNameFilter.extensions[0],
                headerView.visibleColumnNames().map(columnName => root.model.displayNameFor(columnName)));
        }
    }

    property alias resizeColumnsAction: resizeColumnsToContentsAction

    Action
    {
        id: resizeColumnsToContentsAction
        text: qsTr("&Resize Columns To Contents")
        icon.name: "auto-column-resize"
        onTriggered:
        {
            root.resizeColumnsToContents();
        }
    }

    property alias selectAction: selectColumnsAction

    Action
    {
        id: selectColumnsAction
        text: qsTr("&Select Visible Columns")
        icon.name: "column-select"
        checkable: true
        checked: root.columnSelectionMode

        onTriggered: { root.columnSelectionMode = !root.columnSelectionMode; }
    }

    property alias exportAction: exportTableAction

    Action
    {
        id: exportTableAction
        enabled: root.rowCount > 0
        text: qsTr("Export…")
        icon.name: "document-save"

        onTriggered:
        {
            let folder = misc.fileSaveInitialFolder;
            let path = Utils.format("{0}/{1}", NativeUtils.fileNameForUrl(folder), root.exportBaseFileName);

            exportTableFileDialog.currentFolder = folder;
            exportTableFileDialog.selectedFile = NativeUtils.urlForFileName(path);
            exportTableFileDialog.open();
        }
    }

    Action
    {
        id: selectAllTableAction
        text: qsTr("Select All")
        icon.name: "edit-select-all"
        enabled: root.rowCount > 0

        onTriggered:
        {
            root.selectAll();
            root.autoFocusSelection();
        }
    }

    Action
    {
        id: selectSourcesTableAction
        text: qsTr("Select Sources")
        enabled: root.rowCount > 0

        onTriggered: { root.selectSources(); }
    }

    Action
    {
        id: selectTargetsTableAction
        text: qsTr("Select Targets")
        enabled: root.rowCount > 0

        onTriggered: { root.selectTargets(); }
    }

    Action
    {
        id: selectNeighboursTableAction
        text: qsTr("Select Neighbours")
        enabled: root.rowCount > 0

        onTriggered: { root.selectNeighbours(); }
    }

    Action
    {
        id: cropToSelectionAction
        text: qsTr("Crop To Selection")
        enabled: root.selectedRows.length > 0

        onTriggered: { root.cropToSelection(); }
    }

    property alias focusAction: autoFocusAction

    Action
    {
        id: autoFocusAction
        text: qsTr("Auto &Focus")
        icon.name: "view-fullscreen"
        checkable: true

        onCheckedChanged: { root.autoFocusSelection(); }
    }

    Action
    {
        id: focusSelectionAction
        text: qsTr("Focus Selection")
        enabled: root.rowCount > 0

        onTriggered: { root.focusSelection(); }
    }

    property int lastClickedColumn: -1
    property string lastClickedColumnName:
    {
        if(lastClickedColumn < 0 || lastClickedColumn >= (root.model.columnNames.length - 1))
            return "";

        root.model.columnNames[lastClickedColumn];
    }

    Action
    {
        id: copyTableColumnToClipboardAction
        enabled: root.rowCount > 0
        text: qsTr("Copy Column To Clipboard")
        icon.name: "document-save"
        onTriggered:
        {
            root.pluginContent.copyTableModelColumnToClipboard(root.model, root.lastClickedColumn, root.visibleRows);
        }
    }

    function updateSortActionChecked()
    {
        sortAscendingAction.checked = displayModel.sortColumn === root.lastClickedColumnName &&
            displayModel.sortOrder === Qt.AscendingOrder;
        sortDescendingAction.checked = displayModel.sortColumn === root.lastClickedColumnName &&
            displayModel.sortOrder === Qt.DescendingOrder;
    }

    Action
    {
        id: sortAscendingAction
        text: qsTr("Sort Column Ascending")
        checkable: true
        onTriggered:
        {
            displayModel.sortColumn = root.lastClickedColumnName;
            displayModel.sortOrder = Qt.AscendingOrder;
            root.updateSortActionChecked();
        }
    }

    Action
    {
        id: sortDescendingAction
        text: qsTr("Sort Column Descending")
        checkable: true
        onTriggered:
        {
            displayModel.sortColumn = root.lastClickedColumnName;
            displayModel.sortOrder = Qt.DescendingOrder;
            root.updateSortActionChecked();
        }
    }

    Action
    {
        id: cloneSpecificAttributeAction
        text: qsTr("Clone…")
        onTriggered: { root.pluginContent.cloneAttribute(root.lastClickedColumnName); }
    }

    Action
    {
        id: editSpecificAttributeAction
        text: qsTr("Edit…")
        onTriggered: { root.pluginContent.editAttribute(root.lastClickedColumnName); }
    }

    Action
    {
        id: removeSpecificAttributeAction
        text: qsTr("Remove")
        onTriggered: { root.pluginContent.removeAttributes([root.lastClickedColumnName]); }
    }

    function selectRows(startRowInclusive, endRowInclusive, clearFirst = false)
    {
        displayModel.selectRows(startRowInclusive, endRowInclusive, clearFirst);
    }

    function deselectRows(startRowInclusive, endRowInclusive)
    {
        displayModel.deselectRows(startRowInclusive, endRowInclusive);
    }

    function clearAndSelectRows(rows)
    {
        displayModel.selectSourceRows(rows, true);
    }

    function setRowOrder(rows)
    {
        displayModel.setRowOrder(rows);
    }

    ColumnLayout
    {
        anchors.fill: parent
        spacing: 0

        Item
        {
            Layout.fillWidth: true
            Layout.preferredHeight: fontMetrics.height + (2 * headerView.delegatePadding)

            TableView
            {
                id: headerView
                model: displayModel.headerModel
                width: parent.width
                height: parent.height
                interactive: false
                clip: true
                rowHeightProvider: function(row)
                {
                    return row > 0 ? 0 : -1;
                }
                columnWidthProvider: function(column) { return tableView.columnWidthProvider(column); }
                visible: tableView.columns !== 0
                boundsBehavior: Flickable.StopAtBounds

                ScrollBar.horizontal: horizontalTableViewScrollBar

                // A relayout can move the origin past contentX, which would leave a gap at the edge
                onOriginXChanged: { returnToBounds(); }

                animate: false
                property var _savedScrollPosition: null
                onLayoutChanged: { _restoreScrollPosition(); }
                onColumnsChanged: { if(columns === 0) _savedScrollPosition = null; }

                function visibleColumnNames()
                {
                    let columnNames = [];

                    for(let i = 0; i < headerView.columns; i++)
                    {
                        let sourceIndex = displayModel.sourceColumnFor(i);
                        columnNames.push(root.model.columnNames[sourceIndex])
                    }

                    return columnNames;
                }

                function saveScrollPosition(columnNameToKeepInView = "")
                {
                    let item = itemAtCell(Qt.point(leftColumn, 0));
                    if(item === null)
                        return;

                    _savedScrollPosition =
                    {
                        columnNames: visibleColumnNames(),
                        leftColumn: leftColumn,
                        offset: contentX - item.x,
                        columnNameToKeepInView: columnNameToKeepInView
                    };

                    // Relayout the new columns from the start, where their positions are exact;
                    // from a contentX beyond their end, TableView estimates positions that can be far off
                    contentX = originX;
                }

                function _restoreScrollPosition()
                {
                    if(_savedScrollPosition === null)
                        return;

                    let saved = _savedScrollPosition;
                    _savedScrollPosition = null;

                    let newColumnNames = visibleColumnNames();
                    let offset = saved.offset;
                    let column = newColumnNames.indexOf(saved.columnNames[saved.leftColumn]);

                    if(column < 0)
                    {
                        offset = 0;

                        let following = saved.columnNames.slice(saved.leftColumn + 1);
                        let preceding = saved.columnNames.slice(0, saved.leftColumn).reverse();
                        let nearest = following.concat(preceding).find(name => newColumnNames.includes(name));
                        if(nearest === undefined)
                            return;

                        column = newColumnNames.indexOf(nearest);
                    }

                    let columnToKeepInView = newColumnNames.indexOf(saved.columnNameToKeepInView);
                    if(columnToKeepInView >= 0)
                    {
                        let widthBetween = 0;
                        for(let i = Math.min(column, columnToKeepInView); i < Math.max(column, columnToKeepInView); i++)
                            widthBetween += columnWidthProvider(i);

                        let columnToKeepInViewX = (columnToKeepInView >= column ? widthBetween : -widthBetween) - offset;
                        let columnToKeepInViewWidth = columnWidthProvider(columnToKeepInView);

                        if(columnToKeepInViewX < 0 || columnToKeepInViewWidth > width)
                        {
                            positionViewAtColumn(columnToKeepInView, TableView.AlignLeft);
                            return;
                        }

                        if(columnToKeepInViewX + columnToKeepInViewWidth > width)
                        {
                            positionViewAtColumn(columnToKeepInView, TableView.AlignRight);
                            return;
                        }
                    }

                    positionViewAtColumn(column, TableView.AlignLeft, offset);
                }

                readonly property int sortIndicatorWidth: 7
                readonly property int sortIndicatorHeight: 4
                readonly property int sortIndicatorMargin: 3
                readonly property int delegatePadding: 4

                Rectangle
                {
                    height: headerView.height
                    width: headerView.width
                    color: palette.window
                }

                delegate: HeaderDelegate
                {
                    id: headerItem

                    required property var model

                    TableView.onReused:
                    {
                        refreshState();
                    }

                    function refreshState()
                    {
                        sourceColumn = Qt.binding(() => displayModel.sourceColumnFor(model.column));
                        implicitWidth =  Qt.binding(() => tableView.columnWidthProvider(model.column));
                    }

                    implicitWidth: tableView.columnWidthProvider(model.column);
                    implicitHeight: headerLabel.height
                    modelColumn: model.column
                    sourceColumn: displayModel.sourceColumnFor(model.column);

                    Binding { target: headerContent; property: "sourceColumn"; value: headerItem.sourceColumn }
                    Binding { target: headerContent; property: "modelColumn"; value: headerItem.modelColumn }

                    property string text:
                    {
                        let index = headerItem.sourceColumn;

                        if(index < 0 || index >= root.model.columnNames.length)
                            return "";

                        return root.model.columnNames[index];
                    }

                    Connections
                    {
                        target: displayModel
                        function onColumnOrderChanged()
                        {
                            headerItem.refreshState();
                        }
                    }

                    onEntered: (drag) =>
                    {
                        drag.source.target = displayModel.sourceColumnFor(model.column); // qmllint disable missing-property
                        tableView.forceLayoutSafe();
                    }

                    Rectangle
                    {
                        anchors.fill: parent
                        visible: dragHandler.active
                        color: Qt.lighter(palette.highlight, 1.99)
                    }

                    Item
                    {
                        id: headerContent
                        opacity: Drag.active ? 0.5 : 1
                        property int sourceColumn: 0
                        property int modelColumn: 0
                        property int target: -1
                        width: headerItem.implicitWidth
                        height: headerItem.implicitHeight
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        clip: true

                        states:
                        [
                            State
                            {
                                when: headerContent.Drag.active
                                ParentChange
                                {
                                    target: headerContent
                                    parent: headerView
                                }
                                AnchorChanges
                                {
                                    target: headerContent
                                    anchors.left: undefined
                                    anchors.top: undefined
                                }
                            }
                        ]

                        Rectangle
                        {
                            anchors.fill: parent
                            color: headerMouseArea.containsMouse ? palette.highlight : palette.button
                        }

                        Item
                        {
                            anchors.fill: parent
                            anchors.rightMargin: 5
                            anchors.leftMargin: 5

                            clip: true
                            CheckBox
                            {
                                anchors.verticalCenter: parent.verticalCenter

                                visible: root.columnSelectionMode
                                text: headerLabel.text
                                height: headerLabel.height

                                function isChecked()
                                {
                                    return !Utils.setContains(root.hiddenColumns, headerItem.text);
                                }

                                checked: { return isChecked(); }
                                onCheckedChanged:
                                {
                                    // Unbind to prevent binding loop
                                    checked = checked;
                                    root.setColumnVisibility(headerItem.text, checked);

                                    // Rebind so that the delegate doesn't hold the state
                                    checked = Qt.binding(isChecked);
                                }

                                onToggled:
                                {
                                    if(checked)
                                        root._columnNameToKeepInView = headerItem.text;
                                }
                            }
                        }

                        Label
                        {
                            id: headerLabel
                            visible: !root.columnSelectionMode
                            clip: true
                            elide: Text.ElideRight
                            maximumLineCount: 1
                            width: parent.width - (headerView.sortIndicatorMargin + headerView.sortIndicatorWidth)
                            text: root.model.displayNameFor(headerItem.text)
                            color: headerMouseArea.containsMouse ? palette.highlightedText : palette.buttonText
                            padding: headerView.delegatePadding
                        }

                        Shape
                        {
                            id: sortIndicator
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.right: parent.right
                            anchors.rightMargin: headerView.sortIndicatorMargin
                            antialiasing: false
                            width: headerView.sortIndicatorWidth
                            height: headerView.sortIndicatorHeight
                            visible: displayModel.sortColumn === headerItem.text && !displayModel.isRowOrderSet && !root.columnSelectionMode
                            transform: Rotation
                            {
                                origin.x: sortIndicator.width * 0.5
                                origin.y: sortIndicator.height * 0.5
                                angle: displayModel.sortOrder === Qt.DescendingOrder ? 0 : 180
                            }

                            ShapePath
                            {
                                miterLimit: 0
                                strokeColor: ControlColors.mid
                                fillColor: "transparent"
                                strokeWidth: 2
                                startY: sortIndicator.height - 1
                                PathLine { x: Math.round((sortIndicator.width - 1) * 0.5); y: 0 }
                                PathLine { x: sortIndicator.width - 1; y: sortIndicator.height - 1 }
                            }
                        }

                        DragHandler
                        {
                            id: dragHandler
                            yAxis.enabled: false
                        }

                        Drag.active: dragHandler.active
                        Drag.source: headerContent
                        Drag.hotSpot.x: headerContent.width * 0.5
                        Drag.hotSpot.y: headerContent.height * 0.5
                        property bool dragActive: Drag.active
                        onDragActiveChanged:
                        {
                            if(!dragActive)
                            {
                                if(headerContent.target > -1)
                                {
                                    let newColumnOrder = Array.from(displayModel.columnOrder);

                                    let currentIndex = newColumnOrder.indexOf(
                                        root.model.columnNameFor(sourceColumn));
                                    let targetIndex = newColumnOrder.indexOf(
                                        root.model.columnNameFor(headerContent.target));
                                    root.array_move(newColumnOrder, currentIndex, targetIndex);
                                    headerContent.target = -1;

                                    displayModel.columnOrder = newColumnOrder;
                                }

                                tableView.forceLayoutSafe();
                            }
                        }

                        MouseArea
                        {
                            id: headerMouseArea
                            enabled: !root.columnSelectionMode
                            anchors.fill: headerContent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton|Qt.RightButton

                            onClicked: (mouse) =>
                            {
                                root.lastClickedColumn = headerItem.sourceColumn;

                                if(mouse.button === Qt.LeftButton)
                                {
                                    if(displayModel.sortColumn === headerItem.text)
                                    {
                                        displayModel.sortOrder = displayModel.sortOrder === Qt.DescendingOrder ?
                                            Qt.AscendingOrder : Qt.DescendingOrder;
                                    }
                                    else
                                        displayModel.sortColumn = headerItem.text;
                                }
                                else if(mouse.button === Qt.RightButton)
                                    contextMenu.show();
                            }

                            ToolTip.visible: containsMouse && ToolTip.text.length > 0
                            ToolTip.delay: Constants.toolTipDelay
                            ToolTip.text: { return root.model.descriptionFor(headerItem.text); }
                        }

                        Rectangle
                        {
                            anchors.right: parent.right
                            height: parent.height
                            width: 1
                            color: headerUnderline.color
                            MouseArea
                            {
                                id: resizeHandleMouseArea
                                cursorShape: Qt.SizeHorCursor
                                width: 5
                                height: parent.height
                                anchors.horizontalCenter: parent.horizontalCenter
                                drag.target: parent
                                drag.axis: Drag.XAxis

                                onMouseXChanged:
                                {
                                    if(drag.active)
                                    {
                                        let sourceColumn = displayModel.sourceColumnFor(headerItem.model.column);
                                        let userWidth = Math.max(30, headerItem.implicitWidth + mouseX);
                                        tableView.userColumnWidths[sourceColumn] = userWidth;
                                        headerItem.refreshState();
                                        tableView.forceLayoutSafe();
                                    }
                                }

                                onDoubleClicked: (mouse) => { root.resizeColumnsToContents(); }
                            }
                        }
                    }
                }
            }
        }

        Rectangle
        {
            id: headerUnderline

            Layout.fillWidth: true
            implicitHeight: 1
            color: ControlColors.outline
        }

        Item
        {
            Layout.fillHeight: true
            Layout.fillWidth: true

            Label
            {
                z: 3
                text: qsTr("No Visible Columns")
                visible: tableView.columns === 0

                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
            }

            TableView
            {
                id: tableView
                anchors.fill: parent
                bottomMargin: horizontalTableViewScrollBar.visible ?
                    horizontalTableViewScrollBar.height : 0

                syncDirection: Qt.Horizontal
                syncView: headerView

                property var userColumnWidths: []
                property var currentColumnWidths: []
                property int currentTotalColumnWidth: 0
                property var columnWidths: []
                property int rowHeight: fontMetrics.height + 1

                property var _loadedCells: new Set()
                property int _leftLoadedColumn: -1
                property int _rightLoadedColumn: -1
                property int _topLoadedRow: -1
                property int _bottomLoadedRow: -1

                function _updateCellExtents()
                {
                    if(_loadedCells.size === 0)
                        return;

                    let left = Number.MAX_SAFE_INTEGER;
                    let right = Number.MIN_SAFE_INTEGER;
                    let top = Number.MAX_SAFE_INTEGER;
                    let bottom = Number.MIN_SAFE_INTEGER;

                    for(const cell of _loadedCells)
                    {
                        left = Math.min(left, cell.x);
                        right = Math.max(right, cell.x);
                        top = Math.min(top, cell.y);
                        bottom = Math.max(bottom, cell.y);
                    }

                    _leftLoadedColumn = left;
                    _rightLoadedColumn = right;
                    _topLoadedRow = top;
                    _bottomLoadedRow = bottom;
                }

                signal fetchColumnSizes;

                property string hoveredLink: ""

                clip: true
                visible: tableView.columns !== 0
                boundsBehavior: Flickable.StopAtBounds

                // Horizontal scrolling goes through headerView, whose extents are
                // correct even when there are no rows to lay out here
                flickableDirection: Flickable.VerticalFlick

                WheelHandler
                {
                    orientation: Qt.Horizontal
                    blocking: false

                    onWheel: (event) =>
                    {
                        const angleDeltaPerStep = 120;
                        const pixelsPerLine = 24;

                        let pixels = event.pixelDelta.x !== 0 ? event.pixelDelta.x :
                            (event.angleDelta.x / angleDeltaPerStep) * Application.styleHints.wheelScrollLines * pixelsPerLine;

                        horizontalTableViewScrollBar.scrollBy(-pixels);
                    }
                }

                // This entire canvas's purpose is to render
                // alternating colours when no rows are selected
                Canvas
                {
                    id: backgroundCanvas
                    width: tableView.width
                    height: tableView.height + (tableView.rowHeight * 2)
                    x: tableView.contentX
                    y: tableView.contentY - (tableView.contentY % (tableView.rowHeight * 2))
                    onPaint: (rect) =>
                    {
                        let ctx = getContext("2d");
                        for(let i = 0; i < Math.ceil(tableView.height / tableView.rowHeight) + 1; i++)
                        {
                            let yOffset = (i * tableView.rowHeight);
                            ctx.fillStyle = i % 2 ? ControlColors.tableRow1 : ControlColors.tableRow2;
                            ctx.fillRect(0, yOffset, width, tableView.rowHeight);
                        }
                    }

                    Connections
                    {
                        target: tableView
                        function onContentYChanged() { backgroundCanvas.requestPaint(); }
                    }

                    CanvasPaletteHelper {}
                }

                ScrollBar.vertical: ScrollBar
                {
                    id: verticalTableViewScrollBar

                    parent: tableView.parent
                    anchors.top: tableView.top
                    anchors.bottom: tableView.bottom
                    anchors.bottomMargin: horizontalTableViewScrollBar.size < 1 ? horizontalTableViewScrollBar.height : 0
                    anchors.right: tableView.right

                    policy: ScrollBar.AsNeeded
                    minimumSize: 0.1
                    visible: size < 1.0 // So that it's invisible to mouse clicks (QTBUG-120352)
                }

                model: NodeAttributeTableDisplayModel
                {
                    id: displayModel
                    sourceModel: root.model

                    onRowsReplaced: { verticalTableViewScrollBar.position = 0; }
                }

                columnWidthProvider: function(col)
                {
                    let calculatedWidth = 0;
                    let userWidth = userColumnWidths[displayModel.sourceColumnFor(col)];

                    // Use the user specified column width if available
                    if(userWidth !== undefined)
                        calculatedWidth = userWidth;
                    else
                        calculatedWidth = calculateMinimumColumnWidth(col);

                    return Math.ceil(calculatedWidth);
                }

                function forceLayoutSafe()
                {
                    if(tableView.rows > 0 && tableView.columns > 0)
                        tableView.forceLayout();
                    if(headerView.rows > 0 && headerView.columns > 0)
                        headerView.forceLayout();
                }

                function columnAt(mouseX)
                {
                    let tableViewContentContainsMouse = mouseX >= 0 && mouseX < tableView.width;
                    if(!tableViewContentContainsMouse)
                        return -1;

                    let item = headerView.childAt(mouseX, headerView.height * 0.5);
                    if(!item)
                        return -1;

                    let headerDropAreaItem = item.childAt(mouseX + headerView.contentX, headerView.contentY) as HeaderDelegate;
                    if(!headerDropAreaItem)
                        return -1;

                    return headerDropAreaItem.sourceColumn;
                }

                function rowAt(mouseY)
                {
                    let tableViewContentContainsMouse = mouseY >= 0 && mouseY < tableView.height;
                    if(!tableViewContentContainsMouse)
                        return -1;

                    let hoverItem = tableView.childAt(0, mouseY);
                    if(!hoverItem)
                        return -1;

                    let tableItem = hoverItem.childAt(tableView.contentX, mouseY + tableView.contentY) as CellDelegate;
                    if(!tableItem)
                        return -1;

                    return tableItem.modelRow;
                }

                function calculateMinimumColumnWidth(col)
                {
                    let delegateWidth = tableView.currentColumnWidths[col];
                    let headerActualWidth = headerFullWidth(col);
                    if(headerActualWidth === null)
                    {
                        console.log("Null CMCW", headerView.columns, col);
                        return root.defaultColumnWidth;
                    }

                    if(delegateWidth === undefined)
                        return Math.max(root.defaultColumnWidth, headerActualWidth);
                    else
                        return Math.max(delegateWidth, headerActualWidth);
                }

                function headerFullWidth(column)
                {
                    let sourceColumn = displayModel.sourceColumnFor(column);
                    let sortIndicatorSpacing = ((headerView.delegatePadding + headerView.sortIndicatorMargin) * 2.0) +
                        headerView.sortIndicatorWidth;

                    if(sourceColumn > -1)
                    {
                        let headerName = root.model.displayNameFor(root.model.columnNameFor(sourceColumn));
                        let width = fontMetrics.advanceWidth(headerName);
                        width += sortIndicatorSpacing;
                        return width;
                    }

                    return sortIndicatorSpacing;
                }

                FontMetrics { id: fontMetrics }

                delegate: CellDelegate
                {
                    id: cellItem

                    required property var model

                    // Based on Qt source for BaseTableView delegate
                    implicitHeight: tableView.rowHeight
                    implicitWidth: label.implicitWidth + 16

                    clip: false

                    modelColumn: model.column
                    modelRow: model.row

                    TableView.onReused:
                    {
                        tableView.fetchColumnSizes.connect(updateColumnWidths);

                        tableView._loadedCells.add({x: model.column, y: model.row});
                        tableView._updateCellExtents();
                    }

                    TableView.onPooled:
                    {
                        tableView.fetchColumnSizes.disconnect(updateColumnWidths);

                        for(const cell of tableView._loadedCells)
                        {
                            if(cell.x === model.column && cell.y === model.row)
                                tableView._loadedCells.delete(cell);
                        }

                        tableView._updateCellExtents();
                    }

                    Component.onCompleted:
                    {
                        tableView.fetchColumnSizes.connect(updateColumnWidths);

                        tableView._loadedCells.add({x: model.column, y: model.row});
                        tableView._updateCellExtents();
                    }

                    Component.onDestruction: { tableView.fetchColumnSizes.disconnect(updateColumnWidths); }

                    function updateColumnWidths()
                    {
                        if(typeof model === 'undefined')
                            return;
                        let storedWidth = tableView.columnWidths[model.column];
                        if(storedWidth !== undefined)
                            tableView.columnWidths[model.column] = Math.max(implicitWidth, storedWidth);
                        else
                            tableView.columnWidths[model.column] = implicitWidth;
                    }

                    // When the columns don't occupy the full width of the TableView, we display a "filler"
                    // selection marker in the empty space to the right of the last column
                    Rectangle
                    {
                        anchors.left: parent.right

                        // The remaining width to the right of this cell
                        width: tableView.width - (parent.x + parent.width)
                        height: parent.height

                        color: palette.highlight;
                        visible: (cellItem.model.column === (displayModel.columnCount() - 1)) && cellItem.model.subSelected
                    }

                    Rectangle
                    {
                        anchors.fill: parent

                        color:
                        {
                            if(cellItem.model.subSelected)
                                return palette.highlight;

                            return cellItem.model.row % 2 ? ControlColors.tableRow1 : ControlColors.tableRow2;
                        }

                        // Ripped more or less verbatim from qtquickcontrols/src/controls/Styles/Desktop/TableViewStyle.qml
                        // except for the text property
                        Text
                        {
                            id: label
                            objectName: "label"
                            elide: Text.ElideRight
                            wrapMode: Text.NoWrap
                            textFormat: Text.StyledText
                            width: parent.width
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 10
                            color: NativeUtils.contrastingColor(parent.color)

                            text:
                            {
                                let sourceColumn = displayModel.sourceColumnFor(cellItem.model.column);

                                // This can happen during column removal
                                if(sourceColumn === undefined || sourceColumn < 0)
                                {
                                    console.log("Model Column Unable to map", cellItem.model.row, cellItem.model.column);
                                    return "";
                                }

                                // AbstractItemModel required empty values to return empty variant
                                // but TableView2 delgates cast them to undefined js objects.
                                // It's difficult to tell if the model is corrupted or accessing
                                // invalid data now as they both return undefined.
                                if(cellItem.model.display === undefined)
                                    return "";

                                let columnName = root.model.columnNameFor(sourceColumn);
                                if(root.model.columnIsNumerical(columnName))
                                    return NativeUtils.formatNumberScientific(cellItem.model.display);

                                if(typeof(cellItem.model.display) === "string")
                                {
                                    let linkifyRe = /(?![^<]*>|[^<>]*<\/)((https?:)\/\/[a-z0-9&#=.\/\-?_]+)/gi;
                                    let stripNewlinesRe = /[\r\n]+/g;

                                    return cellItem.model.display
                                        .replace(linkifyRe, "<a href=\"$1\">$1</a>")
                                        .replace(stripNewlinesRe, " ");
                                }

                                return cellItem.model.display;
                            }

                            onLinkHovered: (link) => { tableView.hoveredLink = link; }
                            onLinkActivated: (link) => { Qt.openUrlExternally(link); }
                        }
                    }
                }

                function _updateColumnVisibility()
                {
                    if(root.columnSelectionMode)
                        displayModel.hiddenColumns = [];
                    else
                        displayModel.hiddenColumns = root.hiddenColumns;
                }

                Component.onCompleted:
                {
                    root.populateTableMenu(tableView._tableMenu);

                    root.resizeColumnsToContents();
                    tableView._updateColumnVisibility();
                }

                // This is just a reference to the menu, so we can repopulate it later as necessary
                property Menu _tableMenu
            }

            ScrollBar
            {
                id: horizontalTableViewScrollBar

                anchors.left: tableView.left
                anchors.right: tableView.right
                anchors.rightMargin: verticalTableViewScrollBar.size < 1 ? verticalTableViewScrollBar.width : 0
                anchors.bottom: tableView.bottom

                policy: ScrollBar.AsNeeded
                minimumSize: 0.1
                visible: size < 1.0 // So that it's invisible to mouse clicks

                function scrollBy(pixels)
                {
                    let contentLength = headerView.width / size;
                    position = Utils.clamp(position + (pixels / contentLength), 0, 1 - size);
                }
            }

            ScrollBarCornerFiller
            {
                horizontalScrollBar: horizontalTableViewScrollBar
                verticalScrollBar: verticalTableViewScrollBar
            }

            SlidingPanel
            {
                id: columnSelectionControls
                visible: tableView.visible

                alignment: Qt.AlignTop|Qt.AlignLeft

                anchors.left: parent.left
                anchors.top: parent.top

                initiallyOpen: false
                disableItemWhenClosed: false

                item: Rectangle
                {
                    implicitWidth: layout.width
                    implicitHeight: layout.height
                    width: implicitWidth + (Constants.margin * 2)
                    height: implicitHeight + (Constants.margin * 2)

                    border.color: ControlColors.outline
                    border.width: 1
                    radius: 4
                    color: ControlColors.background

                    RowLayout
                    {
                        id: layout

                        anchors.right: parent.right
                        anchors.bottom: parent.bottom

                        // The RowLayout in a RowLayout is just a hack to get some padding
                        RowLayout
                        {
                            Layout.margins: Constants.padding

                            Button
                            {
                                text: qsTr("Show All")
                                onClicked: { root.showAllColumns(); }
                            }

                            Button
                            {
                                text: qsTr("Hide All")
                                onClicked: { root.hideAllColumns(); }
                            }

                            Button
                            {
                                text: qsTr("Show Calculated")
                                onClicked: { root.showAllCalculatedColumns(); }
                            }

                            Button
                            {
                                text: qsTr("Hide Calculated")
                                onClicked: { root.hideAllCalculatedColumns(); }
                            }

                            FloatingButton
                            {
                                icon.name: "emblem-unreadable"
                                onClicked: { root.columnSelectionMode = false; }
                            }
                        }
                    }
                }
            }

            MouseArea
            {
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                property int previousRow: -1
                property int startRow: -1
                property int endRow: -1
                property bool deselectDrag: false
                anchors.fill: parent

                // Bottom/right margin otherwise clicks don't reach the scrollbars
                anchors.bottomMargin: horizontalTableViewScrollBar.size < 1.0 ? horizontalTableViewScrollBar.height : 0
                anchors.rightMargin: verticalTableViewScrollBar.size < 1.0 ? verticalTableViewScrollBar.width : 0

                visible: !root.columnSelectionMode

                cursorShape: tableView.hoveredLink.length > 0 ?
                    Qt.PointingHandCursor : Qt.ArrowCursor;

                onDoubleClicked: (mouse) =>
                {
                    if(mouse.button !== Qt.LeftButton)
                        return;

                    let clickedRow = tableView.rowAt(mouseY);
                    if(clickedRow < 0)
                        return;

                    let mappedRow = displayModel.sourceRowFor(clickedRow);
                    root.model.moveFocusToNodeForRowIndex(mappedRow);
                }

                onClicked: (mouse) =>
                {
                    root.lastClickedColumn = tableView.columnAt(mouseX);

                    if(mouse.button === Qt.RightButton)
                        root.rightClick();
                }

                onPressed: (mouse) =>
                {
                    if(mouse.button !== Qt.LeftButton)
                        return;

                    if(tableView.hoveredLink.length > 0)
                        mouse.accepted = false;

                    forceActiveFocus();
                    if(tableView.rows === 0)
                        return;

                    let clickedRow = tableView.rowAt(mouseY);
                    if(clickedRow < 0)
                        return;

                    let rowIsSelected = displayModel.isRowSelected(clickedRow);

                    if((mouse.modifiers & Qt.ShiftModifier) && endRow !== -1)
                    {
                        root.selectRows(endRow, clickedRow);
                    }
                    else if((mouse.modifiers & Qt.ControlModifier) && rowIsSelected)
                    {
                        root.deselectRows(clickedRow, clickedRow);
                        deselectDrag = true;
                    }
                    else
                        root.selectRows(clickedRow, clickedRow, !(mouse.modifiers & Qt.ControlModifier));

                    previousRow = startRow = endRow = clickedRow;
                }

                onPositionChanged: (mouse) =>
                {
                    if(mouse.buttons !== Qt.LeftButton)
                        return;

                    let rowUnderCursor = tableView.rowAt(mouseY);
                    if(rowUnderCursor < 0)
                        return;

                    if(rowUnderCursor !== previousRow)
                    {
                        if(deselectDrag)
                            root.deselectRows(startRow, rowUnderCursor);
                        else
                            root.selectRows(startRow, rowUnderCursor);

                        previousRow = endRow = rowUnderCursor;
                    }
                }

                onReleased: (mouse) =>
                {
                    previousRow = -1;
                    deselectDrag = false;
                }

                Keys.onDownPressed: (event) =>
                {
                    if(endRow !== -1 && (endRow + 1) < tableView.rows)
                    {
                        endRow++;
                        arrowPress(event.modifiers);
                    }
                }

                Keys.onUpPressed: (event) =>
                {
                    if(endRow !== -1 && (endRow - 1) >= 0)
                    {
                        endRow--;
                        arrowPress(event.modifiers);
                    }
                }

                function arrowPress(modifier)
                {
                    // Horrible hack to scroll the view
                    let diff = 0;

                    diff = Math.max(endRow - (tableView._bottomLoadedRow - 1) , 0);
                    diff += Math.min(endRow - (tableView._topLoadedRow + 1), 0);
                    tableView.contentY += diff * tableView.rowHeight;

                    // Clamp scrollbar to prevent overscrolling
                    // (scrollbar seems to be the only safe way)
                    verticalTableViewScrollBar.position = Utils.clamp(
                        verticalTableViewScrollBar.position,
                        0, 1.0 - verticalTableViewScrollBar.size);

                    if(modifier & Qt.ShiftModifier)
                    {
                        if(startRow == -1)
                            startRow = endRow;

                        root.selectRows(startRow, endRow, true);
                    }
                    else
                    {
                        startRow = endRow;
                        root.selectRows(endRow, endRow, true);
                    }
                }
            }
        }
    }

    Menu
    {
        id: contextMenu
        Component.onCompleted: { MenuUtils.fitToItems(this); }

        function show()
        {
            root.updateSortActionChecked();
            contextMenu.popup();
        }
    }

    signal rightClick();
    onRightClick:
    {
        if(contextMenu.enabled)
            contextMenu.show();
    }

    function array_move(arr, old_index, new_index)
    {
        if (new_index >= arr.length)
        {
            let k = new_index - arr.length + 1;
            while(k--)
                arr.push(undefined);
        }
        arr.splice(new_index, 0, arr.splice(old_index, 1)[0]);
        return arr; // for testing
    }
}
