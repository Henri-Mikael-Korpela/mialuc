// A Rune is matched with runes, and with ranges of them. JavaScript passes a Rune as its code point.
const code = (character) => character.codePointAt(0);
console.log("The UTF-8 of 'a', 'é', '€' and '😀' takes 1, 2, 3 and 4 bytes:",
    utf8_length(code("a")), utf8_length(code("é")), utf8_length(code("€")), utf8_length(code("😀")));
console.log("The last characters of 1, 2, 3 and 4 bytes:", utf8_length(0x7f), utf8_length(0x7ff),
    utf8_length(0xffff), utf8_length(0x10ffff));
console.log("The lengths of the characters of a string, 1234:", lengths());
console.log("Their kinds, a line break 1, a letter 2, 'é' 3, '€' 4, a face 5, so 112234555:", kinds());
console.log("Other characters match the default case, 0:", others());
