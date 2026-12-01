package E0701_wasm_address_invalid

Point :: struct ->
    x: Int
    y: Int

f :: proc(p: Point) ->
    q := %p.x

main :: proc() Int ->
    return 0
