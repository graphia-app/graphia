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
import QtTest

import Graphia

TestCase
{
    name: "AddBookmark"
    when: windowShown
    width: 400
    height: 100
    visible: true

    readonly property Document document: testHelper.clusteredDocument

    Component { id: addBookmarkComponent; AddBookmark { document: testHelper.clusteredDocument } }

    function test_addedOnceNotBusy()
    {
        let addBookmark = createTemporaryObject(addBookmarkComponent, this);
        addBookmark.show();
        keyClick(Qt.Key_B);

        document.startTestCommand();
        verify(document.busy);
        keyClick(Qt.Key_Return);
        verify(addBookmark.showing);
        compare(document.bookmarks, []);

        document.cancelCommand();
        tryCompare(document, "busy", false);
        keyClick(Qt.Key_Return);
        verify(!addBookmark.showing);
        compare(document.bookmarks, ["b"]);

        document.removeBookmarks(["b"]);
    }
}
