package E0418_foreign_import_missing_in_file

import "packages/foreign-in-file"

main :: proc() Int ->
    return foreign_in_file.length("abc")
