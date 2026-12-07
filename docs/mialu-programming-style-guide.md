# Mialu Programming Style Guide

This is the official style guide for programming using Mialu programming language.

## Arrays

Pass a whole compile-time array by its name, and write a slicing expression only to pass a part of it, see [Passing arrays to procedures](mialu-programming-language.md#passing-arrays-to-procedures):

```mialu
length, error := mu.file_read_line(input, buffer)
text, is_text := mu.utf8_decode(buffer[:length])
```

`buffer[:]` as an argument says nothing that `buffer` does not. A dynamic array is not a compile-time array, so its elements are passed as `numbers[:]`.

