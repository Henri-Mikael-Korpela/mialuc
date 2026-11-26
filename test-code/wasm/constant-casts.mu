package constant_casts

/// A `Rune` that is known when the program is compiled is cast to an integer type in a constant,
/// and the constant has the type that is named.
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

space :: proc() Int ->
    return SPACE

letter :: proc() Int ->
    return cast(Int)LETTER

latin :: proc() Int ->
    return cast(Int)LATIN

wide :: proc() Int ->
    return cast(Int)WIDE

emoji :: proc() Int ->
    return cast(Int)EMOJI

small :: proc() Int ->
    return cast(Int)SMALL

long :: proc() Int ->
    return cast(Int)LONG

next :: proc() Int ->
    return NEXT

first_number :: proc() Int ->
    return FIRST_NUMBER

array_length :: proc() Int ->
    values := [LENGTH]Byte { .. = 0 }
    return length_of(values)

/// A match on the constants.
class_of :: proc(number: Int) Int ->
    match number ->
        case SPACE ->
            return 1
        case FIRST_NUMBER ->
            return 2
        case ->
            return 0
