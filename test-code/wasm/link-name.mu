// `#(link_name("symbol"))`: a foreign procedure has a name in Mialu that is not the name of the
// property of the JavaScript object that it is imported from. Two names can be of one function,
// each with a signature of its own, and the name of the property is then free for a procedure of
// the program.

package link_name

import foreign js "functions"

foreign js ->
    log_text :: proc #(link_name("log")) (text: Str) -> ...
    log_number :: proc #(link_name("logNumber")) (number: Int) -> ...

/// The name of the property of the object is a name of the program.
log :: proc(number: Int) ->
    log_number(number * 2)

greet :: proc() ->
    log_text("Hello, link name!")
    log(21)
