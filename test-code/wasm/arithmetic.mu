// Arithmetic on integers: the four operators, their precedence, parentheses, and the compound
// assignments.
// Each procedure computes one value that the client script checks.

package integer_arithmetic

add_foo :: proc() Int ->
    x := 4 + 5
    return x

subtract_foo :: proc() Int ->
    x := 5 - 1
    return x

multiply_foo :: proc() Int ->
    x := 6 * 7
    return x

divide_foo :: proc() Int ->
    x := 20 / 4
    return x

/// Multiplication binds tighter than addition, so this is 2 + 12.
precedence_foo :: proc() Int ->
    x := 2 + 3 * 4
    return x

/// Division binds tighter than subtraction, so this is 20 - 3.
precedence_division_foo :: proc() Int ->
    x := 20 - 12 / 4
    return x

/// Parentheses group the sum before the multiplication, so this is 5 * 4.
grouping_foo :: proc() Int ->
    x := (2 + 3) * 4
    return x

/// Operators of one precedence are left associative, and parentheses group them from the right:
/// this is 10 - 3, and not 5.
grouping_right_foo :: proc() Int ->
    x := 10 - (4 - 1)
    return x

/// 100 / (20 / 4) is 20, and not 1.
grouping_division_foo :: proc() Int ->
    x := 100 / (20 / 4)
    return x

/// Parentheses inside each other, around operands that have parameters in them.
grouping_nested_foo :: proc(a: Int, b: Int) Int ->
    return ((a + b) * (a - b) - (b)) * 2

/// Parentheses around what has the order already change nothing, so this is 2 + 12.
grouping_redundant_foo :: proc() Int ->
    x := ((2) + (3 * 4))
    return x

/// A constant that has parentheses is worked out when the program is compiled, to 20.
GROUPED :: (2 + 3) * 4

grouping_constant_foo :: proc() Int ->
    return GROUPED / (GROUPED / 10)

/// `+=` adds to the variable itself. The other compound operators work the same.
add_assign_foo :: proc() Int ->
    x := 4
    x += 5
    return x

divide_assign_foo :: proc() Int ->
    x := 20
    x /= 4
    return x

multiply_assign_foo :: proc() Int ->
    x := 6
    x *= 7
    return x

subtract_assign_foo :: proc() Int ->
    x := 9
    x -= 4
    return x
