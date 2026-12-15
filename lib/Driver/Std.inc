// The part of the prelude that the library of M5b needs (plan §9, D81 to
// D84): strings, lists, formatting. Sverd source, read after the text of
// `PreludeSource` as one buffer.
R"sverd(
/// A string that is borrowed (D81): bytes that are valid UTF-8, of a
/// literal, of a `String` or checked by `str::from_utf8`.
pub struct str { v: View<u8, 1> }
pub struct Utf8Error { pub at: isize }

[[pure]] fn len(s: str) -> isize { return s.v.len(); }
[[pure]] fn is_empty(s: str) -> bool { return s.v.len() == 0; }
[[pure]] fn bytes(s: str) -> View<u8, 1> { return s.v; }
[[pure]] fn operator==(a: str, b: str) -> bool {
    if a.v.len() != b.v.len() { return false; }
    for i in 0..a.v.len() {
        if a.v[i] != b.v[i] { return false; }
    }
    return true;
}
[[pure]] fn operator!=(a: str, b: str) -> bool { return !(a == b); }
)sverd"
