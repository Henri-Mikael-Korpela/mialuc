/// A program of several packages. `main.mu` and `totals.mu` are the package of the program,
/// `shapes/` and `world/terrain/` are packages that it imports. The exit code is the number of
/// wrong results, 0.
package inventory

import "shapes"
import "world/terrain"

/// The program's own `made_count` and `create` are apart from those of the packages.
made_count :: 7

/// An attribute of a package is attached with the name of the package before it.
Name_Of_Side :: struct ->
    side #(shapes.label("side" ++ int_to_str(made_count))): Int

create :: proc(side: Int) Int ->
    return side + made_count

/// `report` and `Totals` are in `totals.mu`, which is part of the package of this file.
run :: proc() Int ->
    totals := Totals { wrong = 0, checked = 0 }
    rectangle := shapes.create(3, 4)
    square := shapes.create(5, 5)
    check(@totals, shapes.area(rectangle), 12)
    check(@totals, shapes.longest_side(rectangle), 4)
    check(@totals, shapes.made_count, 2)
    check(@totals, length_of(shapes.kind_name(square.kind)), 6)
    check(@totals, cast(Int)(rectangle.kind == shapes.Kind.OTHER), 1)
    check(@totals, longest(square), 5)
    tile := terrain.create(4)
    check(@totals, terrain.volume(@tile), 32)
    check(@totals, terrain.apply(@tile, double), 64)
    check(@totals, terrain.made_count, 101)
    check(@totals, shapes.made_count, 3)
    check(@totals, create(1), 8)
    heights := [const]Int { tile.height, 9 }
    check(@totals, shapes.first_of(heights), 2)
    tiles := [const]terrain.Tile { tile }
    first := shapes.first_of(tiles)
    check(@totals, first.ground.width, 4)
    check(@totals, length_of(own_kind_name()), 3)
    named := Name_Of_Side { side = 6 }
    check(@totals, named.side, 6)
    return report(@totals)

main :: proc() Int ->
    return run()
