// The built-in `type_member_get_attr`, which gives the values of an attribute of the field that a
// member ID stands for, one for each parameter of the attribute, when the program is compiled. The
// values are constants of the program that is built, so nothing of the attributes is looked up when
// it runs.

package member_attributes

label :: attr(name: Str)
limit :: attr(low: Int, high: Byte)

Account :: struct ->
    id #(label("user_id"))(limit(1, 9)): Int
    age #(label("age"))(limit(0, 150)): Int

/// The labels of the two fields, one after the other.
first_label :: proc() Str ->
    for id in type_info_of(Account).member_ids ->
        return type_member_get_attr(id, label)
    return ""

/// The highest values of the fields, added up.
sum_of_highs :: proc() Int ->
    total := 0
    for id in type_info_of(Account).member_ids ->
        low, high := type_member_get_attr(id, limit)
        total += low + cast(Int)high
    return total
