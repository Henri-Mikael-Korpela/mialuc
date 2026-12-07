package e0552_context_missing

needs_context :: proc() Int ->
    return 1

alone :: proc #(contextless) () Int ->
    return needs_context()
