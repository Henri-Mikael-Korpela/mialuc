# Error codes

Every error of the compiler has a code of its own, `E` and four digits, such as `E0101`. The code is printed in the first line of the error, see [Errors](mialu-cli.md#errors) for how an error is laid out. A code never changes and is never used again for another error, so it can be searched for, and tools can tell the errors apart. Every code has its own text, and an error that has more to tell than its title also has a note, which says why the rule is as it is, and a help, which says what to do.

The text of the errors is all in [report.c](../src/report.c), where each code is an entry of the catalog, and the codes are in [report.h](../src/report.h). The codes are in ranges, one for each part of the compiler:

| Range | What the errors are about |
|---|---|
| E0001 - E0099 | the command, the files and the system |
| E0101 - E0199 | the tokens: comments, indentation, numbers, runes and strings |
| E0201 - E0299 | the syntax |
| E0301 - E0399 | the packages that a program imports |
| E0401 - E0450 | names, attributes, labels, the statements that jump and type parameters |
| E0451 - E0499 | what is known when the program is compiled: constants and array lengths |
| E0501 - E0599 | what both targets reject: types, calls, structs, matches and unions |
| E0601 - E0699 | what the x64 target rejects, and its limits |
| E0701 - E0799 | what the wasm target rejects, and its limits |
| E0901 - E0999 | the text of a program as WebAssembly text and as assembly |

## E0001 - E0099: the command, the files and the system

These errors have no place in a source: they are about a file as a whole, or about the system.

| Code | Title | When |
|---|---|---|
| E0001 | cannot read the source file | The file does not exist, cannot be opened, or is larger than 1 MiB. |
| E0002 | cannot write the output file | The output file of `build` cannot be written, for example because its directory does not exist. |
| E0003 | cannot find the absolute path of the source file | A `--debug` build names the source file by its absolute path, and the system could not resolve it. |
| E0004 | out of memory | The system did not give the compiler the memory that it allocates when it starts. |
| E0005 | cannot write the assembly to the standard output | `dump-asm` could not write to the standard output. |
| E0006 | cannot write the program to the directory for temporary files | `run` writes the program to a file there, and could not. |
| E0007 | the system cannot start the program | `run` made the file, but the system refused to start it. |
| E0008 | the arguments of the program are longer than the system takes | The command line of the program, with its name, is longer than 32767 characters. |
| E0009 | running a program is only supported on Windows | `run` builds for the `x64-win32` target only. Build the `wasm` target to run a program elsewhere, see [Playground](playground.md). |

## E0101 - E0199: the tokens

These are found first, when the source is split into tokens. See the [specification](mialu-programming-language.md) for the rules of [comments](mialu-programming-language.md#comments), [indentation](mialu-programming-language.md#lines-spaces-and-indentation), [integers](mialu-programming-language.md#integers), [floating-point numbers](mialu-programming-language.md#floating-point-numbers), [characters](mialu-programming-language.md#characters) and [strings](mialu-programming-language.md#strings).

| Code | Title | When |
|---|---|---|
| E0101 | a comment must be valid UTF-8 | A comment has a byte that is not valid UTF-8. |
| E0102 | a documentation comment must be on lines of its own | A `///` comes after code on its line. Use `//` there. |
| E0103 | indentation must use spaces, not tabs | A line is indented with a tab. |
| E0104 | indentation must be a multiple of 4 spaces | A line is indented by a number of spaces that is not a multiple of four. |
| E0105 | 'c' is not a digit of a float literal | A character after the dot of a float literal is not a digit, such as the `f` of `1.5f`. There is no exponent and no suffix. |
| E0106 | a digit separator '_' must be between two digits | A `_` of a float literal is not between two digits, as in `1.5_`. |
| E0107 | float literal is larger than the largest F64 | The value of a float literal is above about 1.8e308. A float literal has at most 128 characters, so this one cannot be made. |
| E0108 | float literal has more than 128 characters | |
| E0109 | 'c' is not a digit of an integer literal | A character is not a digit of its base: `0b102`, `0xfg` or `12a`. |
| E0110 | integer literal has no digits after its prefix | A `0b` or a `0x` without digits. |
| E0111 | a digit separator '_' must be between two digits | A `_` of an integer literal is not between two digits, as in `1__000`, `1_` or `0x_FF`. |
| E0112 | integer literal is larger than the largest Int | The value is above 9223372036854775807. |
| E0113 | a label cannot be a reserved word | A `:` directly followed by a reserved word. |
| E0114 | a rune literal has no character | `''`. |
| E0115 | this is not an escape sequence of a rune | A backslash in a rune that does not make an escape sequence, such as `'\q'`, or one with a number that is not a Unicode character. |
| E0116 | the character of a rune must be valid UTF-8 | |
| E0117 | a rune literal has more than one character | `'ab'`. Write more than one character as a string. |
| E0118 | a rune literal has no closing quote | The rune does not end on its line. |
| E0119 | | Not used any more: a backslash in a string was an error before strings had escape sequences, and a code is never used again. |
| E0120 | a string must be valid UTF-8 | |
| E0121 | string has no closing quote | The string does not end on its line. |
| E0122 | more than 262144 tokens | The compiler reads at most 262144 tokens of a file. |
| E0123 | unexpected character 'c' (0xNN) | A character that cannot start a token. |
| E0124 | this is not an escape sequence of a string | A backslash in a string that does not make an escape sequence, such as `"a\qb"`, or one with a number that is not a Unicode character. A backslash is written `\\`. |
| E0125 | a type parameter cannot be a reserved word | A `$` directly followed by a reserved word, as in `$if`. |

## E0201 - E0299: the syntax

These are found when the tokens are put together into the syntax tree, see the [grammar](../grammar.ebnf). The compiler stops at the first one, so the syntax error is the first place where the source does not fit the grammar, which is not always the place of the mistake: a missing operand is found at the next token.

| Code | Title | When |
|---|---|---|
| E0201 | more than 1048576 syntax tree nodes | The program has more nodes than the compiler allocates. |
| E0202 | unexpected `token` | The token is not what the grammar takes there. The label says what it takes. When the line ends where the grammar wants more, as when a foreign procedure has no `->` and `...`, the token is `end of the line` and the error is at the end of that line, and at the end of the file it is `end of the file`. |
| E0203 | 'return' has no value, but the procedure returns T | A `return` with nothing after it, in a procedure that has a return type. The label says which type was expected. |
| E0204 | 'name' is not an attribute of a procedure | The attributes are `contextless` and, for a foreign procedure, `link_name`. |
| E0205 | the attribute 'link_name' is only for a foreign procedure | `#(link_name("symbol"))` is on a procedure with a body or on a procedure type. |

## E0301 - E0399: the packages that a program imports

These are found when the files of the packages are read and put together, see [Imports](mialu-programming-language.md#imports). An error in an imported file, which does not tokenize or parse, is told by the code of that error, with the path and the lines of the file that has it.

| Code | Title | When |
|---|---|---|
| E0301 | the import 'path' is a loop | The package imports itself, directly or through the packages that it imports. |
| E0302 | cannot read the file of the import 'path' | The file is not in the directory `lib` next to the compiler or in `src/mialu-std` of the project that the compiler was built from, or it is larger than a source can be. |
| E0303 | the import 'path' is not the path of a package | The text of an import is not names and slashes, such as `"world/terrain"`, with a vendor and a colon before them for a file of a library, such as `"mu:filesystem"`. |
| E0304 | the files of 'path' are more than the program can put together | At most 256 files besides the one given, 32 imports below each other, 16777216 bytes of names, and 4096 files in a folder. |
| E0305 | 'name' has the name of a definition of the same package | A parameter, a variable or an iterator of an imported package has the name of a definition of that package, which it would hide. |
| E0306 | the vendor of the import 'path' is not known | The text before the colon is not `mu`, which is the standard library of Mialu. |
| E0307 | the package 'path' has no source files | The folder of the package, below the folder of the program or the one of `--root`, is not there or has no `.mu` files. |
| E0308 | 'name' is not the package of the other files of its folder | The files of a folder that is imported have one package name. |
| E0309 | two packages are called 'name' | The packages of a program, with the package of the program, have different names. |
| E0310 | 'name' is the name of an imported package | A file that imports a package cannot have a parameter, a variable or an iterator with its name, and neither can its package have a definition with it. |
| E0311 | a file of the library cannot import the package 'path' | A file of a library imports files of libraries only. |
| E0312 | the file does not import the package 'name' | Each file imports the packages that it uses itself, also when another file of its package imports them. |

## E0401 - E0450: names, attributes, labels, the statements that jump and type parameters

These are found when the names of the program are resolved, see [Scope resolution](mialu-programming-language.md#scope-resolution), [Attributes](mialu-programming-language.md#attributes), [Labels and scopes](mialu-programming-language.md#labels-and-scopes) and [Defer](mialu-programming-language.md#defer), and when the polymorphic definitions are specialized for the types that they are used with, see [Parametric polymorphism](mialu-programming-language.md#parametric-polymorphism).

| Code | Title | When |
|---|---|---|
| E0401 | 'name' is already defined | Two definitions of the module have the same name. |
| E0402 | cannot find 'name' in this scope | A name is not a variable or a parameter of the procedure, a constant or a global variable. |
| E0403 | parameter 'name' is declared twice | |
| E0404 | parameter 'name' has the name of a constant or a global variable | The parameter would hide it. |
| E0405 | variable 'name' is defined twice | In the same scope. |
| E0406 | variable 'name' has the name of a constant, a global variable or a parameter | The variable would hide it. |
| E0407 | the struct already has a field called 'name' | |
| E0408 | the enum has the member 'name' twice | |
| E0409 | 'name' is not a variable, so it cannot be assigned to | A parameter or a constant is assigned to. |
| E0410 | 'name' is the iterator of a for loop, so it cannot be assigned to | |
| E0411 | 'name' is not a procedure, so it cannot be called | |
| E0412 | the attribute 'name' is given twice | Of a global variable, of a match statement, of a field of a struct or of a procedure. |
| E0413 | 'name' is not an attribute of a global variable | The only one is `static`. |
| E0414 | 'name' is not an attribute of a match statement | The only one is `partial`. |
| E0415 | global variable 'name' must have the attribute #(static) | A global variable has static storage duration. |
| E0416 | the initial value of global variable 'name' is not known when the program is compiled | It must be a constant expression, or a field of the information about a type. |
| E0417 | the program already imports foreign procedures from this target | A program has one `import foreign` for each target. |
| E0418 | the foreign procedure 'name' has no 'import foreign' of its target above it | |
| E0419 | 'break' is not inside a loop or a scope | |
| E0420 | 'name' is not inside a loop | A `continue`, or a `break` of a loop, outside one. |
| E0421 | 'name' cannot leave the statement of a 'defer' | A deferred statement runs while its block is being left. |
| E0422 | the label 'name' is already used by a statement around this one | |
| E0423 | 'name' is not the label of a loop, so 'continue' cannot go on with it | |
| E0424 | 'name' is not the label of a statement around this 'break' or 'continue' | |
| E0425 | 'defer' cannot be inside the statement of another 'defer' | |
| E0426 | 'defer' cannot take this statement | It takes an assignment, a call, or an if, for or scope statement. |
| E0427 | 'return' cannot be inside the statement of a 'defer' | |
| E0428 | the call of 'name' gives a type where a value is wanted | A type, such as `^Int` or `[]Byte`, is an argument only of a type parameter `$T: type_id`, when the call gives every parameter, and of `make`. See [Parametric polymorphism](mialu-programming-language.md#parametric-polymorphism). |
| E0429 | the call of 'name' gives a type parameter something that is not a type | A call that gives every parameter of a polymorphic procedure gives each parameter of the type `type_id` a type, such as `Int`, and not a value. |
| E0430 | the type parameter 'name' is declared twice | A type parameter is declared once, with `$` before its name, and its other uses are written without it. |
| E0431 | 'name' declares a type parameter, which only a parameter of a procedure does | A name with `$` before it outside the parameters of a procedure, such as in the type of a variable. |
| E0432 | the type of the type parameter 'name' of 'name' cannot be deduced from the arguments of the call | No argument says the type, because no parameter has the type parameter in its type, or the type of the argument is not known, such as `nil`. Give every parameter, the type parameters too, as in `zero(Int)`. |
| E0433 | the type parameter 'name' of 'name' is deduced as 'type' and as 'type' | Two arguments give one type parameter different types. |
| E0434 | 'name' is a polymorphic procedure, so it can only be called | A polymorphic procedure has a specialization for each list of types that it is called with, so it has no one value. |
| E0435 | 'type' gives a polymorphic struct another number of type arguments than its N type parameters | A polymorphic struct is written with a type for each of its type parameters, as in `Pair(Int)`, and never without them. |
| E0436 | 'type' gives type arguments to a type that is not a polymorphic struct | Only a struct with type parameters, `struct($T: type_id)`, takes types between parentheses. |
| E0437 | the copies of the polymorphic definitions at 'name' go past a limit of the compiler, N | The specializations need more rounds, copies, nodes or text than the compiler has room for, as a procedure that calls itself with a larger type each time does. |
| E0438 | 'name' is not an attribute | Each name in the attribute list of a field of a struct must be a constant that is defined with `attr`. |
| E0439 | the attribute 'name' is given a different number of arguments than it has parameters | |
| E0440 | the parameter 'name' of an attribute has a type that it cannot have | The type of a parameter is a type that a constant can have, such as `Int`, `Bool` or `Str`. |
| E0441 | an argument of the attribute 'name' is not known when the program is compiled | |
| E0442 | an argument of the attribute 'name' is not of the type of its parameter | A number that does not fit in the type is [E0460](#e0451---e0499-what-is-known-when-the-program-is-compiled). |
| E0443 | the member ID 'name' can only be used in 'x.{id}' and 'type_of(id)' | A member ID stands for a field while the program is compiled. |
| E0444 | 'name' is not a member ID | Only the iterator of 'for id in type_info_of(Type).member_ids ->' is one. |
| E0445 | 'member_ids' can only be gone through by a for statement or counted by 'length_of' | The member IDs are not a value. |
| E0446 | a loop over member IDs cannot have a label, be deferred or be left, at 'name' | The loop is a copy of its block for each field, which is made when the program is compiled. |
| E0447 | the information about this type has no 'name' | A struct has 'name' and 'member_ids', and an enum has 'name' and 'members'. A struct with a union has no 'member_ids'. |
| E0448 | the type that 'type_of' is asked for is not known, or has no name | Give it a variable, a field or a member ID whose type is written. |
| E0449 | 'type_of' gives a type, which cannot be used here | The type of 'type_of' is the subject of a match statement or the argument of a 'type_id' parameter. |
| E0450 | 'name' is not a type, so a match of a type cannot have it as a case | Write a type, or 'case ->' for every other type. |

## E0451 - E0499: what is known when the program is compiled

These are found when the values of [constants](mialu-programming-language.md#constants) are worked out, and when a place needs a value that is known then, such as the length of an array. The place of the error is the name of the definition, or the first name or string of the expression, which is the closest that the syntax tree knows, so the titles that are about an expression say that it is *at* that name.

| Code | Title | When |
|---|---|---|
| E0451 | the constant 'name' is defined in terms of itself | Through any number of other constants. |
| E0452 | the constant expression at 'name' divides by zero | Also for floats, which have an infinity for it in a running program but not in a constant. |
| E0453 | the value of the constant 'name' is not known when the program is compiled | A variable or a call is in the value of a constant. |
| E0454 | an operator of the constant expression at 'name' is given operands that it does not take | Such as `true + 1`, a typed `Byte` in arithmetic, `1 \| 1.5`, or two strings in a comparison with `<`. |
| E0455 | the constant expression at 'name' has a value that does not fit | An Int overflows, or a float is infinite. Constant arithmetic does not wrap around. |
| E0456 | the strings that '++' joins in the constants of the program, at 'name', are too long together | At most 16 MiB together. |
| E0457 | the constant expression at 'name' has more than 1024 nested operators and constants | |
| E0458 | the constant 'name' has a type that a constant cannot have | A constant is an Int, an I32, an I64, a U32, a U64, a Byte, a Rune, an F32, an F64, a type of C, a Bool or a Str. |
| E0459 | the value of the constant 'name' is not of the type of the constant | |
| E0460 | the value at 'name' does not fit in its type | A Byte is a number from 0 to 255, also the code point of a character that is cast to one, such as `cast(Byte)'é'`. A rune is a Byte without a cast only when it is in the ASCII range, from 0 to 127. An integer type holds the numbers of its range, and a C_Int or a C_UInt takes a float only with no fraction, such as `2.0`. |
| E0461 | the operands of '++' at 'name' are not known when the program is compiled | `++` joins strings and runes when the program is compiled. |
| E0462 | the length of an array at 'name' is not known when the program is compiled | |
| E0463 | the length of an array at 'name' must be an integer that is not below zero | |
| E0464 | the argument of 'int_to_str' at 'name' is not known when the program is compiled | |
| E0465 | the shift count at 'name' is below zero | A count that is a constant below zero, also of a number that is not a constant. |
| E0466 | the dynamic array 'name' is not given a value | A variable that is a dynamic array is constructed by its definition. Write `name := make([dynamic]Int, 0)`. |
| E0467 | 'type' cannot be the type of the keys of a map | The keys of a `map[K]V` are `Str`, an integer, `Byte`, `Rune`, `Bool` or an enum. |
| E0468 | the value of a key of a map is not changed with '+=' or another compound assignment | Write `m[key] = m[key] + 1`. |
| E0469 | 'delete_key' takes the address of a map and a key | Write `delete_key(@m, key)`. |
| E0470 | the vector has no component at this index | The components of a `Vec2`, `Vec3` or `Vec4` are numbered from 0. |
| E0471 | a component that is picked when the program runs is not changed with '+=' or another compound assignment | Write `v[i] = v[i] + 1.0`. |
| E0472 | 'name' is a member of a procedure group but is not a procedure | The members of a [procedure group](mialu-programming-language.md#procedure-groups) are procedures that are defined as constants, and not other groups. |
| E0473 | 'name' is a member of the procedure group twice | |
| E0474 | 'name' takes a type, so it cannot be a member of a procedure group | A call of a group picks its procedure by the values that it gives, so no member has `$T: type_id`. |
| E0475 | no procedure of the group 'name' takes the arguments (types) | The number and the types of the arguments must be the ones of a member, and a procedure without a context calls only the members that need none. |
| E0476 | the call of 'name' with (types) fits both 'first' and 'second' | Neither takes the arguments better than the other. Call the one that is meant by its own name, or cast an argument. |
| E0477 | 'name' is a procedure group, so it can only be called | A group is several procedures, so it has no one value. |
| E0478 | 'name' is not a parameter of 'procedure' | An argument with a name is for the parameter of that name, so the name must be one of them. |
| E0479 | the parameter 'name' of 'procedure' is given an argument twice | The arguments without a name are for the first parameters, and an argument with a name is for the parameter that has it, so a parameter gets one only. |
| E0480 | the call of 'name' gives no argument for the parameter 'parameter' | A call with named arguments must give a value for each parameter that has no default value. |
| E0481 | the call of 'name' cannot have named arguments | Only a call of a procedure that the program defines, and that has no type parameter such as `$T: type_id`, has names to give arguments by. |
| E0482 | the default value of 'name' is not of its type, 'type' | A default value is a literal of the type of its parameter, as in `alpha: F64 = 1.0`. |

## E0501 - E0599: what both targets reject

These are found when a target builds the program, and are the same mistake in the program for the `x64-win32` and the `wasm` targets, which is why they have one code. They are about the types of the values, see [Primitive data types](mialu-programming-language.md#primitive-data-types), and about calls, structs, matches and unions. The place of an error is the name that the syntax tree knows, as for [the constants](#e0451---e0499-what-is-known-when-the-program-is-compiled), and the title says so with *at*.

| Code | Title | Details |
|---|---|---|
| E0501 | an operand of arithmetic at 'name' is not of a type that it takes | An operand of arithmetic is an Int, an I32, an I64, a U32, a U64, a C_Int, a C_UInt or a float, and is of the type of the other operand. `%` and `%%` take integers only. |
| E0502 | the element at 'name' is not of the type of the elements of the array |  |
| E0503 | 'name' is not an array or an array slice | Not an array or an array slice. |
| E0504 | the array 'name' must be given an array literal | An array is not copied, so it is defined with an array literal and is not assigned to as a whole. Write an array literal, such as [const]Int { 1, 2 }. |
| E0505 | the array of 'name' has a different number of elements than the length in its type |  |
| E0506 | the call of 'name' has a different number of arguments than the procedure has parameters | A call gives fewer or more arguments than what it calls takes. The error also shows the definition of the procedure, how many arguments it takes and the types of the arguments that the call gives. |
| E0507 | an argument of the call of 'name' is not of the type of its parameter |  |
| E0508 | the procedure 'name' returns no value, so its call cannot be used as one |  |
| E0509 | 'name' does not hold a pointer to a procedure, so it cannot be called |  |
| E0510 | the value cannot be cast to 'name' | A Byte, a Bool, an I32, an I64, a U32, a U64, an Int, a Rune or a float can be cast to Int or I64, an integer or a Rune to a U64, a Byte, a Bool, a U32 or a Rune to a U32, a Byte, a Bool, an I32 or a Rune to an I32, a Byte, an I32, an I64, a U32, an Int or a float to a float, a Byte or a Rune to Rune, a Rune to [4]Byte, and an enum to an integer that holds the number of every member, which is from 0 to the count of the members less one. A type of C is cast like the type that it works like: C_Bool as Bool, C_Int as I32, C_UInt as U32, C_Float as F32 and C_Double as F64. |
| E0511 | a type cannot be compared with the other type | This operand cannot be compared here. Values of different types cannot be compared, except an untyped constant or 'nil' with the type that it fits, a Byte with an ASCII rune, arrays, dynamic arrays or array slices of the same type of elements with each other with == and not=, and those of bytes with an ASCII string that is known when the program is compiled, and only numbers have an order. |
| E0512 | the condition at 'name' is not a Bool | An Int is not converted to a Bool. |
| E0513 | the enum has no member 'name' | Not a member of the enum. |
| E0514 | the enum of 'name' is not known here | Write the member with its enum, as in 'Color.RED', or give it to something that has an enum type. |
| E0515 | a field of 'name' cannot be assigned to | 'name' is a parameter or an iterator, which cannot be assigned to, so neither can its fields. A field of what a pointer points to can be. |
| E0516 | 'name' is a type and not a value | This is a type. |
| E0517 | 'name' is not an Int, so it cannot be an index | Not an Int. |
| E0518 | 'name' is not a Bool, so it cannot be used with 'and', 'or' or 'not' | Not a Bool. |
| E0519 | this case matches a value that a case above it matches already | It could never run for that value. |
| E0520 | 'name' only means something for a match of an enum that has no default case | A match of an enum that has no default case is the only match that must have a case for every value. |
| E0521 | the pattern of the case is not known when the program is compiled | The pattern is a literal, a constant or a member of an enum. |
| E0522 | the pattern of the case is not of the type of what is matched | A string and a Rune are not an Int, a member is of one enum only, a Byte is from 0 to 255 or a rune of ASCII and a range is only for an integer or a Rune. |
| E0523 | the range of the case has no numbers in it, so it could never match | An empty range. |
| E0524 | 'name' cannot be matched | A match takes an integer, a Rune, a Str or an enum. |
| E0525 | 'nil' does not say what 'name' points to | Write the type of the variable, as in 'p : ^Int = nil'. |
| E0526 | 'name' is not a pointer, so '^' cannot follow it | Not a pointer. |
| E0527 | the value assigned through 'name' is not of the type that it points to |  |
| E0528 | 'name' is not an Int, so it cannot be the start or the end of a range | Not an Int. |
| E0529 | mismatched number of values in assignment | define a name for each value, as in 'value, ok := call()', with '_' for one that is not wanted |
| E0530 | 'name' returns a number of values that is not the number of its return types |  |
| E0531 | 'name' returns T, but its return type is U | The title names both types, and the label says which was expected and which was found. A call of a procedure that returns nothing is `no value`. |
| E0532 | 'name' returns a value but has no return type | This has no return type. A procedure that returns nothing is left with `return` alone. |
| E0533 | the field 'name' is given a value twice | Given again here. |
| E0534 | the value of the field 'name' is not of the type of the field |  |
| E0535 | the struct has no field called 'name' | Not a field of the struct. |
| E0536 | the struct with the field 'name' contains itself | A struct that contains itself would never end. Give it a pointer to itself instead. |
| E0537 | type 'name' is not supported by the x64 or wasm target | Not supported. |
| E0538 | the case 'name' is not a member of the enum of the field that the union is matched against | Not a member of the enum. |
| E0539 | 'name' cannot be matched by a union | The field that a union is matched against is a field of the struct, outside of the cases, and of an enum type. |
| E0540 | the field 'name' is in a case of a union, but the struct object is given another member for the field that the union is matched against | This field does not exist there. |
| E0541 | the field 'name' is in a case of a union, so it can only be used where the field that the union is matched against is known to be the member of the case | Use it inside 'if x.kind == .MEMBER ->', and do not change 'x' or 'x.kind' in it. |
| E0542 | the field 'name' is in a case of a union, so the struct object must give the field that the union is matched against a member of the enum that is written out | Write the member, such as '.MEMBER', and not another value. |
| E0543 | variable 'name' is given a value that is not of its type |  |
| E0544 | 'name' can only add to a dynamic array, and its first argument is not the address of one | Not the address of a dynamic array. Write the address of a variable of the type '[dynamic]T', as in 'append(@numbers, 1)': an array, an array slice and any other type cannot be appended to. |
| E0545 | a type cannot be compared with the other type | An array, a dynamic array and an array slice are only compared with their own kind, even when their elements are the same. Compare slices of both instead, as in 'a[:] == b[:]'. |
| E0546 | two arrays of different lengths cannot be compared: N elements and M elements | Each array is labeled with its length, which is known when the program is compiled and is worked out from a constant expression. Compare slices of the parts that have the same length, as in 'a[0:2] == b[0:2]'. |
| E0547 | 'make' cannot make the type at 'name' here | The first argument of `make` is the type of what it makes, which is an array slice, `[]T`, or a dynamic array, `[dynamic]T`. A dynamic array is made only as the value of a variable or of a field of a struct literal, or in a `return`. |
| E0548 | an array and a string of different lengths cannot be compared: N elements and M bytes | The array of bytes and the string are labeled with their lengths. Compare a slice of the array that is as long as the string instead, as in 'a[0:2] == "if"'. |
| E0549 | an operand of a bitwise operator at 'name' is not of a type that it takes | An operand of a bitwise operator is an Int, an I32, an I64, a U32, a U64, a C_Int, a C_UInt, a Byte or a member of an enum, and is of the type of the other operand. Use 'and', 'or' and 'not' for truth values. A shift takes an integer that is not a member of an enum, and its count is an integer. |
| E0550 | a range of N elements cannot be assigned M elements | The range on the left of `=` and the value are labeled with their lengths, which are both known when the program is compiled: those of arrays and of slices with constant bounds. When one is only known when the program runs, the program traps instead. Assign as many elements as the range has. |
| E0551 | the value cannot be transmuted to 'name' | Only a Str can be transmuted, to []Byte, which views the same bytes without a copy. Bytes are not transmuted to a Str, as a Str is always valid UTF-8, so use `mu.utf8_decode`, and any other value is converted with `cast`. |
| E0552 | 'name' needs a context, and a contextless procedure has none | A procedure that is marked `#(contextless)` uses `context`, or calls a procedure that takes it, directly or through a pointer. Mark what is called `#(contextless)` too, or take the mark off the procedure. |
| E0553 | the member 'name' does not have the attribute 'attribute' | A `type_member_get_attr` asks for an attribute that a field of the struct of its loop does not have. Add the attribute to the field, or leave the field out with a match of the type of the member. |
| E0554 | 'type_member_get_attr' is not used as it can be | Give it the member ID of the loop that it is in and an attribute with parameters, and take one value for each parameter. It cannot be a statement on its own. |
| E0555 | the dynamic array that 'name' returns is not kept | The caller of a procedure that returns a dynamic array destroys it, so the call is the value of a new variable or of a field of a struct literal, or it is returned. |
| E0556 | the dynamic array 'name' cannot be returned | A returned dynamic array is backed by an allocator: one that `make` made or that a call returned, a field of a struct, or the empty `[dynamic]T`. The elements of a variable that is defined as `[dynamic]T` are in the temporary storage. |
| E0557 | a key or a value of a map is not of its type in the type of the map | A `map[K]V` has keys of the type `K` and values of the type `V`. |
| E0558 | the value of a key of a map is a copy, which has no address and whose fields are not reached through the map | As in `points[key].x` and `@ages[key]`. Give the value to a variable first. |

## E0601 - E0699: what the x64 target rejects

These are about the `x64-win32` target, see [x64-win32](build-target-x64-win32.md): what it does not build, and its limits. A mistake that both targets reject is in [E0501 - E0599](#e0501---e0599-what-both-targets-reject).

| Code | Title | Details |
|---|---|---|
| E0601 | 'name' has no address | A variable, an element and what a pointer points to have an address, but not a parameter, an iterator, a value that is computed, or an array. |
| E0602 | the parameter 'name' cannot be an array | An array is in the frame of its procedure, so a parameter takes an array slice. Write the type as '[]Type'. |
| E0603 | more than N constants, procedures and strings | The x64 target keeps at most N of them, so that the memory that it needs is known when it starts. |
| E0604 | 'name' has an expression nested deeper than N |  |
| E0605 | the field 'name' is accessed on something that is not a struct or a pointer to one | A struct is held by a variable, a parameter, an element or a pointer. |
| E0606 | the foreign procedure 'name' is declared in a 'foreign js' block | The x64 target imports from 'foreign libc' and from the libraries of the system that an 'import foreign' names. |
| E0607 | the library of the foreign procedure 'name' is not written as a library of the system | There is room for a few libraries. Write it as "system:Name.lib" in its import. |
| E0608 | 'name' must be 'main :: proc() Int ->' | 'main' is a procedure without parameters that returns an Int, which is the exit code. |
| E0609 | a program needs a procedure 'main' to start with | Define it, as in 'main :: proc() Int ->'. |
| E0610 | the match has no case for a member of the enum, and no default case | Add a case for each member, or a default case 'case ->', or write 'match #(partial)' to leave members out. |
| E0611 | the program is larger than N bytes | The compiler allocates the memory for the program once, when it starts. |
| E0612 | 'name' is not a struct that is defined, or the literal without a name is not where a struct is wanted |  |
| E0613 | the literal of 'name' does not give every field a value | Give a value to every field, or leave the braces empty, so that every field has its default value. The message shows the missing fields with their default values, ready to copy, and marks where a value of yours is needed. |
| E0614 | the information about 'name' is not a value | Read a field of it right away, such as '.members' or '.name'. |
| E0615 | 'type_info_of' at 'name' is about a type that the x64 target gives no information about | There is information about an enum and, for 'name' and 'member_ids', a struct. |
| E0616 | 'name' has something that the x64 target does not build yet |  |

## E0701 - E0799: what the wasm target rejects

These are about the `wasm` and `wat` targets, see [WebAssembly](build-target-wasm.md): what they do not build, and their limits. A mistake that both targets reject is in [E0501 - E0599](#e0501---e0599-what-both-targets-reject).

| Code | Title | Details |
|---|---|---|
| E0701 | cannot take the address of 'name' | Only a variable of a procedure, a field or an element of one, and what a pointer points to have an address, and not a parameter, an iterator, a global variable, a value, an array or an array slice. |
| E0702 | an array of 'name' cannot be the type here | A parameter can be an array slice, as in []name, and a global variable can be neither. |
| E0703 | the built-in procedure 'name' is not supported by the wasm target |  |
| E0704 | 'name' is reserved for the memory of the wasm module | Choose another name. |
| E0705 | an expression in 'name' has too many nested operators |  |
| E0706 | the field 'name' is read or assigned through a value that is not a variable, a parameter or an element of an array |  |
| E0707 | the foreign procedure 'name' is declared in a 'foreign libc' block or in one of a library of the system | The wasm target imports from 'foreign js'. |
| E0708 | the match has no case for the member 'name' of the enum | Add a case for it, a default case 'case ->', or write 'match #(partial)' to leave members out. |
| E0709 | the WebAssembly module is larger than N bytes | The compiler allocates the memory for the module once, when it starts. |
| E0710 | 'name' is not a struct or a pointer to one, so it has no fields | Not a struct. |
| E0711 | the literal of 'name' does not give every field a value | Give a value to every field, or leave the braces empty, so that every field has its default value. The message shows the missing fields with their default values, ready to copy, and marks where a value of yours is needed. |
| E0712 | type_info_of('name') exists only when the program is compiled | A global variable can be given that and nothing more. Write a field after it right away, as in type_info_of(name).members. |
| E0713 | there is no information about 'name', which is neither an enum nor a struct |  |
| E0714 | 'name' needs the C library, which the wasm target does not have | A program for WebAssembly uses a procedure of the standard library that calls the C library, such as `mu.sin` of `mu:math`. |

## E0901 - E0999: the text of a program

These are about the `wat` target and `dump-asm`, which format the module or the executable that the compiler wrote as text, see [mialuc](mialu-cli.md). An error that says `internal error` is about the compiler and not about the program: the formatter reads what the compiler wrote itself, so what it cannot read is a bug, which should be reported with the program that has it.

| Code | Title | When |
|---|---|---|
| E0901 | internal error: the WebAssembly module is malformed at byte N | A bug of the compiler. |
| E0902 | internal error: the WebAssembly module cannot be formatted as text at byte N | A bug of the compiler. |
| E0903 | the WebAssembly text is larger than N bytes | The text of the module is more than 256 MiB. |
| E0904 | internal error: the executable is malformed at byte N | A bug of the compiler. |
| E0905 | internal error: the executable cannot be formatted as assembly at byte N | A bug of the compiler. |
| E0906 | the assembly is larger than N bytes | The assembly is more than 256 MiB. |
