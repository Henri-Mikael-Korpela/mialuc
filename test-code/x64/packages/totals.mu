// The other file of the program's package. It imports what it uses itself: `main.mu` importing
// `shapes` is not an import of this file.
package inventory

import "shapes"
import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int, expected: Int) Int -> ...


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
        printf("result %lld is not %lld\n", number, expected)
        totals.wrong += 1

report :: proc(totals: ^Totals) Int ->
    printf("%lld results checked, %lld wrong\n", totals.checked, totals.wrong)
    return totals.wrong
