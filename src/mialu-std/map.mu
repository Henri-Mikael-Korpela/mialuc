/// The maps of the language: `map[K]V` is a hash table that is written here, in the language itself,
/// so it works on every target. A program does not import this file or call what is in it: the
/// compiler adds it to a program that uses `map`, and turns what the program does with a map into
/// calls of these procedures.
///
/// The table uses open addressing: the entries are in one slice, whose length is a power of two, and
/// an entry whose place is taken goes to a place after it. It is a Robin Hood table: an entry that is
/// further from the place that its hash says, which is its home, takes the place of one that is
/// nearer to its own, which then looks for another. So no entry is much further from home than the
/// others, and a search for a key that is not there stops as soon as it meets an entry that is nearer
/// to home than the key would be.
package mu

/// The number of places of the smallest table that has any. A table has this many places or twice,
/// four times and so on as many, so the home of a hash is the hash with all but its lowest bits off.
MAP_CAPACITY_MIN :: 8

/// The prime of the 64-bit FNV-1a hash.
MAP_HASH_PRIME :: 0x100000001B3

/// One place of a table. A `hash` of zero says that the place is empty.
Map_Entry :: struct($K: type_id, $V: type_id) ->
    hash: U64
    key: K
    value: V

/// What a map refers to: the places, and the number of them that have an entry.
Map_Table :: struct($K: type_id, $V: type_id) ->
    entries: []Map_Entry(K, V)
    length: Int

/// The value of a `map[K]V`. It refers to its table, so a copy of a map is the same map. `table` is
/// one table, or none for a map that was never given an entry.
Map :: struct($K: type_id, $V: type_id) ->
    table: []Map_Table(K, V)

/// Returns the offset basis of the 64-bit FNV-1a hash, which is where a hash starts. It is made of
/// its two halves, because a literal is at most the largest `Int`.
map_hash_start :: proc #(contextless) () U64 ->
    high : U64 = 0xCBF29CE4
    return (high << 32) | 0x84222325

/// Returns the hash of `key`: the 64-bit FNV-1a hash of the bytes of a string, or of the 8 bytes of
/// the number of any other key, with two changes. The highest bit is cleared, so that the hash is a
/// place when it is made an `Int`, and a hash of zero is made 1, because zero marks an empty place.
map_hash :: proc #(contextless) (key: $K) U64 ->
    hash := map_hash_start()
    match type_of(key) ->
        case Str ->
            bytes := transmute([]Byte)key
            for byte in bytes ->
                hash = (hash ~ cast(U64)byte) * MAP_HASH_PRIME
        case Int ->
        case I8 ->
        case I16 ->
        case I32 ->
        case I64 ->
        case U8 ->
        case U16 ->
        case U32 ->
        case U64 ->
        case Byte ->
        case Bool ->
        case Rune ->
        case C_Int ->
        case C_UInt ->
        case C_Bool ->
            number := cast(U64)key
            for index in 0..<8 ->
                hash = (hash ~ ((number >> (index * 8)) & 0xFF)) * MAP_HASH_PRIME
        case ->
            // The compiler lets no other type be a key than the ones above and an enum, which is
            // 8 bytes.
            copy := key
            bits := transmute(^U64)@copy
            number := bits^
            for index in 0..<8 ->
                hash = (hash ~ ((number >> (index * 8)) & 0xFF)) * MAP_HASH_PRIME
    high : U64 = 0x7FFFFFFF
    hash = hash & ((high << 32) | 0xFFFFFFFF)
    if hash == 0 ->
        return 1
    return hash

/// Returns how many places `index` is after the home of `hash`, in a table whose places are one more
/// than `mask`.
map_probe_distance :: proc #(contextless) (hash: U64, index: Int, mask: Int) Int ->
    return (index - (cast(Int)hash & mask)) & mask

/// Returns the place of the entry whose key is `key` and whose hash is `hash`, or -1 when the table
/// has none.
map_find :: proc #(contextless) (table: ^Map_Table($K, $V), key: K, hash: U64) Int ->
    capacity := length_of(table.entries)
    mask := capacity - 1
    index := cast(Int)hash & mask
    for distance in 0..<capacity ->
        found := table.entries[index].hash
        if found == 0 ->
            return -1
        // The key would have taken this place, so it is not further on.
        if map_probe_distance(found, index, mask) < distance ->
            return -1
        if found == hash and table.entries[index].key == key ->
            return index
        index = (index + 1) & mask
    return -1

/// Puts `entry`, whose key the table does not have, in the table, which has an empty place.
map_place :: proc #(contextless) (table: ^Map_Table($K, $V), entry: Map_Entry(K, V)) ->
    capacity := length_of(table.entries)
    mask := capacity - 1
    carried := entry
    index := cast(Int)carried.hash & mask
    distance := 0
    for step in 0..<capacity ->
        resident := table.entries[index]
        if resident.hash == 0 ->
            table.entries[index] = carried
            return
        // The entry that is nearer to its home gives up its place, and is the one that is carried
        // on to find another.
        resident_distance := map_probe_distance(resident.hash, index, mask)
        if resident_distance < distance ->
            table.entries[index] = carried
            carried = resident
            distance = resident_distance
        index = (index + 1) & mask
        distance += 1

/// Gives the table `capacity` places, a power of two that its entries fit in, and puts the entries in
/// their new homes.
map_resize :: proc #(contextless) (table: ^Map_Table($K, $V), capacity: Int) ->
    old := table.entries
    table.entries = make([]Map_Entry(K, V), capacity)
    for entry in old ->
        if entry.hash not= 0 ->
            map_place(table, entry)
    if length_of(old) > 0 ->
        destroy(old)

/// Returns an empty map that has room for `count` entries, which is what a map literal starts with.
/// A table is at most three quarters full.
map_make :: proc #(contextless) ($K: type_id, $V: type_id, count: Int) Map(K, V) ->
    table := make([]Map_Table(K, V), 1)
    if count > 0 ->
        capacity := MAP_CAPACITY_MIN
        for doubling in 0..<63 ->
            if count * 4 <= capacity * 3 ->
                break
            capacity = capacity * 2
        table[0].entries = make([]Map_Entry(K, V), capacity)
    return Map(K, V) { table = table }

/// Gives `key` the value `value` in the map at `handle`, which is what `m[key] = value` does when `m`
/// has an address. A map that was never given a value or an entry gets its table first.
map_set :: proc #(contextless) (handle: ^Map($K, $V), key: K, value: V) ->
    if length_of(handle.table) == 0 ->
        handle.table = make([]Map_Table(K, V), 1)
    map_put(handle^, key, value)

/// Gives `key` the value `value`, whether the map has the key already or not. It is what `m[key] =
/// value` does when `m` has no address, such as a parameter: the program stops for a map that has no
/// table, since there is nowhere to keep one.
map_put :: proc #(contextless) (handle: Map($K, $V), key: K, value: V) ->
    table := @handle.table[0]
    hash := map_hash(key)
    if length_of(table.entries) > 0 ->
        index := map_find(table, key, hash)
        if index >= 0 ->
            table.entries[index].value = value
            return
    // The table grows before it is more than three quarters full.
    if (table.length + 1) * 4 > length_of(table.entries) * 3 ->
        capacity := MAP_CAPACITY_MIN
        if length_of(table.entries) > 0 ->
            capacity = length_of(table.entries) * 2
        map_resize(table, capacity)
    map_place(table, Map_Entry(K, V) { hash = hash, key = key, value = value })
    table.length += 1

/// Returns the value of `key`, which is what `m[key]` is, or the default value of the type of the
/// values when the map does not have the key.
map_get :: proc #(contextless) (handle: Map($K, $V), key: K) V ->
    if length_of(handle.table) > 0 ->
        table := @handle.table[0]
        index := map_find(table, key, map_hash(key))
        if index >= 0 ->
            return table.entries[index].value
    missing : V
    return missing

/// Returns the value of `key` and whether the map has the key, which is what `value, exists :=
/// m[key]` gives. The value of a key that the map does not have is the default one.
map_lookup :: proc #(contextless) (handle: Map($K, $V), key: K) (V, Bool) ->
    if length_of(handle.table) > 0 ->
        table := @handle.table[0]
        index := map_find(table, key, map_hash(key))
        if index >= 0 ->
            return table.entries[index].value, true
    missing : V
    return missing, false

/// Takes `key` and its value out of the map, which is what `delete_key(@m, key)` does. A key that the
/// map does not have leaves it as it is.
///
/// The place that is emptied is filled by moving the entries after it one place back, up to an empty
/// place or an entry that is at its home. So no mark of a removed entry is left behind, which would
/// make searches longer.
map_delete_key :: proc #(contextless) (handle: Map($K, $V), key: K) ->
    if length_of(handle.table) == 0 ->
        return
    table := @handle.table[0]
    index := map_find(table, key, map_hash(key))
    if index < 0 ->
        return
    capacity := length_of(table.entries)
    mask := capacity - 1
    for step in 0..<capacity ->
        next := (index + 1) & mask
        entry := table.entries[next]
        if entry.hash == 0 or map_probe_distance(entry.hash, next, mask) == 0 ->
            break
        table.entries[index] = entry
        index = next
    emptied : Map_Entry(K, V)
    table.entries[index] = emptied
    table.length -= 1

/// `map_delete_key` for `delete_key` of a pointer to a map, such as a parameter of the type
/// `^map[K]V`.
map_delete_key_at :: proc #(contextless) (handle: ^Map($K, $V), key: K) ->
    map_delete_key(handle^, key)

/// Returns the number of entries, which is what `length_of` of a map is.
map_length :: proc #(contextless) (handle: Map($K, $V)) Int ->
    if length_of(handle.table) == 0 ->
        return 0
    return handle.table[0].length

/// Gives back the memory of a map, which is what `destroy` of a map does.
map_destroy :: proc #(contextless) (handle: Map($K, $V)) ->
    if length_of(handle.table) == 0 ->
        return
    if length_of(handle.table[0].entries) > 0 ->
        destroy(handle.table[0].entries)
    destroy(handle.table)
