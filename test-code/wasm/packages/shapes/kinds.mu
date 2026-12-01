// The other file of the package `shapes`.
package shapes

import "mu:math"

Kind :: enum Int ->
    SQUARE
    OTHER

kind_of :: proc(width: Int, height: Int) Kind ->
    if width == height ->
        return Kind.SQUARE
    return .OTHER

/// Gives the longer side. This file imports the library, which `shapes.mu` does not use.
longest_side :: proc(rectangle: Rectangle) Int ->
    return mu.max(rectangle.width, rectangle.height)

kind_name :: proc(kind: Kind) Str ->
    members := type_info_of(Kind).members
    if kind == .SQUARE ->
        return members[0].name
    return members[1].name
