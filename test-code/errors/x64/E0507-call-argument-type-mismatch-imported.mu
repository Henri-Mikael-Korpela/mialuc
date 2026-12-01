package E0507_call_argument_type_mismatch_imported

import "packages/errors-imported"

main :: proc() Int ->
    return errors_imported.wrong()
