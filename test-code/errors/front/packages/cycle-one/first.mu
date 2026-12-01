package cycle_one

import "packages/cycle-two"

first :: proc() Int ->
    return cycle_two.second()
