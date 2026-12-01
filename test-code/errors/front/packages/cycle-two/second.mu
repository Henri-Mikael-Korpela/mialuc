package cycle_two

// The package that imports this one cannot be imported by it.
import "packages/cycle-one"

second :: proc() Int ->
    return cycle_one.first()
