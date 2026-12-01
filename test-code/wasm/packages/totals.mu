// The other file of the program's package. It imports what it uses itself: `main.mu` importing
// `shapes` is not an import of this file.
package inventory

import "shapes"

Totals :: struct ->
    wrong: Int
    checked: Int

Fruit :: enum Int ->
    FIG
    PEAR

double :: proc(n: Int) Int ->
    return n * 2

own_kind_name :: proc() Str ->
    members := type_info_of(Fruit).members
    return members[0].name

longest :: proc(rectangle: shapes.Rectangle) Int ->
    return shapes.longest_side(rectangle)

check :: proc(totals: ^Totals, number: Int, expected: Int) ->
    totals.checked += 1
    if number not= expected ->
        totals.wrong += 1

/// Gives the number of results that were checked, and of those that were wrong in the thousands.
report :: proc(totals: ^Totals) Int ->
    return totals.checked + totals.wrong * 1000
