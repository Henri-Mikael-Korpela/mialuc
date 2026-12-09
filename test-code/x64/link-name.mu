// `#(link_name("symbol"))`: a foreign procedure has a name in Mialu that is not the name of the
// symbol that it is imported by. Two names can be of one symbol, each with a signature of its own,
// and the name of the symbol is then free for a procedure of the program. A pointer to such a
// procedure is a pointer to the function of the symbol. The exit code is the number of wrong
// results, 0.

package link_name

import foreign libc
import foreign kernel32 "system:Kernel32.lib"

foreign libc ->
    print :: proc #(link_name("printf")) (format: C_Str, number: Int, expected: Int) Int -> ...
    print_text :: proc #(link_name("printf")) (format: C_Str, text: C_Str) Int -> ...
    show :: proc #(link_name("puts")) (content: C_Str) Int -> ...
    c_abs :: proc #(contextless, link_name("abs")) (value: C_Int) C_Int -> ...

foreign kernel32 ->
    process_id :: proc #(link_name("GetCurrentProcessId")) () U32 -> ...

/// The name of the symbol is a name of the program.
abs :: proc(value: C_Int) C_Int ->
    return c_abs(value)

main :: proc() Int ->
    wrong := 0
    number := cast(Int)abs(-5)
    if number not= 5 ->
        print("result %lld is not %lld\n", number, 5)
        wrong += 1
    pointer := c_abs
    if pointer(-7) not= 7 ->
        show("the pointer is wrong")
        wrong += 1
    if process_id() == 0 ->
        show("the process has no number")
        wrong += 1
    print_text("%s", "link_name: ")
    if wrong == 0 ->
        show("every result is right")
    return wrong
