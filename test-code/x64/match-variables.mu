// A `Str` can be matched against what a variable, or a field of one, holds. Such cases are tried
// from the top, and compare the bytes.
// The exit code of the program is the number of wrong results, 0.

package match_variables

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...

Road :: struct ->
    kind: Str
    other: Str

default_kind #(static) := "path"

/// 1 for the kind that is wanted, 2 for the other one, 3 for a literal and 0 for none of them.
against_parameters :: proc(text: Str, wanted: Str, other: Str) Int ->
    match text ->
        case wanted ->
            return 1
        case other ->
            return 2
        case "literal" ->
            return 3
        case ->
            return 0

/// Cases are tried from the top, so a variable that holds what a literal below it says wins.
first_wins :: proc(text: Str, wanted: Str) Int ->
    match text ->
        case wanted ->
            return 1
        case "literal" ->
            return 2
        case ->
            return 0

against_fields :: proc(text: Str, road: Road, pointer: ^Road) Int ->
    match text ->
        case road.kind ->
            return 1
        case pointer.other ->
            return 2
        case ->
            return 0

against_global :: proc(text: Str) Int ->
    match text ->
        case default_kind ->
            return 1
        case ->
            return 0

/// Both variables share one block, and there is no default case.
shared_block :: proc(text: Str, first: Str, second: Str) Int ->
    result := 0
    match text ->
        case first ->
        case second ->
            result = 1
    return result

wrong_results :: proc() Int ->
    wrong := 0
    road := Road{ kind = "service", other = "track" }

    if not (against_parameters("residential", "residential", "service") == 1) ->
        wrong += 1
    if not (against_parameters("service", "residential", "service") == 2) ->
        wrong += 1
    if not (against_parameters("literal", "residential", "service") == 3) ->
        wrong += 1
    if not (against_parameters("residentiaL", "residential", "service") == 0) ->
        wrong += 1
    if not (against_parameters("res", "residential", "service") == 0) ->
        wrong += 1
    if not (against_parameters("", "", "service") == 1) ->
        wrong += 1
    if not (against_parameters("", "a", "") == 2) ->
        wrong += 1
    if not (against_parameters("", "a", "b") == 0) ->
        wrong += 1
    if not (against_parameters("same", "same", "same") == 1) ->
        wrong += 1
    if not (first_wins("literal", "literal") == 1) ->
        wrong += 1
    if not (first_wins("literal", "other") == 2) ->
        wrong += 1
    if not (against_fields("service", road, @road) == 1) ->
        wrong += 1
    if not (against_fields("track", road, @road) == 2) ->
        wrong += 1
    if not (against_fields("lane", road, @road) == 0) ->
        wrong += 1
    if not (against_global("path") == 1) ->
        wrong += 1
    if not (against_global("road") == 0) ->
        wrong += 1
    if not (shared_block("b", "a", "b") == 1) ->
        wrong += 1
    if not (shared_block("c", "a", "b") == 0) ->
        wrong += 1

    // A loop variable, which holds another string on each pass.
    names := [3]Str{ "ab", "cd", "ef" }
    found := 0
    for name in names ->
        match "cd" ->
            case name ->
                found += 1
            case road.kind ->
                wrong += 1
    if not (found == 1) ->
        wrong += 1
    return wrong

main :: proc() Int ->
    wrong := wrong_results()
    printf("wrong results: %lld\n", wrong)
    return wrong
