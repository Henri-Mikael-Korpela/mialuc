package E0301_import_cycle

import "packages/cycle-one"

main :: proc() Int ->
    return cycle_one.first()
