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

import QtQuick
import QtQuick.Controls
import QtQuick.Window
import QtTest

import Graphia.Controls

TestCase
{
    name: "NodeAttributeTableView"
    when: windowShown

    Component { id: tableViewComponent; NodeAttributeTableView {} }

    // A TestCase is invisible, and so would be a view parented to it, receiving no input
    Window
    {
        id: window
        width: 1600
        height: 400
        visible: true
    }

    // Nothing is selected, so the table has columns but no rows
    property var model: null
    property var view: null
    property var headerView: null
    property var tableView: null
    property var horizontalScrollBar: null

    function findAll(item, predicate, found = [])
    {
        if(predicate(item))
            found.push(item);

        for(let child of item.children)
            findAll(child, predicate, found);

        return found;
    }

    function init()
    {
        model = testHelper.nodeAttributeTableModel();
        tryVerify(() => model.columnNames.length > 0);

        view = tableViewComponent.createObject(window.contentItem, {model: model, width: 400, height: 300});

        headerView = findAll(view, item => item instanceof TableView && !item.interactive)[0];
        tableView = findAll(view, item => item instanceof TableView && item.syncView === headerView)[0];
        horizontalScrollBar = findAll(view, item => item instanceof ScrollBar && item.orientation === Qt.Horizontal)[0];
        verify(headerView !== undefined);
        verify(tableView !== undefined);
        verify(horizontalScrollBar !== undefined);

        tryVerify(() => headerView.columns === model.columnNames.length && headerItem(0) !== null);
    }

    function cleanup()
    {
        view.destroy();
        view = null;
        wait(0);

        model.destroy();
        model = null;
    }

    function headerItem(column) { return headerView.itemAtCell(Qt.point(column, 0)); }

    function verifyAtLeftEnd()
    {
        let item = headerItem(0);
        verify(item !== null, "The first column isn't loaded");
        fuzzyCompare(item.x, headerView.contentX, 0.5, "Space before the first column");
    }

    function verifyAtRightEnd()
    {
        let item = headerItem(headerView.columns - 1);
        verify(item !== null, "The last column isn't loaded");
        fuzzyCompare(item.x + item.width, headerView.contentX + headerView.width, 0.5,
            "The last column doesn't end at the right edge");
    }

    // As holding the scroll bar against an end while the table finds its true width
    function dragScrollBarToLeft()
    {
        for(let i = 0; i < 30; i++)
        {
            horizontalScrollBar.position = 0;
            waitForLayout();
        }
    }

    function dragScrollBarToRight()
    {
        for(let i = 0; i < 30; i++)
        {
            horizontalScrollBar.position = 1 - horizontalScrollBar.size;
            waitForLayout();
        }
    }

    function scrollWheel(xDelta)
    {
        for(let i = 0; i < 200; i++)
        {
            mouseWheel(view, view.width * 0.5, view.height * 0.5, xDelta, 0);
            waitForLayout();
        }
    }

    function test_scrollBarReachesBothEnds()
    {
        dragScrollBarToRight();
        verifyAtRightEnd();

        dragScrollBarToLeft();
        verifyAtLeftEnd();
    }

    function test_wheelReachesBothEnds()
    {
        scrollWheel(-120);
        verifyAtRightEnd();

        scrollWheel(120);
        verifyAtLeftEnd();
    }

    function test_noSpaceBeforeFirstColumnAfterResizing()
    {
        dragScrollBarToRight();

        // Widen until the last column shows, which moves the columns right
        let lastColumn = headerView.columns - 1;
        do
        {
            view.width += 20;
            waitForLayout();
        }
        while(headerItem(lastColumn) === null);

        // Then narrow enough to unload it again
        let narrowerWidth = view.width - (headerItem(lastColumn).width + 100);
        while(view.width > narrowerWidth)
        {
            view.width -= 20;
            waitForLayout();
        }

        // In steps, as when dragged by hand
        while(horizontalScrollBar.position > 0)
        {
            horizontalScrollBar.position = Math.max(horizontalScrollBar.position - 0.01, 0);
            waitForLayout();
        }

        dragScrollBarToLeft();
        verifyAtLeftEnd();
    }

    function columnNames()
    {
        return view.columnSelectionMode ? view.columnOrder :
            view.columnOrder.filter(columnName => !view.hiddenColumns.includes(columnName));
    }

    function leftColumnName() { return columnNames()[headerView.leftColumn]; }
    function leftColumnOffset() { return headerView.contentX - headerItem(headerView.leftColumn).x; }

    // TableView lays out in its polish, which happens when the window next renders
    function waitForLayout() { verify(waitForPolish(window)); }

    function setColumnSelectionMode(columnSelectionMode)
    {
        view.columnSelectionMode = columnSelectionMode;
        waitForLayout();
    }

    function clickCheckBox(columnName)
    {
        let item = headerItem(columnNames().indexOf(columnName));
        verify(item !== null, columnName + " isn't loaded");

        let checkBox = findAll(item, child => child instanceof CheckBox)[0];
        verify(checkBox !== undefined);
        let wasChecked = checkBox.checked;
        mouseClick(checkBox);
        verify(checkBox.checked !== wasChecked, columnName + " wasn't toggled");
    }

    function verifyInView(columnName)
    {
        let item = headerItem(columnNames().indexOf(columnName));
        verify(item !== null, columnName + " isn't loaded");
        verify(item.x >= headerView.contentX - 0.5 &&
            item.x + item.width <= headerView.contentX + headerView.width + 0.5, columnName + " isn't in view");
    }

    function test_columnSelectionKeepsScrollPosition()
    {
        view.setHiddenColumns(model.columnNames.filter((name, index) => index % 2 === 0));
        waitForLayout();

        horizontalScrollBar.position = 0.4;
        waitForLayout();

        let columnName = leftColumnName();
        let offset = leftColumnOffset();
        verify(offset > 0);

        setColumnSelectionMode(true);
        compare(leftColumnName(), columnName);
        fuzzyCompare(leftColumnOffset(), offset, 0.5);

        setColumnSelectionMode(false);
        compare(leftColumnName(), columnName);
        fuzzyCompare(leftColumnOffset(), offset, 0.5);
    }

    function test_columnSelectionKeepsScrollPositionWhenEarlierColumnsAreHidden()
    {
        view.setHiddenColumns(model.columnNames.slice(0, 10));
        waitForLayout();

        dragScrollBarToRight();

        let columnName = leftColumnName();
        let offset = leftColumnOffset();

        setColumnSelectionMode(true);
        compare(leftColumnName(), columnName);
        fuzzyCompare(leftColumnOffset(), offset, 0.5);

        setColumnSelectionMode(false);
        compare(leftColumnName(), columnName);
        fuzzyCompare(leftColumnOffset(), offset, 0.5);
    }

    function test_columnSelectionKeepsNearestColumnWhenLeftmostIsHidden()
    {
        setColumnSelectionMode(true);
        horizontalScrollBar.position = 0.3;
        waitForLayout();

        let allColumnNames = columnNames();
        let column = headerView.leftColumn;
        view.setColumnVisibility(allColumnNames[column], false);

        setColumnSelectionMode(false);
        compare(leftColumnName(), allColumnNames[column + 1]);
        fuzzyCompare(leftColumnOffset(), 0, 0.5);
    }

    function test_columnSelectionKeepsLastShownColumnInView()
    {
        let lastColumnName = model.columnNames[model.columnNames.length - 1];
        view.setHiddenColumns([lastColumnName]);
        waitForLayout();

        setColumnSelectionMode(true);
        dragScrollBarToRight();
        clickCheckBox(lastColumnName);
        dragScrollBarToLeft();

        setColumnSelectionMode(false);
        verifyInView(lastColumnName);
        verifyAtRightEnd();
    }

    function test_columnSelectionKeepsLastShownColumnInViewWithFractionalWidths()
    {
        tableView.userColumnWidths = model.columnNames.map((name, index) => 120.6 + (index * 7.3));
        tableView.forceLayoutSafe();
        waitForLayout();

        test_columnSelectionKeepsLastShownColumnInView();
    }

    function test_columnSelectionKeepsShownColumnInViewWhenMostAreHidden()
    {
        view.setHiddenColumns(model.columnNames.slice(5));
        waitForLayout();

        setColumnSelectionMode(true);
        horizontalScrollBar.position = 0.85 * (1 - horizontalScrollBar.size);
        waitForLayout();

        // The rightmost column that can be clicked
        let column = headerView.rightColumn;
        let item = headerItem(column);
        if(item.x + item.width > headerView.contentX + headerView.width)
            column--;

        let columnName = columnNames()[column];
        clickCheckBox(columnName);

        setColumnSelectionMode(false);
        verifyInView(columnName);
    }

    function test_columnSelectionKeepsScrollPositionWhenLastShownColumnIsInView()
    {
        let columnName = model.columnNames[1];
        view.setHiddenColumns([columnName]);
        waitForLayout();

        setColumnSelectionMode(true);
        clickCheckBox(columnName);

        setColumnSelectionMode(false);
        verifyAtLeftEnd();
        verifyInView(columnName);
    }

    function test_columnSelectionLeavesNoSpaceAfterLastColumn()
    {
        setColumnSelectionMode(true);
        dragScrollBarToRight();

        let allColumnNames = columnNames();
        for(let column = headerView.leftColumn + 1; column < allColumnNames.length - 1; column++)
            view.setColumnVisibility(allColumnNames[column], false);

        setColumnSelectionMode(false);
        verifyAtRightEnd();
    }

    function test_columnSelectionKeepsScrollPositionWithRows()
    {
        testHelper.selectAllTableNodes(model);
        tryVerify(() => view.rowCount > 0);

        test_columnSelectionKeepsScrollPosition();
        fuzzyCompare(tableView.contentX, headerView.contentX, 0.5, "The rows aren't scrolled with the header");
    }

    function test_resizingColumnsToContentsIgnoresReplacedCells()
    {
        failOnWarning(/ReferenceError/);

        testHelper.selectAllTableNodes(model);
        tryVerify(() => view.rowCount > 0);
        waitForLayout();

        view.resizeColumnsToContents();

        // Sorting replaces the cells
        for(const columnName of model.columnNames.slice(0, 3))
        {
            view.sortIndicatorColumn = columnName;
            waitForLayout();
        }

        view.resizeColumnsToContents();
    }

    function test_arrowKeysKeepRowInViewAfterReselecting()
    {
        view.height = 150;
        testHelper.selectAllTableNodes(model);
        tryVerify(() => view.rowCount > 0);
        waitForLayout();

        tableView.contentY = tableView.contentHeight - tableView.height;
        waitForLayout();
        compare(tableView.bottomRow, tableView.rows - 1);

        // Selecting in the graph replaces the rows and scrolls back to the first
        testHelper.selectAllTableNodes(model);
        tryCompare(tableView, "topRow", 0);
        verify(tableView.bottomRow < tableView.rows - 1);

        window.requestActivate();
        mouseClick(tableView, 10, tableView.rowHeight * 0.5);
        compare(view.selectedRows.slice(), [0]);
        tryVerify(() => window.activeFocusItem?.activeFocus ?? false);

        for(let row = 1; row < tableView.rows; row++)
        {
            keyClick(Qt.Key_Down);
            waitForLayout();
            compare(view.selectedRows.slice(), [row]);

            let y = row * tableView.rowHeight;
            verify(y >= tableView.contentY && y + tableView.rowHeight <= tableView.contentY + tableView.height,
                "Row " + row + " isn't in view");
        }
    }

    function test_calculatedColumnCommandsKeepOtherHiddenColumns()
    {
        let calculatedColumns = model.columnNames.filter(name => model.columnIsCalculated(name));
        let userColumn = model.columnNames.find(name => !model.columnIsCalculated(name));
        verify(calculatedColumns.length > 0);
        verify(userColumn !== undefined);

        view.setColumnVisibility(userColumn, false);

        view.hideAllCalculatedColumns();
        compare(view.hiddenColumns.slice().sort(), [userColumn, ...calculatedColumns].sort());

        view.showAllCalculatedColumns();
        compare(view.hiddenColumns.slice(), [userColumn]);
    }
}
