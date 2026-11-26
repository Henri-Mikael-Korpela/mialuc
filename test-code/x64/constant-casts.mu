package constant_casts

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

/// A `Rune` that is known when the program is compiled is cast to an integer type in a constant,
/// and the constant has the type that is named. The exit code of the program is the number of wrong
/// results, 0.
SPACE :: cast(Int)' '
LETTER : Byte : cast(Byte)'a'
LATIN : Byte : cast(Byte)'é'
WIDE :: cast(I32)'芋'
EMOJI :: cast(U64)'🚀'
SMALL : U32 : cast(U32)'A'
LONG : I64 : cast(I64)'Z'
NEXT :: SPACE + 1
FIRST : Rune : 'A'
FIRST_NUMBER :: cast(Int)FIRST

/// The constant is used as a length of an array, and as a case of a match.
LENGTH :: cast(Int)'\x08'
LAST :: 'z'

Pair :: struct ->
    first: Byte
    second: I32

/// A return value.
question_mark :: proc() Byte ->
    return cast(Byte)'?'

number_of :: proc(b: Byte) Int ->
    return cast(Int)b

/// In a procedure, the cast of a rune that is known is a constant too, wherever it stands: the
/// value of a variable, an assignment, a return value, an argument, an element and a field.
casts_in_procedure :: proc() Int ->
    typed : Byte = cast(Byte)'.'
    inferred := cast(Byte)'é'
    assigned : Byte = 0
    assigned = cast(Byte)'+'
    elements := [3]Byte { cast(Byte)'a', cast(Byte)'b', cast(Byte)LAST }
    pair := Pair { first = cast(Byte)'/', second = cast(I32)'芋' }
    count := 0
    if typed == 46 and inferred == 233 and assigned == 43 ->
        count += 1
    if elements[0] == 97 and elements[2] == 122 and pair.first == 47 and pair.second == 33419 ->
        count += 10
    if number_of(cast(Byte)'A') == 65 and number_of(question_mark()) == 63 ->
        count += 100
    if typed == cast(Byte)'.' and typed not= cast(Byte)',' ->
        count += 1000
    // The other integer types, and arithmetic of the constants.
    rocket := cast(U64)'🚀'
    capital_a := cast(U32)'A'
    capital_z := cast(I64)'Z'
    after_a := cast(Int)'a' + 1
    if cast(Int)rocket == 128640 and cast(Int)capital_a == 65 and cast(Int)capital_z == 90 and after_a == 98 ->
        count += 10000
    // The pattern of a case is a constant.
    match typed ->
        case cast(Byte)'.' ->
            count += 100000
        case ->
            count += 0
    return count

check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

class_of :: proc(number: Int) Int ->
    match number ->
        case SPACE ->
            return 1
        case FIRST_NUMBER ->
            return 2
        case ->
            return 0

main :: proc() Int ->
    wrong := 0
    wrong += check("a space is %lld", SPACE, 32)
    wrong += check("a is the Byte %lld", cast(Int)LETTER, 97)
    wrong += check("é is the Byte %lld", cast(Int)LATIN, 233)
    wrong += check("芋 is the I32 %lld", cast(Int)WIDE, 33419)
    wrong += check("the rocket is the U64 %lld", cast(Int)EMOJI, 128640)
    wrong += check("A is the U32 %lld", cast(Int)SMALL, 65)
    wrong += check("Z is the I64 %lld", cast(Int)LONG, 90)
    wrong += check("a space and one is %lld", NEXT, 33)
    wrong += check("the number of a constant rune is %lld", FIRST_NUMBER, 65)
    values := [LENGTH]Byte { .. = 0 }
    wrong += check("an array of the length of a cast has %lld", length_of(values), 8)
    wrong += check("a match on the space is %lld", class_of(32), 1)
    wrong += check("a match on A is %lld", class_of(65), 2)
    wrong += check("a match on another is %lld", class_of(7), 0)
    wrong += check("casts in a procedure are %lld", casts_in_procedure(), 111111)
    return wrong
