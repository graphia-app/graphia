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
import QtQuick.Window
import QtTest

import Graphia.Controls

TestCase
{
    name: "DataTable"
    when: windowShown

    Component { id: dataTableComponent; DataTable {} }

    // A TestCase is invisible, and so would be a table parented to it, receiving no input
    Window
    {
        id: window
        width: 800
        height: 400
        visible: true
    }

    property var model: null
    property var table: null
    property var headerView: null
    property var tableView: null

    function find(item, predicate)
    {
        if(predicate(item))
            return item;

        for(let child of item.children)
        {
            let found = find(child, predicate);
            if(found !== null)
                return found;
        }

        return null;
    }

    function init()
    {
        model = testHelper.enrichmentTableModel("Age", "Country");
        table = dataTableComponent.createObject(window.contentItem, {model: model, width: 800, height: 400});

        headerView = find(table, item => item instanceof TableView && !item.interactive);
        verify(headerView !== null);
        tableView = find(table, item => item instanceof TableView && item.interactive);
        verify(tableView !== null);
        tryVerify(() => headerItem(0) !== null);
        verify(waitForPolish(window));
    }

    function cleanup()
    {
        table.destroy();
        table = null;
        wait(0);

        model.destroy();
        model = null;
    }

    function headerItem(column) { return headerView.itemAtCell(Qt.point(column, 0)); }

    function findDivider(column)
    {
        let divider = find(headerItem(column), item => item instanceof MouseArea && item.cursorShape === Qt.SizeHorCursor);
        verify(divider !== null);

        return divider;
    }

    function dragDivider(column, distance)
    {
        let divider = findDivider(column);
        let position = divider.mapToItem(table, divider.width * 0.5, divider.height * 0.5);

        mousePress(table, position.x, position.y);
        for(let i = 1; i <= distance; i++)
            mouseMove(table, position.x + i, position.y, -1, Qt.LeftButton);
        mouseRelease(table, position.x + distance, position.y);
    }

    function verifyOnlyOverlongTextIsTruncated()
    {
        for(let row = 1; row <= table.bottomRow; row++)
        {
            for(let column = table.leftColumn; column <= table.rightColumn; column++)
            {
                let cell = tableView.itemAtCell(Qt.point(column, row));
                verify(cell !== null);

                let label = find(cell, item => item instanceof Text);
                if(label.implicitWidth !== label.width)
                    compare(label.truncated, label.implicitWidth > label.width, label.text);
            }
        }
    }

    function test_draggingDividerResizesColumn()
    {
        let width = headerItem(0).width;
        dragDivider(0, 50);
        fuzzyCompare(headerItem(0).width, width + 50, 4);
    }

    function test_resizingColumnsOnlyTruncatesOverlongText()
    {
        testHelper.fillEnrichmentTable(model);
        tryVerify(() => table.bottomRow > 1);

        table.resizeVisibleColumnsToContents();
        verify(waitForPolish(window));
        verifyOnlyOverlongTextIsTruncated();

        for(let i = 0; i < 3; i++)
        {
            dragDivider(0, 100);
            verify(waitForPolish(window));
            verifyOnlyOverlongTextIsTruncated();
        }
    }

    function test_sortingAndFilteringKeepColumnWidths()
    {
        testHelper.fillEnrichmentTable(model);
        tryVerify(() => table.bottomRow > 1);

        dragDivider(0, 50);
        let width = headerItem(0).width;

        model.sortColumn = 1;
        verify(waitForPolish(window));
        compare(headerItem(0).width, width);

        model.ascendingSortOrder = false;
        verify(waitForPolish(window));
        compare(headerItem(0).width, width);

        model.enrichedOnly = false;
        verify(waitForPolish(window));
        compare(headerItem(0).width, width);
    }

    // As when double clicking with an unsteady hand
    function test_slightMovementOnDividerKeepsColumnWidth()
    {
        let width = headerItem(0).width;
        dragDivider(0, 5);
        compare(headerItem(0).width, width);
    }
    function test_doubleClickingDividerFitsHeaderWithoutRows()
    {
        compare(model.rowCount(), 1);

        let width = headerItem(0).width;
        dragDivider(0, 50);
        verify(headerItem(0).width > width);

        let divider = findDivider(0);
        mouseDoubleClickSequence(divider, divider.width * 0.5, divider.height * 0.5);
        tryVerify(() => headerItem(0).width === width);
    }
}
