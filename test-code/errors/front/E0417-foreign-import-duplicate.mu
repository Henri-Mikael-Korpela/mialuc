package E0417_foreign_import_duplicate

import foreign js "first"
import foreign js "second"

main :: proc() Int ->
    return 0
