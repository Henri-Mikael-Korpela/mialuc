package errors_imported

/// The error is in this file, whose definitions are given the name of their package.
wrong :: proc() Int ->
    return add(1, true)
