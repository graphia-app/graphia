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

import Graphia.Utils

TestCase
{
    name: "Int64Validator"

    TextInput
    {
        id: textInput
        validator: Int64Validator {}
    }

    function test_acceptableInput_data()
    {
        return [
            {tag: "integer", text: "42", expected: true},
            {tag: "negative", text: "-42", expected: true},
            {tag: "largest", text: "9223372036854775807", expected: true},
            {tag: "smallest", text: "-9223372036854775808", expected: true},
            {tag: "beyond 64 bits", text: "9223372036854775808", expected: false},
            {tag: "decimal", text: "1.5", expected: false},
            {tag: "leading space", text: " 42", expected: false},
            {tag: "trailing space", text: "42 ", expected: false},
            {tag: "text", text: "abc", expected: false},
            {tag: "sign", text: "-", expected: false},
            {tag: "empty", text: "", expected: false}
        ];
    }

    function test_acceptableInput(data)
    {
        textInput.text = data.text;
        compare(textInput.acceptableInput, data.expected);
    }
}
