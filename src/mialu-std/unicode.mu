/// Unicode: properties of characters. They work on every target, as they only use the language
/// itself.
package mu

/// Gives the code point of the lowercase letter of the code point `code`, or `code` itself when it
/// has none. It is the simple lowercase mapping of Unicode 14.0.0, which is one character for one
/// character and does not depend on a language. The numbers are code points and not `Rune` values,
/// because an `Int` cannot be cast to a `Rune`.
unicode_lowercase :: proc(code: Int) Int ->
    match code ->
        case 0x41..<0x5B ->
            return code + 32
        case 0xC0..<0xD7 ->
            return code + 32
        case 0xD8..<0xDF ->
            return code + 32
        case 0x100..<0x12F ->
            if (code - 0x100) mod 2 == 0 ->
                return code + 1
            return code
        case 0x130 ->
            return code - 199
        case 0x132..<0x137 ->
            if (code - 0x132) mod 2 == 0 ->
                return code + 1
            return code
        case 0x139..<0x148 ->
            if (code - 0x139) mod 2 == 0 ->
                return code + 1
            return code
        case 0x14A..<0x177 ->
            if (code - 0x14A) mod 2 == 0 ->
                return code + 1
            return code
        case 0x178 ->
            return code - 121
        case 0x179..<0x17E ->
            if (code - 0x179) mod 2 == 0 ->
                return code + 1
            return code
        case 0x181 ->
            return code + 210
        case 0x182..<0x185 ->
            if (code - 0x182) mod 2 == 0 ->
                return code + 1
            return code
        case 0x186 ->
            return code + 206
        case 0x187 ->
            return code + 1
        case 0x189..<0x18B ->
            return code + 205
        case 0x18B ->
            return code + 1
        case 0x18E ->
            return code + 79
        case 0x18F ->
            return code + 202
        case 0x190 ->
            return code + 203
        case 0x191 ->
            return code + 1
        case 0x193 ->
            return code + 205
        case 0x194 ->
            return code + 207
        case 0x196 ->
            return code + 211
        case 0x197 ->
            return code + 209
        case 0x198 ->
            return code + 1
        case 0x19C ->
            return code + 211
        case 0x19D ->
            return code + 213
        case 0x19F ->
            return code + 214
        case 0x1A0..<0x1A5 ->
            if (code - 0x1A0) mod 2 == 0 ->
                return code + 1
            return code
        case 0x1A6 ->
            return code + 218
        case 0x1A7 ->
            return code + 1
        case 0x1A9 ->
            return code + 218
        case 0x1AC ->
            return code + 1
        case 0x1AE ->
            return code + 218
        case 0x1AF ->
            return code + 1
        case 0x1B1..<0x1B3 ->
            return code + 217
        case 0x1B3..<0x1B6 ->
            if (code - 0x1B3) mod 2 == 0 ->
                return code + 1
            return code
        case 0x1B7 ->
            return code + 219
        case 0x1B8 ->
            return code + 1
        case 0x1BC ->
            return code + 1
        case 0x1C4 ->
            return code + 2
        case 0x1C5 ->
            return code + 1
        case 0x1C7 ->
            return code + 2
        case 0x1C8 ->
            return code + 1
        case 0x1CA ->
            return code + 2
        case 0x1CB..<0x1DC ->
            if (code - 0x1CB) mod 2 == 0 ->
                return code + 1
            return code
        case 0x1DE..<0x1EF ->
            if (code - 0x1DE) mod 2 == 0 ->
                return code + 1
            return code
        case 0x1F1 ->
            return code + 2
        case 0x1F2..<0x1F5 ->
            if (code - 0x1F2) mod 2 == 0 ->
                return code + 1
            return code
        case 0x1F6 ->
            return code - 97
        case 0x1F7 ->
            return code - 56
        case 0x1F8..<0x21F ->
            if (code - 0x1F8) mod 2 == 0 ->
                return code + 1
            return code
        case 0x220 ->
            return code - 130
        case 0x222..<0x233 ->
            if (code - 0x222) mod 2 == 0 ->
                return code + 1
            return code
        case 0x23A ->
            return code + 10795
        case 0x23B ->
            return code + 1
        case 0x23D ->
            return code - 163
        case 0x23E ->
            return code + 10792
        case 0x241 ->
            return code + 1
        case 0x243 ->
            return code - 195
        case 0x244 ->
            return code + 69
        case 0x245 ->
            return code + 71
        case 0x246..<0x24F ->
            if (code - 0x246) mod 2 == 0 ->
                return code + 1
            return code
        case 0x370..<0x373 ->
            if (code - 0x370) mod 2 == 0 ->
                return code + 1
            return code
        case 0x376 ->
            return code + 1
        case 0x37F ->
            return code + 116
        case 0x386 ->
            return code + 38
        case 0x388..<0x38B ->
            return code + 37
        case 0x38C ->
            return code + 64
        case 0x38E..<0x390 ->
            return code + 63
        case 0x391..<0x3A2 ->
            return code + 32
        case 0x3A3..<0x3AC ->
            return code + 32
        case 0x3CF ->
            return code + 8
        case 0x3D8..<0x3EF ->
            if (code - 0x3D8) mod 2 == 0 ->
                return code + 1
            return code
        case 0x3F4 ->
            return code - 60
        case 0x3F7 ->
            return code + 1
        case 0x3F9 ->
            return code - 7
        case 0x3FA ->
            return code + 1
        case 0x3FD..<0x400 ->
            return code - 130
        case 0x400..<0x410 ->
            return code + 80
        case 0x410..<0x430 ->
            return code + 32
        case 0x460..<0x481 ->
            if (code - 0x460) mod 2 == 0 ->
                return code + 1
            return code
        case 0x48A..<0x4BF ->
            if (code - 0x48A) mod 2 == 0 ->
                return code + 1
            return code
        case 0x4C0 ->
            return code + 15
        case 0x4C1..<0x4CE ->
            if (code - 0x4C1) mod 2 == 0 ->
                return code + 1
            return code
        case 0x4D0..<0x52F ->
            if (code - 0x4D0) mod 2 == 0 ->
                return code + 1
            return code
        case 0x531..<0x557 ->
            return code + 48
        case 0x10A0..<0x10C6 ->
            return code + 7264
        case 0x10C7 ->
            return code + 7264
        case 0x10CD ->
            return code + 7264
        case 0x13A0..<0x13F0 ->
            return code + 38864
        case 0x13F0..<0x13F6 ->
            return code + 8
        case 0x1C90..<0x1CBB ->
            return code - 3008
        case 0x1CBD..<0x1CC0 ->
            return code - 3008
        case 0x1E00..<0x1E95 ->
            if (code - 0x1E00) mod 2 == 0 ->
                return code + 1
            return code
        case 0x1E9E ->
            return code - 7615
        case 0x1EA0..<0x1EFF ->
            if (code - 0x1EA0) mod 2 == 0 ->
                return code + 1
            return code
        case 0x1F08..<0x1F10 ->
            return code - 8
        case 0x1F18..<0x1F1E ->
            return code - 8
        case 0x1F28..<0x1F30 ->
            return code - 8
        case 0x1F38..<0x1F40 ->
            return code - 8
        case 0x1F48..<0x1F4E ->
            return code - 8
        case 0x1F59..<0x1F60 ->
            if (code - 0x1F59) mod 2 == 0 ->
                return code - 8
            return code
        case 0x1F68..<0x1F70 ->
            return code - 8
        case 0x1F88..<0x1F90 ->
            return code - 8
        case 0x1F98..<0x1FA0 ->
            return code - 8
        case 0x1FA8..<0x1FB0 ->
            return code - 8
        case 0x1FB8..<0x1FBA ->
            return code - 8
        case 0x1FBA..<0x1FBC ->
            return code - 74
        case 0x1FBC ->
            return code - 9
        case 0x1FC8..<0x1FCC ->
            return code - 86
        case 0x1FCC ->
            return code - 9
        case 0x1FD8..<0x1FDA ->
            return code - 8
        case 0x1FDA..<0x1FDC ->
            return code - 100
        case 0x1FE8..<0x1FEA ->
            return code - 8
        case 0x1FEA..<0x1FEC ->
            return code - 112
        case 0x1FEC ->
            return code - 7
        case 0x1FF8..<0x1FFA ->
            return code - 128
        case 0x1FFA..<0x1FFC ->
            return code - 126
        case 0x1FFC ->
            return code - 9
        case 0x2126 ->
            return code - 7517
        case 0x212A ->
            return code - 8383
        case 0x212B ->
            return code - 8262
        case 0x2132 ->
            return code + 28
        case 0x2160..<0x2170 ->
            return code + 16
        case 0x2183 ->
            return code + 1
        case 0x24B6..<0x24D0 ->
            return code + 26
        case 0x2C00..<0x2C30 ->
            return code + 48
        case 0x2C60 ->
            return code + 1
        case 0x2C62 ->
            return code - 10743
        case 0x2C63 ->
            return code - 3814
        case 0x2C64 ->
            return code - 10727
        case 0x2C67..<0x2C6C ->
            if (code - 0x2C67) mod 2 == 0 ->
                return code + 1
            return code
        case 0x2C6D ->
            return code - 10780
        case 0x2C6E ->
            return code - 10749
        case 0x2C6F ->
            return code - 10783
        case 0x2C70 ->
            return code - 10782
        case 0x2C72 ->
            return code + 1
        case 0x2C75 ->
            return code + 1
        case 0x2C7E..<0x2C80 ->
            return code - 10815
        case 0x2C80..<0x2CE3 ->
            if (code - 0x2C80) mod 2 == 0 ->
                return code + 1
            return code
        case 0x2CEB..<0x2CEE ->
            if (code - 0x2CEB) mod 2 == 0 ->
                return code + 1
            return code
        case 0x2CF2 ->
            return code + 1
        case 0xA640..<0xA66D ->
            if (code - 0xA640) mod 2 == 0 ->
                return code + 1
            return code
        case 0xA680..<0xA69B ->
            if (code - 0xA680) mod 2 == 0 ->
                return code + 1
            return code
        case 0xA722..<0xA72F ->
            if (code - 0xA722) mod 2 == 0 ->
                return code + 1
            return code
        case 0xA732..<0xA76F ->
            if (code - 0xA732) mod 2 == 0 ->
                return code + 1
            return code
        case 0xA779..<0xA77C ->
            if (code - 0xA779) mod 2 == 0 ->
                return code + 1
            return code
        case 0xA77D ->
            return code - 35332
        case 0xA77E..<0xA787 ->
            if (code - 0xA77E) mod 2 == 0 ->
                return code + 1
            return code
        case 0xA78B ->
            return code + 1
        case 0xA78D ->
            return code - 42280
        case 0xA790..<0xA793 ->
            if (code - 0xA790) mod 2 == 0 ->
                return code + 1
            return code
        case 0xA796..<0xA7A9 ->
            if (code - 0xA796) mod 2 == 0 ->
                return code + 1
            return code
        case 0xA7AA ->
            return code - 42308
        case 0xA7AB ->
            return code - 42319
        case 0xA7AC ->
            return code - 42315
        case 0xA7AD ->
            return code - 42305
        case 0xA7AE ->
            return code - 42308
        case 0xA7B0 ->
            return code - 42258
        case 0xA7B1 ->
            return code - 42282
        case 0xA7B2 ->
            return code - 42261
        case 0xA7B3 ->
            return code + 928
        case 0xA7B4..<0xA7C3 ->
            if (code - 0xA7B4) mod 2 == 0 ->
                return code + 1
            return code
        case 0xA7C4 ->
            return code - 48
        case 0xA7C5 ->
            return code - 42307
        case 0xA7C6 ->
            return code - 35384
        case 0xA7C7..<0xA7CA ->
            if (code - 0xA7C7) mod 2 == 0 ->
                return code + 1
            return code
        case 0xA7D0 ->
            return code + 1
        case 0xA7D6..<0xA7D9 ->
            if (code - 0xA7D6) mod 2 == 0 ->
                return code + 1
            return code
        case 0xA7F5 ->
            return code + 1
        case 0xFF21..<0xFF3B ->
            return code + 32
        case 0x10400..<0x10428 ->
            return code + 40
        case 0x104B0..<0x104D4 ->
            return code + 40
        case 0x10570..<0x1057B ->
            return code + 39
        case 0x1057C..<0x1058B ->
            return code + 39
        case 0x1058C..<0x10593 ->
            return code + 39
        case 0x10594..<0x10596 ->
            return code + 39
        case 0x10C80..<0x10CB3 ->
            return code + 64
        case 0x118A0..<0x118C0 ->
            return code + 32
        case 0x16E40..<0x16E60 ->
            return code + 32
        case 0x1E900..<0x1E922 ->
            return code + 34
        case ->
            return code
