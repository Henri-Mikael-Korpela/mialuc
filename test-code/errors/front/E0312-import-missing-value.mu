package E0312_import_missing_value

import "packages/uses-metres"

// `uses_metres` imports `metres`, which does not import it for this file.

main :: proc() Int ->
    return metres.WIDTH
