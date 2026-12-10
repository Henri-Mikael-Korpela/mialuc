package E0714_wasm_library_procedure_unsupported

import "mu:math"

main :: proc() Int ->
    x := mu.sin(1.0)
    return 0
