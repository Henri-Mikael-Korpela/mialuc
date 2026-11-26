// Byte: an 8-bit value from 0 to 255. An integer literal from 0 to 255 is a Byte where a Byte is
// wanted, `cast(Int)` makes an Int of a Byte and `try_int_to_byte` makes a Byte of an Int that is
// from 0 to 255. Bytes are
// compared with the six comparison operators, but there is no arithmetic on them: it is done with
// Int values. An array of Byte takes one byte of memory for each element.

package byte_values

/// A Byte is given an integer literal from 0 to 255.
byte_variable :: proc() Int ->
    b : Byte = 200
    return cast(Int)b

/// The types are those of the two values of try_int_to_byte, a Byte and a Bool. A number that is
/// not from 0 to 255 has no Byte, and gives -1 here.
byte_from_int :: proc(n: Int) Int ->
    b, is_byte := try_int_to_byte(n)
    if not is_byte ->
        return -1
    return cast(Int)b

/// A variable that has a type and no value is 0.
default_byte :: proc() Int ->
    b : Byte
    return cast(Int)b

/// Bytes are compared as numbers from 0 to 255, so 200 is above 100.
compare_bytes :: proc() Int ->
    small : Byte = 100
    large : Byte = 200
    result := 0
    if small < large ->
        result += 1
    if large > small ->
        result += 10
    if small == 100 ->
        result += 100
    if 200 not= large ->
        result += 1000
    if small >= large ->
        result += 10000
    return result

/// A Byte can be a parameter and a result.
next_byte :: proc(b: Byte) Byte ->
    next, is_byte := try_int_to_byte(cast(Int)b + 1)
    if not is_byte ->
        return 0
    return next

/// A literal is a Byte as a result and as an argument as well.
always_seven :: proc() Byte ->
    return 7

use_literal_argument :: proc() Int ->
    return cast(Int)next_byte(41)

/// The elements of an array of Byte are one byte each.
sum_of_array :: proc() Int ->
    a := [4]Byte { 72, 105, 33, 10 }
    total := 0
    for b in a ->
        total += cast(Int)b
    return total

array_element_assignment :: proc() Int ->
    a := [3]Byte { 1, 2, 3 }
    a[1] = 255
    a[2] = next_byte(a[0])
    return cast(Int)a[0] * 10000 + cast(Int)a[1] * 10 + cast(Int)a[2]

/// An array slice of Byte is a view of bytes.
sum_of_bytes :: proc(bytes: []Byte) Int ->
    total := 0
    for b in bytes ->
        total += cast(Int)b
    return total

sum_of_slice :: proc() Int ->
    a := [const]Byte { 10, 20, 30, 40, 50 }
    return sum_of_bytes(a[1:4])

/// Writes into a slice of bytes.
fill :: proc(bytes: []Byte, value: Byte) ->
    for i in 0..<length_of(bytes) ->
        bytes[i] = value

fill_with_seven :: proc() Int ->
    a := [const]Byte { 1, 2, 3, 4 }
    fill(a[1:3], 7)
    return sum_of_bytes(a)

/// Takes the bytes that JavaScript wrote to the memory of the module.
count_above :: proc(bytes: []Byte, limit: Byte) Int ->
    count := 0
    for b in bytes ->
        if b > limit ->
            count += 1
    return count

/// A struct can have a field of Byte.
Pixel :: struct ->
    red: Byte
    green: Byte
    blue: Byte
    alpha: Int

brightness :: proc() Int ->
    p := Pixel { red = 10, green = 20, blue = 30, alpha = 5 }
    p.green = 250
    return cast(Int)p.red + cast(Int)p.green + cast(Int)p.blue + p.alpha

pixels_in_array :: proc() Int ->
    a := [2]Pixel { Pixel { red = 1, green = 0, blue = 0, alpha = 0 }, Pixel { red = 2, green = 0, blue = 9, alpha = 0 } }
    a[0].blue = 100
    return cast(Int)a[0].blue + cast(Int)a[1].red + cast(Int)a[1].blue

/// A pointer to a Byte points to a variable or to an element.
pointer_to_byte :: proc() Int ->
    b : Byte = 1
    p := %b
    p^ = 99
    return cast(Int)b

pointer_to_element :: proc() Int ->
    a := [3]Byte { 5, 6, 7 }
    p := %a[1]
    tenfold, is_byte := try_int_to_byte(cast(Int)p^ * 10)
    if is_byte ->
        p^ = tenfold
    return cast(Int)a[0] * 10000 + cast(Int)a[1] * 100 + cast(Int)a[2]

/// A global variable can be a Byte.
level #(static) : Byte = 3

raise_level :: proc() Int ->
    level = next_byte(level)
    return cast(Int)level

/// Bytes are not Int values: try_int_to_byte says false for a number that is not from 0 to 255, and
/// then the Byte that it gives is 0.
has_byte :: proc(n: Int) Bool ->
    _, is_byte := try_int_to_byte(n)
    return is_byte

byte_or_zero :: proc(n: Int) Int ->
    b, _ := try_int_to_byte(n)
    return cast(Int)b

/// `cast(Int)` also makes an Int of a Bool, which is 1 for true and 0 for false, and of an Int,
/// which stays as it is. Only a conversion that loses nothing is a cast.
cast_bool_and_int :: proc() Int ->
    yes := true
    no := false
    n := 40
    return cast(Int)yes * 100 + cast(Int)no * 10 + cast(Int)n + cast(Int)2
