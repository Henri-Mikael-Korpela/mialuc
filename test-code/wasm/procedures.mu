// Procedures: parameters, results, calls inside calls, recursion, calling a procedure that is
// defined further down in the file, and leaving a procedure that returns nothing early.

package procedure_calls

forty :: proc() Int ->
    return 40

/// A call is an expression, so it can be an operand.
forty_two :: proc() Int ->
    return forty() + 2

double :: proc(n: Int) Int ->
    return n * 2

/// Calls can be nested, the inner one first.
quadruple :: proc(n: Int) Int ->
    return double(double(n))

add :: proc(a: Int, b: Int) Int ->
    return a + b

add_three :: proc(a: Int, b: Int, c: Int) Int ->
    return add(add(a, b), c)

average :: proc(a: Int, b: Int) Int ->
    return add(a, b) / 2

is_even :: proc(n: Int) Bool ->
    return n / 2 * 2 == n

is_positive_even :: proc(n: Int) Bool ->
    return n > 0 and is_even(n)

/// A procedure can return from inside an if statement.
describe :: proc(n: Int) Int ->
    if is_positive_even(n) ->
        return 2
    else if n > 0 ->
        return 1
    return 0

square :: proc(n: Int) Int ->
    return n * n

sum_of_squares :: proc(a: Int, b: Int) Int ->
    first := square(a)
    second := square(b)
    return first + second

/// A procedure can call itself.
factorial :: proc(n: Int) Int ->
    if n <= 1 ->
        return 1
    return n * factorial(n - 1)

fibonacci :: proc(n: Int) Int ->
    if n < 2 ->
        return n
    return fibonacci(n - 1) + fibonacci(n - 2)

last_name :: proc() Str ->
    return "Korpela"

pick_name :: proc(use_last: Bool, first: Str, last: Str) Str ->
    if use_last ->
        return last
    return first

chosen_name :: proc(use_last: Bool) Str ->
    return pick_name(use_last, "Henri", last_name())

/// A procedure can be called above where it is defined.
uses_later :: proc() Int ->
    return defined_later(20)

defined_later :: proc(n: Int) Int ->
    return n + 1

/// A call can be a statement, and then the result is dropped.
ignores_result :: proc(n: Int) Int ->
    double(n)
    return n

/// A procedure that returns nothing is left early with `return` alone, here from the case of a
/// match, and a `return` can be its last statement too.
add_for :: proc(total: ^Int, kind: Int) ->
    match kind ->
        case 1 ->
            total^ += 1
            return
        case ->
            total^ += 10
    total^ += 100
    return

total_of_add_for :: proc(kind: Int) Int ->
    total := 0
    add_for(%total, kind)
    return total

/// Leaves with a `return` while the procedure has an array and a dynamic array in memory, which
/// the `return` gives back, so that any number of calls fit in it.
add_first :: proc(total: ^Int, number: Int) ->
    values := [64]Int { .. = number }
    numbers := [dynamic]Int
    append(%numbers, values[63])
    if numbers[0] > 0 ->
        total^ += numbers[0]
        return
    total^ -= 1

total_of_add_first :: proc(calls: Int) Int ->
    total := 0
    for i in 0..<calls ->
        add_first(%total, 1)
    add_first(%total, 0)
    return total
