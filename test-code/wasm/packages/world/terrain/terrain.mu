/// A package in a folder below a folder, which imports a package too. Its definitions have names
/// that the program and `shapes` have as well: each is the one of its own package.
package terrain

import "shapes"

Tile :: struct ->
    ground: shapes.Rectangle
    height: Int

made_count #(static) := 100

create :: proc(side: Int) Tile ->
    made_count += 1
    return Tile { ground = shapes.create(side, side), height = side / 2 }

volume :: proc(tile: ^Tile) Int ->
    return shapes.area(tile.ground) * tile.height

/// The program passes procedures of its own to this.
apply :: proc(tile: ^Tile, operation: ^proc(Int) Int) Int ->
    return operation(volume(tile))
