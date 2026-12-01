package E0305_import_shadows

import "packages/shadows"

main :: proc() Int ->
    return shadows.doubled(2)
