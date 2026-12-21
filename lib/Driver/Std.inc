// The part of the prelude that the library of M5b needs (plan §9, D81 to
// D84): strings, lists, formatting. Sverd source, read after the text of
// `PreludeSource` as one buffer.
R"sverd(
/// A string that is borrowed (D81): bytes that are valid UTF-8, of a
/// literal, of a `String` or checked by `str::from_utf8`.
pub struct str { v: View<u8, 1> }
/// Where bytes are not UTF-8: the index of the first that is wrong.
pub struct Utf8Error { pub at: isize }

/// The number of bytes, not of characters.
[[pure]] fn len(s: str) -> isize { return s.v.len(); }
/// Whether it has no character.
[[pure]] fn is_empty(s: str) -> bool { return s.v.len() == 0; }
/// The bytes of the text, in UTF-8.
[[pure]] fn bytes(s: str) -> View<u8, 1> { return s.v; }
[[pure]] fn operator==(a: str, b: str) -> bool {
    if a.v.len() != b.v.len() { return false; }
    for i in 0..a.v.len() {
        if a.v[i] != b.v[i] { return false; }
    }
    return true;
}
[[pure]] fn operator!=(a: str, b: str) -> bool { return !(a == b); }

extern "C" {
    fn sverd_mem_realloc(p: *mut u8, count: isize, size: isize) -> *mut u8;
    fn sverd_mem_free(p: *mut u8);
    fn sverd_mem_move(dst: *mut u8, src: *u8, count: isize, size: isize);
}

/// The value of a function that returns nothing but may fail:
/// `Result<Unit, IoError>`.
pub struct Unit { }

/// A growable array (D81): its values are its own, in one block that
/// moves when it grows. A function that may move or destroy a value takes
/// the list `[[replaces]]`: the references and views taken before the call
/// are dead after it.
pub struct List<T> { p: *mut T, n: isize, cap: isize }

fn drop<T>(l: &mut List<T>) {
    unsafe {
        for i in 0..l.n {
            let gone = l.p.offset(i).read();
        }
        sverd_mem_free(l.p as *mut u8);
    }
}

impl<T> List<T> {
    /// An empty list; nothing is allocated before the first value.
    fn new() -> List<T> {
        unsafe { return List { p: 0 as usize as *mut T, n: 0, cap: 0 }; }
    }
    /// An empty list with room for `n` values.
    /// - `n`: How many values it can have before its block moves.
    fn with_capacity(n: isize) -> List<T> {
        let mut l = List::<T>::new();
        reserve(&mut l, n);
        return l;
    }
}

/// The number of values.
fn len<T>(l: &List<T>) -> isize { return l.n; }
/// Whether it has no value.
fn is_empty<T>(l: &List<T>) -> bool { return l.n == 0; }
/// How many values it can have before its block moves.
fn capacity<T>(l: &List<T>) -> isize { return l.cap; }

/// Room for `more` values beyond those the list has.
/// - `more`: How many values will be added.
fn reserve<T>([[replaces]] l: &mut List<T>, more: isize) {
    if more < 0 || more > 0x7fffffffffffffff - l.n {
        panic("the size of a list overflows");
    }
    if l.n + more <= l.cap { return; }
    let mut cap = l.cap < 4 ? 4 : (l.cap > 0x3fffffffffffffff ? l.n + more : l.cap * 2);
    if cap < l.n + more { cap = l.n + more; }
    unsafe { l.p = sverd_mem_realloc(l.p as *mut u8, cap, sizeof(T)) as *mut T; }
    l.cap = cap;
}

/// `v` added at the end.
/// - `v`: The value, moved into the list.
fn push<T>([[replaces]] l: &mut List<T>, v: T) {
    if l.n == l.cap { reserve(l, 1); }
    unsafe { l.p.offset(l.n).write(v); }
    l.n = l.n + 1;
}

/// The last value taken out; `None` when there is none.
fn pop<T>([[replaces]] l: &mut List<T>) -> Option<T> {
    if l.n == 0 { return Option::None; }
    l.n = l.n - 1;
    unsafe { return Option::Some(l.p.offset(l.n).read()); }
}

/// The value at `i`; a panic when there is none.
/// - `i`: Its index, from 0.
fn get<T>(l: &List<T>, i: isize) -> &T {
    if (i as usize) >= (l.n as usize) { panic("index out of the range of a list"); }
    unsafe { return &*l.p.offset(i); }
}
/// The value at `i`, to be changed in place; a panic when there is none.
/// - `i`: Its index, from 0.
fn get_mut<T>(l: &mut List<T>, i: isize) -> &mut T {
    if (i as usize) >= (l.n as usize) { panic("index out of the range of a list"); }
    unsafe { return &mut *l.p.offset(i); }
}

/// The value at `i` replaced by `v`; the one that was there is returned.
/// - `i`: Its index, from 0.
/// - `v`: The new value, moved into the list.
fn set<T>([[replaces]] l: &mut List<T>, i: isize, v: T) -> T {
    if (i as usize) >= (l.n as usize) { panic("index out of the range of a list"); }
    unsafe {
        let old = l.p.offset(i).read();
        l.p.offset(i).write(v);
        return old;
    }
}

/// `v` put at `i`, the values from there on moving up.
/// - `i`: The index it will have, from 0 to the number of values.
/// - `v`: The value, moved into the list.
fn insert<T>([[replaces]] l: &mut List<T>, i: isize, v: T) {
    if (i as usize) > (l.n as usize) { panic("index out of the range of a list"); }
    if l.n == l.cap { reserve(l, 1); }
    unsafe {
        sverd_mem_move(l.p.offset(i + 1) as *mut u8, l.p.offset(i) as *u8, l.n - i, sizeof(T));
        l.p.offset(i).write(v);
    }
    l.n = l.n + 1;
}

/// The value at `i` taken out, the values after it moving down.
/// - `i`: Its index, from 0; a panic when there is none.
fn remove<T>([[replaces]] l: &mut List<T>, i: isize) -> T {
    if (i as usize) >= (l.n as usize) { panic("index out of the range of a list"); }
    unsafe {
        let v = l.p.offset(i).read();
        sverd_mem_move(l.p.offset(i) as *mut u8, l.p.offset(i + 1) as *u8, l.n - i - 1, sizeof(T));
        l.n = l.n - 1;
        return v;
    }
}

/// The value at `i` taken out, the last one taking its place: the order
/// changes, and no other value moves.
/// - `i`: Its index, from 0; a panic when there is none.
fn swap_remove<T>([[replaces]] l: &mut List<T>, i: isize) -> T {
    if (i as usize) >= (l.n as usize) { panic("index out of the range of a list"); }
    unsafe {
        let v = l.p.offset(i).read();
        l.n = l.n - 1;
        if i != l.n { l.p.offset(i).write(l.p.offset(l.n).read()); }
        return v;
    }
}

/// The values from `n` on destroyed.
/// - `n`: How many values are kept.
fn truncate<T>([[replaces]] l: &mut List<T>, n: isize) {
    if n < 0 { panic("index out of the range of a list"); }
    while l.n > n {
        l.n = l.n - 1;
        unsafe { let gone = l.p.offset(l.n).read(); }
    }
}
/// Every value destroyed; the block is kept.
fn clear<T>([[replaces]] l: &mut List<T>) { truncate(l, 0); }

/// The values as a view, which `for x in l.view()`, `sum` and the array
/// expressions take; of values that are copied only.
fn view<T>(l: &List<T>) -> View<T, 1> where T: Copy {
    unsafe { return View::<T, 1>::from_raw(l.p as *T, l.n); }
}
/// The values as a view that can be written; of values that are copied only.
fn view_mut<T>(l: &mut List<T>) -> View<mut T, 1> where T: Copy {
    unsafe { return View::<mut T, 1>::from_raw(l.p, l.n); }
}

/// The values of `v` added at the end.
/// - `v`: The values, which are copied.
fn extend<T>([[replaces]] l: &mut List<T>, v: View<T, 1>) where T: Copy {
    reserve(l, v.len());
    for i in 0..v.len() {
        unsafe { l.p.offset(l.n + i).write(v[i]); }
    }
    l.n = l.n + v.len();
}

/// A list of its own, with a copy of each value.
fn clone<T>(l: &List<T>) -> List<T> where T: Clone {
    let mut r = List::<T>::with_capacity(l.n);
    for i in 0..l.n {
        push(&mut r, clone(get(l, i)));
    }
    return r;
}

/// Where the bytes of `v` stop being UTF-8, or -1 when they all are: no
/// byte that cannot start or continue a character, no character written
/// longer than it needs, no surrogate, nothing above U+10FFFF.
[[pure]] fn utf8_error_at(v: View<u8, 1>) -> isize {
    let n = v.len();
    let mut i = 0;
    while i < n {
        let c = v[i] as u32;
        if c < 0x80 { i = i + 1; continue; }
        let mut more = 0;
        let mut low = 0x80u32;
        let mut high = 0xBFu32;
        if c >= 0xC2 && c <= 0xDF { more = 1; }
        else if c == 0xE0 { more = 2; low = 0xA0u32; }
        else if c == 0xED { more = 2; high = 0x9Fu32; }
        else if c >= 0xE1 && c <= 0xEF { more = 2; }
        else if c == 0xF0 { more = 3; low = 0x90u32; }
        else if c >= 0xF1 && c <= 0xF3 { more = 3; }
        else if c == 0xF4 { more = 3; high = 0x8Fu32; }
        else { return i; }
        if i + more >= n { return i; }
        let second = v[i + 1] as u32;
        if second < low || second > high { return i; }
        for k in 2..more + 1 {
            let next = v[i + k] as u32;
            if next < 0x80 || next > 0xBF { return i; }
        }
        i = i + more + 1;
    }
    return -1;
}

impl str {
    /// The bytes of `v` as a string, when they are UTF-8.
    /// - `v`: The bytes, which the string reads without a copy.
    fn from_utf8(v: View<u8, 1>) -> Result<str, Utf8Error> {
        let at = utf8_error_at(v);
        if at >= 0 { return Result::Err(Utf8Error { at: at }); }
        return Result::Ok(str { v: v });
    }
}

/// Whether a character starts at the byte `i` of `s`, or `s` ends there.
/// - `i`: An index of byte, from 0.
[[pure]] fn is_char_boundary(s: str, i: isize) -> bool {
    if i < 0 || i > s.v.len() { return false; }
    if i == s.v.len() { return true; }
    return (s.v[i] as u32 & 0xC0u32) != 0x80u32;
}

/// The bytes `a..b` of `s`; a panic when they are not whole characters of
/// it.
/// - `a`: The first byte, counted from 0.
/// - `b`: The byte after the last one.
fn slice(s: str, a: isize, b: isize) -> str {
    if a > b || !is_char_boundary(s, a) || !is_char_boundary(s, b) {
        panic("the slice of a string is not on characters of it");
    }
    return str { v: s.v[a..b] };
}

/// Whether the text begins with `p`.
/// - `p`: The text looked for.
[[pure]] fn starts_with(s: str, p: str) -> bool {
    if p.v.len() > s.v.len() { return false; }
    for i in 0..p.v.len() {
        if s.v[i] != p.v[i] { return false; }
    }
    return true;
}
/// Whether the text ends with `p`.
/// - `p`: The text looked for.
[[pure]] fn ends_with(s: str, p: str) -> bool {
    let d = s.v.len() - p.v.len();
    if d < 0 { return false; }
    for i in 0..p.v.len() {
        if s.v[d + i] != p.v[i] { return false; }
    }
    return true;
}

/// Where `p` first is in `s`, in bytes.
/// - `p`: The text looked for.
[[pure]] fn find(s: str, p: str) -> Option<isize> {
    let n = s.v.len();
    let m = p.v.len();
    let mut i = 0;
    while i + m <= n {
        let mut same = true;
        for k in 0..m {
            if s.v[i + k] != p.v[k] { same = false; break; }
        }
        if same { return Option::Some(i); }
        i = i + 1;
    }
    return Option::None;
}
/// Whether `p` is somewhere in the text.
/// - `p`: The text looked for.
[[pure]] fn contains(s: str, p: str) -> bool {
    match find(s, p) {
        Option::Some(_) => { return true; }
        Option::None => { return false; }
    }
}

[[pure]] fn is_space_byte(c: u8) -> bool {
    return c == 32u8 || (c >= 9u8 && c <= 13u8);
}
/// `s` without the ASCII spaces (space, tab, line ends) around it.
fn trim_start(s: str) -> str {
    let mut a = 0;
    while a < s.v.len() && is_space_byte(s.v[a]) { a = a + 1; }
    return str { v: s.v[a..s.v.len()] };
}
/// Without the spaces at its end.
fn trim_end(s: str) -> str {
    let mut b = s.v.len();
    while b > 0 && is_space_byte(s.v[b - 1]) { b = b - 1; }
    return str { v: s.v[0..b] };
}
/// Without the spaces at its beginning and at its end.
fn trim(s: str) -> str { return trim_end(trim_start(s)); }

/// The order of the bytes, which is that of the code points.
[[pure]] fn operator<(a: str, b: str) -> bool {
    let n = a.v.len() < b.v.len() ? a.v.len() : b.v.len();
    for i in 0..n {
        if a.v[i] != b.v[i] { return a.v[i] < b.v[i]; }
    }
    return a.v.len() < b.v.len();
}

/// A string that owns its bytes and grows (D81): always UTF-8.
pub struct String { b: List<u8> }

impl String {
    /// An empty string; nothing is allocated before the first character.
    fn new() -> String { return String { b: List::<u8>::new() }; }
    /// An empty string with room for `n` bytes.
    /// - `n`: How many bytes it can have before its block moves.
    fn with_capacity(n: isize) -> String {
        return String { b: List::<u8>::with_capacity(n) };
    }
    /// A string of its own, with the text of `s`.
    /// - `s`: The text, which is copied.
    fn from(s: str) -> String {
        let mut r = String::new();
        push_str(&mut r, s);
        return r;
    }
    /// A string of the bytes of `v`, when they are UTF-8.
    /// - `v`: The bytes, which are copied.
    fn from_utf8(v: View<u8, 1>) -> Result<String, Utf8Error> {
        let at = utf8_error_at(v);
        if at >= 0 { return Result::Err(Utf8Error { at: at }); }
        let mut r = String::new();
        extend(&mut r.b, v);
        return Result::Ok(r);
    }
}

/// The text, borrowed.
fn as_str(s: &String) -> str { return str { v: view(&s.b) }; }
/// The number of bytes, not of characters.
fn len(s: &String) -> isize { return s.b.n; }
/// Whether it has no character.
fn is_empty(s: &String) -> bool { return s.b.n == 0; }
/// The bytes of the text, in UTF-8.
fn bytes(s: &String) -> View<u8, 1> { return view(&s.b); }
/// A `String` with the text of `s`.
fn to_string(s: str) -> String { return String::from(s); }
/// A string of its own, with the same text.
fn clone(s: &String) -> String { return String::from(as_str(s)); }

/// The text of `t` added at the end.
/// - `t`: The text to add, which is copied.
fn push_str([[replaces]] s: &mut String, t: str) { extend(&mut s.b, t.v); }
fn push_str([[replaces]] s: &mut String, t: &String) { extend(&mut s.b, view(&t.b)); }
fn push_str([[replaces]] s: &mut String, t: String) { extend(&mut s.b, view(&t.b)); }

/// The character of code point `c` added; a panic when `c` is none.
/// - `c`: The code point, as `0xE9u32`.
fn push_char([[replaces]] s: &mut String, c: u32) {
    if c > 0x10FFFFu32 || (c >= 0xD800u32 && c <= 0xDFFFu32) {
        panic("not the code point of a character");
    }
    if c < 0x80u32 {
        push(&mut s.b, c as u8);
    } else if c < 0x800u32 {
        push(&mut s.b, (0xC0u32 | (c >> 6u32)) as u8);
        push(&mut s.b, (0x80u32 | (c & 0x3Fu32)) as u8);
    } else if c < 0x10000u32 {
        push(&mut s.b, (0xE0u32 | (c >> 12u32)) as u8);
        push(&mut s.b, (0x80u32 | ((c >> 6u32) & 0x3Fu32)) as u8);
        push(&mut s.b, (0x80u32 | (c & 0x3Fu32)) as u8);
    } else {
        push(&mut s.b, (0xF0u32 | (c >> 18u32)) as u8);
        push(&mut s.b, (0x80u32 | ((c >> 12u32) & 0x3Fu32)) as u8);
        push(&mut s.b, (0x80u32 | ((c >> 6u32) & 0x3Fu32)) as u8);
        push(&mut s.b, (0x80u32 | (c & 0x3Fu32)) as u8);
    }
}
/// The text removed; the block is kept.
fn clear([[replaces]] s: &mut String) { truncate(&mut s.b, 0); }

fn operator==(a: &String, b: &String) -> bool { return as_str(a) == as_str(b); }
fn operator==(a: &String, b: str) -> bool { return as_str(a) == b; }
fn operator!=(a: &String, b: &String) -> bool { return !(as_str(a) == as_str(b)); }
fn operator!=(a: &String, b: str) -> bool { return !(as_str(a) == b); }
/// Whether the text begins with `p`.
fn starts_with(s: &String, p: str) -> bool { return starts_with(as_str(s), p); }
/// Whether the text ends with `p`.
fn ends_with(s: &String, p: str) -> bool { return ends_with(as_str(s), p); }
/// Whether `p` is somewhere in the text.
fn contains(s: &String, p: str) -> bool { return contains(as_str(s), p); }
/// Where `p` is first, as an index of byte; `None` when it is not there.
fn find(s: &String, p: str) -> Option<isize> { return find(as_str(s), p); }
/// Without the spaces at its beginning and at its end.
fn trim(s: &String) -> str { return trim(as_str(s)); }

extern "C" {
    fn sverd_fmt_f64(buf: *mut u8, cap: isize, v: f64, kind: i32, prec: i32, single: i32) -> isize;
    fn sverd_io_print(p: *u8, n: isize, to_stderr: i32, newline: i32) -> i32;
}

/// What a type gives to be written in a string (D83): `fmt` adds the text
/// of `x` to `out`. `spec` is what follows the colon of a hole,
/// `{x:F3}`, empty when there is none.
pub concept Format<T> {
    /// The text of `x` added to `out`, in the format `spec`.
    /// - `x`: The value to write.
    /// - `out`: The string the text is added to.
    /// - `spec`: What follows the colon of the hole, empty when there is none.
    fn fmt(x: &T, [[replaces]] out: &mut String, spec: str);
}

/// The letter of a format and the number after it, -1 when there is none.
struct FormatSpec { kind: u8, prec: i32 }
fn format_spec(spec: str) -> FormatSpec {
    let n = spec.v.len();
    if n == 0 { return FormatSpec { kind: 0u8, prec: -1 }; }
    let mut prec: i32 = -1;
    for i in 1..n {
        let c = spec.v[i];
        if c < 48u8 || c > 57u8 || prec > 99 {
            panic("unknown format in the hole of an interpolated string");
        }
        prec = (prec < 0 ? 0 : prec * 10) + (c - 48u8) as i32;
    }
    return FormatSpec { kind: spec.v[0], prec: prec };
}

/// An integer: `D` (the default) in base ten, `X` and `x` in base sixteen,
/// `B` in base two, each with a least number of digits (`{n:D5}`). In base
/// sixteen and two a negative number is written as its bits, `raw`.
fn fmt_integer([[replaces]] out: &mut String, negative: bool, magnitude: u64, raw: u64, spec: str) {
    let s = format_spec(spec);
    let mut base = 10u64;
    let mut letters = 55u64;
    let mut v = magnitude;
    if s.kind == 88u8 || s.kind == 120u8 {
        base = 16u64;
        v = raw;
        if s.kind == 120u8 { letters = 87u64; }
    } else if s.kind == 66u8 || s.kind == 98u8 {
        base = 2u64;
        v = raw;
    } else if s.kind != 0u8 && s.kind != 68u8 && s.kind != 100u8 {
        panic("unknown format for an integer in the hole of an interpolated string");
    }
    if negative && base == 10u64 { push(&mut out.b, 45u8); }
    // The digits from the last one, then turned round.
    let start = out.b.n;
    let mut digits: i32 = 0;
    while v != 0u64 || digits == 0 || digits < s.prec {
        let d = v % base;
        push(&mut out.b, (d < 10u64 ? 48u64 + d : letters + d) as u8);
        v = v / base;
        digits = digits + 1;
    }
    let mut i = start;
    let mut j = out.b.n - 1;
    while i < j {
        unsafe {
            let t = out.b.p.offset(i).read();
            out.b.p.offset(i).write(out.b.p.offset(j).read());
            out.b.p.offset(j).write(t);
        }
        i = i + 1;
        j = j - 1;
    }
}
fn fmt_signed([[replaces]] out: &mut String, v: i64, raw: u64, spec: str) {
    if v < 0i64 {
        fmt_integer(out, true, ~(v as u64) + 1u64, raw, spec);
    } else {
        fmt_integer(out, false, v as u64, raw, spec);
    }
}

/// A float: the shortest text that reads back as the same value by
/// default, `F3` with three decimals, `E3` and `e3` with an exponent,
/// `G3` and `g3` with three digits in all.
fn fmt_float([[replaces]] out: &mut String, v: f64, single: i32, spec: str) {
    let s = format_spec(spec);
    let k = s.kind;
    if k != 0u8 && k != 70u8 && k != 102u8 && k != 69u8 && k != 101u8 && k != 71u8 && k != 103u8 {
        panic("unknown format for a float in the hole of an interpolated string");
    }
    reserve(&mut out.b, 512);
    unsafe {
        let n = sverd_fmt_f64(out.b.p.offset(out.b.n), 512, v, k as i32, s.prec, single);
        if n < 0 { panic("a float is too long to be written"); }
        out.b.n = out.b.n + n;
    }
}

impl Format<i8> for i8 { fn fmt(x: &i8, [[replaces]] out: &mut String, spec: str) { fmt_signed(out, *x as i64, (*x as u8) as u64, spec); } }
impl Format<i16> for i16 { fn fmt(x: &i16, [[replaces]] out: &mut String, spec: str) { fmt_signed(out, *x as i64, (*x as u16) as u64, spec); } }
impl Format<i32> for i32 { fn fmt(x: &i32, [[replaces]] out: &mut String, spec: str) { fmt_signed(out, *x as i64, (*x as u32) as u64, spec); } }
impl Format<i64> for i64 { fn fmt(x: &i64, [[replaces]] out: &mut String, spec: str) { fmt_signed(out, *x, *x as u64, spec); } }
impl Format<isize> for isize { fn fmt(x: &isize, [[replaces]] out: &mut String, spec: str) { fmt_signed(out, *x as i64, (*x as usize) as u64, spec); } }
impl Format<u8> for u8 { fn fmt(x: &u8, [[replaces]] out: &mut String, spec: str) { fmt_integer(out, false, *x as u64, *x as u64, spec); } }
impl Format<u16> for u16 { fn fmt(x: &u16, [[replaces]] out: &mut String, spec: str) { fmt_integer(out, false, *x as u64, *x as u64, spec); } }
impl Format<u32> for u32 { fn fmt(x: &u32, [[replaces]] out: &mut String, spec: str) { fmt_integer(out, false, *x as u64, *x as u64, spec); } }
impl Format<u64> for u64 { fn fmt(x: &u64, [[replaces]] out: &mut String, spec: str) { fmt_integer(out, false, *x, *x, spec); } }
impl Format<usize> for usize { fn fmt(x: &usize, [[replaces]] out: &mut String, spec: str) { fmt_integer(out, false, *x as u64, *x as u64, spec); } }
impl Format<f64> for f64 { fn fmt(x: &f64, [[replaces]] out: &mut String, spec: str) { fmt_float(out, *x, 0i32, spec); } }
impl Format<f32> for f32 { fn fmt(x: &f32, [[replaces]] out: &mut String, spec: str) { fmt_float(out, *x as f64, 1i32, spec); } }
impl Format<bool> for bool {
    fn fmt(x: &bool, [[replaces]] out: &mut String, spec: str) {
        if spec.v.len() != 0 { panic("unknown format for a bool in the hole of an interpolated string"); }
        push_str(out, *x ? "true" : "false");
    }
}
impl Format<String> for String {
    fn fmt(x: &String, [[replaces]] out: &mut String, spec: str) {
        if spec.v.len() != 0 { panic("unknown format for a string in the hole of an interpolated string"); }
        push_str(out, as_str(x));
    }
}

/// The text of `v`, as a hole without format writes it.
fn to_string<T>(v: &T) -> String where T: Format {
    let mut s = String::new();
    fmt(v, &mut s, "");
    return s;
}

/// What was written from the byte `start` on, set in `width` characters:
/// to the right, or to the left when `width` is negative.
fn fmt_pad([[replaces]] a: &mut String, start: isize, width: i32) {
    let mut chars = 0;
    for i in start..a.b.n {
        if (*get(&a.b, i) as u32 & 0xC0u32) != 0x80u32 { chars = chars + 1; }
    }
    let pad = (width < 0 ? -width : width) as isize - chars;
    if pad <= 0 { return; }
    for i in 0..pad { push(&mut a.b, 32u8); }
    if width < 0 { return; }
    let mut i = a.b.n - 1;
    while i >= start + pad {
        unsafe { a.b.p.offset(i).write(a.b.p.offset(i - pad).read()); }
        i = i - 1;
    }
    for k in start..start + pad {
        unsafe { a.b.p.offset(k).write(32u8); }
    }
}

// What an interpolated string is made of (D83): the compiler writes
// `$"a{x,8:F3}"` as `__fmt_arg(__fmt_lit(__fmt_new(), "a"), &x, 8, "F3")`,
// and `__fmt_val` for a hole that is not a place.
fn __fmt_new() -> String { return String::new(); }
fn __fmt_lit(acc: String, s: str) -> String {
    let mut a = acc;
    push_str(&mut a, s);
    return a;
}
fn __fmt_arg<T>(acc: String, v: &T, width: i32, spec: str) -> String where T: Format {
    let mut a = acc;
    let start = a.b.n;
    fmt(v, &mut a, spec);
    if width != 0 { fmt_pad(&mut a, start, width); }
    return a;
}
fn __fmt_val<T>(acc: String, v: T, width: i32, spec: str) -> String where T: Format {
    return __fmt_arg(acc, &v, width, spec);
}
fn __fmt_val(acc: String, v: str, width: i32, spec: str) -> String {
    if spec.v.len() != 0 { panic("unknown format for a string in the hole of an interpolated string"); }
    let mut a = acc;
    let start = a.b.n;
    push_str(&mut a, v);
    if width != 0 { fmt_pad(&mut a, start, width); }
    return a;
}
fn __fmt_arg(acc: String, v: &str, width: i32, spec: str) -> String {
    return __fmt_val(acc, *v, width, spec);
}

fn print_bytes(s: str, to_stderr: i32, newline: i32) {
    unsafe {
        if sverd_io_print(s.v.as_ptr(), s.v.len(), to_stderr, newline) != 0 {
            panic("cannot write to the standard output");
        }
    }
}
/// `s` on the standard output, `println` with the end of the line after
/// it; a panic when it cannot be written (D85).
fn print(s: str) { print_bytes(s, 0i32, 0i32); }
fn print(s: &String) { print_bytes(as_str(s), 0i32, 0i32); }
fn print(s: String) { print_bytes(as_str(&s), 0i32, 0i32); }
/// The end of the line written on the standard output.
fn println() { print_bytes("", 0i32, 1i32); }
/// The text written on the standard output, with the end of the line.
fn println(s: str) { print_bytes(s, 0i32, 1i32); }
fn println(s: &String) { print_bytes(as_str(s), 0i32, 1i32); }
fn println(s: String) { print_bytes(as_str(&s), 0i32, 1i32); }
/// The same on the standard error.
fn eprint(s: str) { print_bytes(s, 1i32, 0i32); }
fn eprint(s: &String) { print_bytes(as_str(s), 1i32, 0i32); }
fn eprint(s: String) { print_bytes(as_str(&s), 1i32, 0i32); }
/// The end of the line written on the standard error.
fn eprintln() { print_bytes("", 1i32, 1i32); }
/// The text written on the standard error, with the end of the line.
fn eprintln(s: str) { print_bytes(s, 1i32, 1i32); }
fn eprintln(s: &String) { print_bytes(as_str(s), 1i32, 1i32); }
fn eprintln(s: String) { print_bytes(as_str(&s), 1i32, 1i32); }

/// A value that gives others one after another, until it has none (D84).
/// `for x in it` asks no more than a `next` of this shape; the concept is
/// for generic code, `where I: Iterator`.
pub concept Iterator<I> {
    type Item;
    /// The next value; `None` when there is none left.
    /// - `it`: The iterator, which moves to the next value.
    fn next(it: &mut I) -> Option<I::Item>;
}

/// The values of a list one after another, by reference:
/// `for s in names.iter() { ... }`.
/// The view of the bytes of the block is what ties the iterator to the
/// list: while it is used, the list cannot be changed.
pub struct ListIter<T> { block: View<u8, 1>, i: isize, n: isize }
/// The values one after another, by reference:
/// `for s in names.iter() { ... }`.
fn iter<T>(l: &List<T>) -> ListIter<T> {
    unsafe {
        return ListIter { block: View::<u8, 1>::from_raw(l.p as *u8, l.n * sizeof(T)), i: 0, n: l.n };
    }
}
/// The next value; `None` when there is none left.
fn next<T>(it: &mut ListIter<T>) -> Option<&T> {
    if it.i >= it.n { return Option::None; }
    it.i = it.i + 1;
    unsafe { return Option::Some(&*(it.block.as_ptr() as *T).offset(it.i - 1)); }
}

/// The values of a list taken out of it, the list being consumed:
/// `for s in names.into_iter() { ... }`.
pub struct ListIntoIter<T> { l: List<T>, i: isize }
fn drop<T>(it: &mut ListIntoIter<T>) {
    // Those that were not taken; the list then has none to destroy.
    while it.i < it.l.n {
        unsafe { let gone = it.l.p.offset(it.i).read(); }
        it.i = it.i + 1;
    }
    it.l.n = 0;
}
/// The values one after another, taken out of the list, which is consumed.
fn into_iter<T>(l: List<T>) -> ListIntoIter<T> { return ListIntoIter { l: l, i: 0 }; }
/// The next value; `None` when there is none left.
fn next<T>(it: &mut ListIntoIter<T>) -> Option<T> {
    if it.i >= it.l.n { return Option::None; }
    it.i = it.i + 1;
    unsafe { return Option::Some(it.l.p.offset(it.i - 1).read()); }
}

/// The characters of a string, each as its code point.
pub struct StrChars { rest: View<u8, 1> }
/// The characters one after another, each as its code point.
fn chars(s: str) -> StrChars { return StrChars { rest: s.v }; }
/// The next character; `None` at the end.
fn next(c: &mut StrChars) -> Option<u32> {
    let n = c.rest.len();
    if n == 0 { return Option::None; }
    let b = c.rest[0] as u32;
    let mut more = 0;
    let mut code = b;
    if b >= 0xF0u32 { more = 3; code = b & 0x07u32; }
    else if b >= 0xE0u32 { more = 2; code = b & 0x0Fu32; }
    else if b >= 0xC0u32 { more = 1; code = b & 0x1Fu32; }
    for k in 1..more + 1 {
        code = (code << 6u32) | (c.rest[k] as u32 & 0x3Fu32);
    }
    c.rest => c.rest[more + 1..n];
    return Option::Some(code);
}

/// The pieces of a string between the occurrences of a separator, the
/// empty ones included: `"a,,b"` gives `a`, an empty piece and `b`.
pub struct StrSplit { rest: str, sep: str, done: bool }
/// The pieces of the text between the `sep`.
/// - `sep`: What separates the pieces; a panic when it is empty.
fn split(s: str, sep: str) -> StrSplit {
    if sep.v.len() == 0 { panic("the separator of 'split' is empty"); }
    return StrSplit { rest: s, sep: sep, done: false };
}
/// The next piece; `None` at the end.
fn next(s: &mut StrSplit) -> Option<str> {
    if s.done { return Option::None; }
    match find(s.rest, s.sep) {
        Option::Some(i) => {
            let piece = str { v: s.rest.v[0..i] };
            s.rest = str { v: s.rest.v[i + s.sep.v.len()..s.rest.v.len()] };
            return Option::Some(piece);
        }
        Option::None => {
            s.done = true;
            return Option::Some(s.rest);
        }
    }
}

/// The lines of a string, without their end (`\n` or `\r\n`); a last line
/// without end counts, an end at the end of the string adds none.
pub struct StrLines { rest: str }
/// The lines of the text, without their ends.
fn lines(s: str) -> StrLines { return StrLines { rest: s }; }
/// The next line; `None` at the end.
fn next(l: &mut StrLines) -> Option<str> {
    let n = l.rest.v.len();
    if n == 0 { return Option::None; }
    let mut end = 0;
    while end < n && l.rest.v[end] != 10u8 { end = end + 1; }
    let after = end < n ? end + 1 : n;
    let stop = end > 0 && l.rest.v[end - 1] == 13u8 ? end - 1 : end;
    let line = str { v: l.rest.v[0..stop] };
    l.rest = str { v: l.rest.v[after..n] };
    return Option::Some(line);
}

/// The words of a string: what the ASCII spaces separate.
pub struct StrWords { rest: str }
/// The words of the text: what is between its spaces.
fn split_whitespace(s: str) -> StrWords { return StrWords { rest: s }; }
/// The next word; `None` at the end.
fn next(w: &mut StrWords) -> Option<str> {
    let s = trim_start(w.rest);
    let n = s.v.len();
    if n == 0 { return Option::None; }
    let mut end = 0;
    while end < n && !is_space_byte(s.v[end]) { end = end + 1; }
    w.rest = str { v: s.v[end..n] };
    return Option::Some(str { v: s.v[0..end] });
}

extern "C" {
    fn sverd_io_error_kind(code: i32) -> i32;
    fn sverd_io_error_text(code: i32, buf: *mut u8, cap: isize) -> isize;
}

/// What went wrong in an operation of the library `io` (D85).
pub enum IoErrorKind {
    NotFound, PermissionDenied, AlreadyExists, InvalidInput, InvalidPath,
    IsDirectory, NotDirectory, NotEmpty, UnexpectedEof, InvalidData,
    TimedOut, ConnectionRefused, ConnectionLost, Unreachable, Cancelled,
    CommandFailed, Other
}
/// The error of an operation of `io`: its kind, and the code of the
/// system when it comes from it, else 0.
pub struct IoError { pub kind: IoErrorKind, pub code: i32 }

impl IoError {
    /// An error of this kind, with no code of the system.
    /// - `kind`: What went wrong.
    fn new(kind: IoErrorKind) -> IoError { return IoError { kind: kind, code: 0i32 }; }
    /// The error that the system numbers `code`.
    /// - `code`: The number of the error, positive (`errno`).
    fn from_os(code: i32) -> IoError {
        let mut k: i32 = 16;
        unsafe { k = sverd_io_error_kind(code); }
        let mut kind = IoErrorKind::Other;
        if k == 0 { kind = IoErrorKind::NotFound; }
        else if k == 1 { kind = IoErrorKind::PermissionDenied; }
        else if k == 2 { kind = IoErrorKind::AlreadyExists; }
        else if k == 3 { kind = IoErrorKind::InvalidInput; }
        else if k == 4 { kind = IoErrorKind::InvalidPath; }
        else if k == 5 { kind = IoErrorKind::IsDirectory; }
        else if k == 6 { kind = IoErrorKind::NotDirectory; }
        else if k == 7 { kind = IoErrorKind::NotEmpty; }
        else if k == 10 { kind = IoErrorKind::TimedOut; }
        else if k == 11 { kind = IoErrorKind::ConnectionRefused; }
        else if k == 12 { kind = IoErrorKind::ConnectionLost; }
        else if k == 13 { kind = IoErrorKind::Unreachable; }
        else if k == 14 { kind = IoErrorKind::Cancelled; }
        // A code above those of the system is one of the library.
        return IoError { kind: kind, code: code > 100000i32 ? 0i32 : code };
    }
}

/// What the kind of an error says.
fn message(kind: IoErrorKind) -> str {
    match kind {
        IoErrorKind::NotFound => { return "no such file or directory"; }
        IoErrorKind::PermissionDenied => { return "permission denied"; }
        IoErrorKind::AlreadyExists => { return "the file exists already"; }
        IoErrorKind::InvalidInput => { return "invalid argument"; }
        IoErrorKind::InvalidPath => { return "invalid path"; }
        IoErrorKind::IsDirectory => { return "is a directory"; }
        IoErrorKind::NotDirectory => { return "not a directory"; }
        IoErrorKind::NotEmpty => { return "the directory is not empty"; }
        IoErrorKind::UnexpectedEof => { return "unexpected end of file"; }
        IoErrorKind::InvalidData => { return "invalid data"; }
        IoErrorKind::TimedOut => { return "it took too long"; }
        IoErrorKind::ConnectionRefused => { return "connection refused"; }
        IoErrorKind::ConnectionLost => { return "the other side closed the connection"; }
        IoErrorKind::Unreachable => { return "the host cannot be reached"; }
        IoErrorKind::Cancelled => { return "cancelled"; }
        IoErrorKind::CommandFailed => { return "the command failed"; }
        IoErrorKind::Other => { return "input or output error"; }
    }
}

impl Format<IoError> for IoError {
    /// What the system says of the error when it has a code, else the
    /// text of its kind.
    fn fmt(e: &IoError, [[replaces]] out: &mut String, spec: str) {
        if e.code == 0i32 {
            push_str(out, message(e.kind));
            return;
        }
        reserve(&mut out.b, 256);
        let start = out.b.n;
        unsafe {
            let n = sverd_io_error_text(e.code, out.b.p.offset(out.b.n), 256);
            out.b.n = out.b.n + n;
        }
        // The text of the system is in the encoding of the locale: kept
        // only when it is UTF-8.
        if utf8_error_at(view(&out.b)[start..out.b.n]) >= 0 {
            truncate(&mut out.b, start);
            push_str(out, message(e.kind));
        }
        push_str(out, $" (os error {e.code})");
    }
}

extern "C" {
    fn sverd_parse_f64(p: *u8, n: isize, out: *mut f64) -> i32;
}

/// `Some(v)` as `Ok(v)`, `None` as the error `e`: what lets `try` go on
/// with an `Option` in a function that returns a `Result`.
/// - `e`: The error that stands for `None`.
fn ok_or<T, E>(o: Option<T>, e: E) -> Result<T, E> {
    match o {
        Option::Some(v) => { return Result::Ok(v); }
        Option::None => { return Result::Err(e); }
    }
}

/// A value read from its text: `f64::parse("1.5")`. The whole text is the
/// value, with nothing around it; `None` otherwise.
pub concept Parse<T> {
    /// The value that the text is; `None` when it is none.
    /// - `s`: The text, without spaces around the value.
    fn parse(s: str) -> Option<T>;
}

/// The digits of `s` in base ten, as a number of at most `limit`.
fn parse_digits(v: View<u8, 1>, limit: u64) -> Option<u64> {
    let n = v.len();
    if n == 0 { return Option::None; }
    let mut r = 0u64;
    for i in 0..n {
        let c = v[i];
        if c < 48u8 || c > 57u8 { return Option::None; }
        let d = (c - 48u8) as u64;
        if r > (limit - d) / 10u64 { return Option::None; }
        r = r * 10u64 + d;
    }
    return Option::Some(r);
}
/// An integer of at most `bits` bits with its sign: the value, as the
/// bits of an `i64`.
fn parse_signed(s: str, bits: u64) -> Option<i64> {
    let n = s.v.len();
    if n == 0 { return Option::None; }
    let negative = s.v[0] == 45u8;
    let from = negative || s.v[0] == 43u8 ? 1 : 0;
    let most = (1u64 << (bits - 1u64)) - (negative ? 0u64 : 1u64);
    match parse_digits(s.v[from..n], most) {
        Option::Some(m) => {
            if !negative { return Option::Some(m as i64); }
            if m == 0x8000000000000000u64 { return Option::Some(-0x7fffffffffffffffi64 - 1i64); }
            return Option::Some(-(m as i64));
        }
        Option::None => { return Option::None; }
    }
}
fn parse_unsigned(s: str, most: u64) -> Option<u64> {
    let n = s.v.len();
    if n == 0 { return Option::None; }
    let from = s.v[0] == 43u8 ? 1 : 0;
    return parse_digits(s.v[from..n], most);
}

impl Parse<i8> for i8 { fn parse(s: str) -> Option<i8> { match parse_signed(s, 8u64) { Option::Some(v) => { return Option::Some(v as i8); } Option::None => { return Option::None; } } } }
impl Parse<i16> for i16 { fn parse(s: str) -> Option<i16> { match parse_signed(s, 16u64) { Option::Some(v) => { return Option::Some(v as i16); } Option::None => { return Option::None; } } } }
impl Parse<i32> for i32 { fn parse(s: str) -> Option<i32> { match parse_signed(s, 32u64) { Option::Some(v) => { return Option::Some(v as i32); } Option::None => { return Option::None; } } } }
impl Parse<i64> for i64 { fn parse(s: str) -> Option<i64> { return parse_signed(s, 64u64); } }
impl Parse<isize> for isize { fn parse(s: str) -> Option<isize> { match parse_signed(s, 64u64) { Option::Some(v) => { return Option::Some(v as isize); } Option::None => { return Option::None; } } } }
impl Parse<u8> for u8 { fn parse(s: str) -> Option<u8> { match parse_unsigned(s, 0xFFu64) { Option::Some(v) => { return Option::Some(v as u8); } Option::None => { return Option::None; } } } }
impl Parse<u16> for u16 { fn parse(s: str) -> Option<u16> { match parse_unsigned(s, 0xFFFFu64) { Option::Some(v) => { return Option::Some(v as u16); } Option::None => { return Option::None; } } } }
impl Parse<u32> for u32 { fn parse(s: str) -> Option<u32> { match parse_unsigned(s, 0xFFFFFFFFu64) { Option::Some(v) => { return Option::Some(v as u32); } Option::None => { return Option::None; } } } }
impl Parse<u64> for u64 { fn parse(s: str) -> Option<u64> { return parse_unsigned(s, 0xFFFFFFFFFFFFFFFFu64); } }
impl Parse<usize> for usize { fn parse(s: str) -> Option<usize> { match parse_unsigned(s, 0xFFFFFFFFFFFFFFFFu64) { Option::Some(v) => { return Option::Some(v as usize); } Option::None => { return Option::None; } } } }
impl Parse<f64> for f64 {
    fn parse(s: str) -> Option<f64> {
        let mut v = 0.0;
        let mut ok: i32 = 0;
        unsafe { ok = sverd_parse_f64(s.v.as_ptr(), s.v.len(), &mut v as *mut f64); }
        if ok == 0 { return Option::None; }
        return Option::Some(v);
    }
}
impl Parse<f32> for f32 {
    fn parse(s: str) -> Option<f32> {
        match f64::parse(s) {
            Option::Some(v) => { return Option::Some(v as f32); }
            Option::None => { return Option::None; }
        }
    }
}
impl Parse<bool> for bool {
    fn parse(s: str) -> Option<bool> {
        if s == "true" { return Option::Some(true); }
        if s == "false" { return Option::Some(false); }
        return Option::None;
    }
}

impl String {
    /// The string that owns these bytes, when they are UTF-8: nothing is
    /// copied.
    /// - `bytes`: The bytes, which the string takes.
    fn from_bytes(bytes: List<u8>) -> Result<String, Utf8Error> {
        let at = utf8_error_at(view(&bytes));
        if at >= 0 { return Result::Err(Utf8Error { at: at }); }
        return Result::Ok(String { b: bytes });
    }
    /// A string of the bytes of `v`, each byte that is not of a character
    /// replaced by U+FFFD.
    /// - `v`: The bytes, which are copied.
    fn from_utf8_lossy(v: View<u8, 1>) -> String {
        let mut r = String::new();
        let mut rest = v;
        while rest.len() > 0 {
            let at = utf8_error_at(rest);
            if at < 0 {
                extend(&mut r.b, rest);
                break;
            }
            extend(&mut r.b, rest[0..at]);
            push_char(&mut r, 0xFFFDu32);
            rest => rest[at + 1..rest.len()];
        }
        return r;
    }
}

/// Whether the elements of `a` follow one another in memory. A block of a
/// matrix keeps the distance between the columns of the matrix: they do
/// not, unless it is made of whole columns or of one.
[[pure]] fn is_contiguous<T, R: isize>(a: View<T, R>) -> bool {
    let mut together: isize = 1;
    for d in 0..R {
        if a.extent(d) > 1 && a.stride(d) != together { return false; }
        together *= a.extent(d);
    }
    return true;
}

/// A type whose every pattern of bits is a value: the integers and the
/// floats. It is what the library asks to read values from the bytes of a
/// file. `bool`, enums and structs are not: a program has no impl of this
/// concept. `npy_descr` is the name NumPy gives the type.
pub concept Plain<T> requires Copy<T> {
    /// The name NumPy gives the type: `<f8` for `f64`.
    /// - `x`: Any value of the type: it is not read.
    fn npy_descr(x: T) -> str;
}
impl Plain<i8> for i8 { fn npy_descr(x: i8) -> str { return "|i1"; } }
impl Plain<i16> for i16 { fn npy_descr(x: i16) -> str { return "<i2"; } }
impl Plain<i32> for i32 { fn npy_descr(x: i32) -> str { return "<i4"; } }
impl Plain<i64> for i64 { fn npy_descr(x: i64) -> str { return "<i8"; } }
impl Plain<isize> for isize { fn npy_descr(x: isize) -> str { return "<i8"; } }
impl Plain<u8> for u8 { fn npy_descr(x: u8) -> str { return "|u1"; } }
impl Plain<u16> for u16 { fn npy_descr(x: u16) -> str { return "<u2"; } }
impl Plain<u32> for u32 { fn npy_descr(x: u32) -> str { return "<u4"; } }
impl Plain<u64> for u64 { fn npy_descr(x: u64) -> str { return "<u8"; } }
impl Plain<usize> for usize { fn npy_descr(x: usize) -> str { return "<u8"; } }
impl Plain<f32> for f32 { fn npy_descr(x: f32) -> str { return "<f4"; } }
impl Plain<f64> for f64 { fn npy_descr(x: f64) -> str { return "<f8"; } }

/// The floating-point types, `f32` and `f64`: what `complex<T>` is made
/// of. A program has no impl of this concept.
pub concept Float<T> requires Numeric<T>, One<T> {
    fn operator-(a: T, b: T) -> T;
    fn operator/(a: T, b: T) -> T;
    fn operator==(a: T, b: T) -> bool;
    fn float_sqrt(x: T) -> T;
    fn float_neg(x: T) -> T;
    fn float_from(x: f64) -> T;
    fn float_to(x: T) -> f64;
}
impl Float<f64> for f64 {
    [[pure]] fn float_sqrt(x: f64) -> f64 { return sqrt(x); }
    [[pure]] fn float_neg(x: f64) -> f64 { return -x; }
    [[pure]] fn float_from(x: f64) -> f64 { return x; }
    [[pure]] fn float_to(x: f64) -> f64 { return x; }
}
impl Float<f32> for f32 {
    [[pure]] fn float_sqrt(x: f32) -> f32 { return sqrt(x); }
    [[pure]] fn float_neg(x: f32) -> f32 { return -x; }
    [[pure]] fn float_from(x: f64) -> f32 { return x as f32; }
    [[pure]] fn float_to(x: f32) -> f64 { return x as f64; }
}

/// A complex number, `complex<f32>` or `complex<f64>`: its real and
/// imaginary parts, laid out as `_Complex` of C99.
pub struct complex<T> where T: Float { pub re: T, pub im: T }

/// `complex(re, im)`.
/// - `re`: The real part.
/// - `im`: The imaginary part.
[[pure]] fn complex<T>(re: T, im: T) -> complex<T> where T: Float { return complex::<T> { re: re, im: im }; }

[[pure]] fn operator+<T>(a: complex<T>, b: complex<T>) -> complex<T> where T: Float {
    return complex::<T> { re: a.re + b.re, im: a.im + b.im };
}
[[pure]] fn operator-<T>(a: complex<T>, b: complex<T>) -> complex<T> where T: Float {
    return complex::<T> { re: a.re - b.re, im: a.im - b.im };
}
[[pure]] fn operator*<T>(a: complex<T>, b: complex<T>) -> complex<T> where T: Float {
    return complex::<T> { re: a.re * b.re - a.im * b.im, im: a.re * b.im + a.im * b.re };
}
/// The quotient by the formula of the textbook: no scaling against
/// overflow of the squares.
[[pure]] fn operator/<T>(a: complex<T>, b: complex<T>) -> complex<T> where T: Float {
    let d = b.re * b.re + b.im * b.im;
    return complex::<T> { re: (a.re * b.re + a.im * b.im) / d, im: (a.im * b.re - a.re * b.im) / d };
}
[[pure]] fn operator-<T>(a: complex<T>) -> complex<T> where T: Float {
    return complex::<T> { re: float_neg(a.re), im: float_neg(a.im) };
}
[[pure]] fn operator==<T>(a: complex<T>, b: complex<T>) -> bool where T: Float { return a.re == b.re && a.im == b.im; }
[[pure]] fn operator!=<T>(a: complex<T>, b: complex<T>) -> bool where T: Float { return !(a.re == b.re && a.im == b.im); }
// With a real on one side.
[[pure]] fn operator*<T>(k: T, a: complex<T>) -> complex<T> where T: Float { return complex::<T> { re: k * a.re, im: k * a.im }; }
[[pure]] fn operator*<T>(a: complex<T>, k: T) -> complex<T> where T: Float { return complex::<T> { re: a.re * k, im: a.im * k }; }
[[pure]] fn operator/<T>(a: complex<T>, k: T) -> complex<T> where T: Float { return complex::<T> { re: a.re / k, im: a.im / k }; }
[[pure]] fn operator+<T>(a: complex<T>, k: T) -> complex<T> where T: Float { return complex::<T> { re: a.re + k, im: a.im }; }
[[pure]] fn operator+<T>(k: T, a: complex<T>) -> complex<T> where T: Float { return complex::<T> { re: k + a.re, im: a.im }; }
[[pure]] fn operator-<T>(a: complex<T>, k: T) -> complex<T> where T: Float { return complex::<T> { re: a.re - k, im: a.im }; }

/// The conjugate.
[[pure]] fn conj<T>(a: complex<T>) -> complex<T> where T: Float { return complex::<T> { re: a.re, im: float_neg(a.im) }; }
/// The square of the modulus.
[[pure]] fn norm2<T>(a: complex<T>) -> T where T: Float { return a.re * a.re + a.im * a.im; }
/// The modulus, by the square root of `norm2`.
[[pure]] fn modulus<T>(a: complex<T>) -> T where T: Float { return float_sqrt(a.re * a.re + a.im * a.im); }

impl<T> Zero<complex<T>> for complex<T> where T: Float {
    [[pure]] fn zero() -> complex<T> { return complex::<T> { re: T::zero(), im: T::zero() }; }
}
impl<T> One<complex<T>> for complex<T> where T: Float {
    [[pure]] fn one() -> complex<T> { return complex::<T> { re: T::one(), im: T::zero() }; }
}

// `1.5+2i`, each part with the format of the hole.
impl Format<complex<f64>> for complex<f64> {
    fn fmt(x: &complex<f64>, [[replaces]] out: &mut String, spec: str) {
        fmt_float(out, x.re, 0i32, spec);
        let mut im = String::new();
        fmt_float(&mut im, x.im, 0i32, spec);
        if !starts_with(im.as_str(), "-") { push_str(out, "+"); }
        push_str(out, im.as_str());
        push_str(out, "i");
    }
}
impl Format<complex<f32>> for complex<f32> {
    fn fmt(x: &complex<f32>, [[replaces]] out: &mut String, spec: str) {
        fmt_float(out, x.re as f64, 1i32, spec);
        let mut im = String::new();
        fmt_float(&mut im, x.im as f64, 1i32, spec);
        if !starts_with(im.as_str(), "-") { push_str(out, "+"); }
        push_str(out, im.as_str());
        push_str(out, "i");
    }
}
// Any bits are a complex number: arrays of them are read and written as
// they are, and are the `complex128` and `complex64` of NumPy.
impl Plain<complex<f64>> for complex<f64> { fn npy_descr(x: complex<f64>) -> str { return "<c16"; } }
impl Plain<complex<f32>> for complex<f32> { fn npy_descr(x: complex<f32>) -> str { return "<c8"; } }

/// The numbers of the language, with the first and the last value of each;
/// the infinities for the floats. `min` and `max` take them. A program has no
/// impl of this concept.
pub concept Extremes<T> requires Ordered<T> {
    fn lowest() -> T;
    fn highest() -> T;
}
impl Extremes<i8> for i8 {
    [[pure]] fn lowest() -> i8 { return -128; }
    [[pure]] fn highest() -> i8 { return 127; }
}
impl Extremes<i16> for i16 {
    [[pure]] fn lowest() -> i16 { return -32768; }
    [[pure]] fn highest() -> i16 { return 32767; }
}
impl Extremes<i32> for i32 {
    [[pure]] fn lowest() -> i32 { return -2147483648; }
    [[pure]] fn highest() -> i32 { return 2147483647; }
}
impl Extremes<i64> for i64 {
    [[pure]] fn lowest() -> i64 { return -9223372036854775808; }
    [[pure]] fn highest() -> i64 { return 9223372036854775807; }
}
impl Extremes<isize> for isize {
    [[pure]] fn lowest() -> isize { return -9223372036854775808; }
    [[pure]] fn highest() -> isize { return 9223372036854775807; }
}
impl Extremes<u8> for u8 {
    [[pure]] fn lowest() -> u8 { return 0; }
    [[pure]] fn highest() -> u8 { return 255; }
}
impl Extremes<u16> for u16 {
    [[pure]] fn lowest() -> u16 { return 0; }
    [[pure]] fn highest() -> u16 { return 65535; }
}
impl Extremes<u32> for u32 {
    [[pure]] fn lowest() -> u32 { return 0; }
    [[pure]] fn highest() -> u32 { return 4294967295; }
}
impl Extremes<u64> for u64 {
    [[pure]] fn lowest() -> u64 { return 0; }
    [[pure]] fn highest() -> u64 { return 18446744073709551615; }
}
impl Extremes<usize> for usize {
    [[pure]] fn lowest() -> usize { return 0; }
    [[pure]] fn highest() -> usize { return 18446744073709551615; }
}
impl Extremes<f32> for f32 {
    [[pure]] fn lowest() -> f32 { return -1.0 / 0.0; }
    [[pure]] fn highest() -> f32 { return 1.0 / 0.0; }
}
impl Extremes<f64> for f64 {
    [[pure]] fn lowest() -> f64 { return -1.0 / 0.0; }
    [[pure]] fn highest() -> f64 { return 1.0 / 0.0; }
}

/// Destroys `x` now instead of at the end of its block: `std::drop(x)`.
/// - `x`: The value, which is consumed.
fn drop<T>(x: T) { }

/// The extents of an array or of a view, one per dimension: what
/// `Array::<T, R>::new` and `View::<T, R>::from_raw` take for an array or a
/// view of the same shape.
/// - `v`: The array or the view.
[[pure]] fn extents<T, R: isize>(v: View<T, R, Strided>) -> [R]isize {
    let mut e = [0; R];
    for d in 0..R { e[d] = v.extent(d); }
    return e;
}
impl<T, R: isize> Array<T, R> {
    /// An array of zeros with the extents of `v`.
    /// - `v`: The array or the view whose extents it has.
    fn like<U>(v: View<U, R, Strided>) -> Array<T, R> { return Array::<T, R>::new(extents(v)); }
}

/// A type whose values are added, without the rest of `Numeric`; and one
/// whose operator takes its operands by reference. The others likewise.
pub concept Addition<T> { fn operator+(a: T, b: T) -> T; }
pub concept AdditionRef<T> { fn operator+(a: &T, b: &T) -> T; }
pub concept Multiplication<T> { fn operator*(a: T, b: T) -> T; }
pub concept MultiplicationRef<T> { fn operator*(a: &T, b: &T) -> T; }
pub concept OrderedRef<T> { fn operator<(a: &T, b: &T) -> bool; }

// The reductions of an array, of a view, or of an expression on them, which
// is computed as the loop goes, without a temporary (`[[fused]]`, D100). Of
// the forms that accept a type, a call takes the first.

/// The sum of the elements of an array or of an expression on arrays, without
/// a temporary: `sum(a * b)`. The order is not said; zero when there is no
/// element.
/// - `v`: An array, a view, or an expression on them.
[[pure]] fn sum<T, R: isize>([[fused]] v: View<T, R>) -> T where T: Numeric {
    let mut s = T::zero();
    reduce(+: s) for x in v { s += x; }
    return s;
}
/// The sum of the elements of an array or of an expression on arrays, without
/// a temporary: `sum(a * b)`. The order is not said; zero when there is no
/// element.
/// - `v`: An array, a view, or an expression on them.
[[pure]] fn sum<T, R: isize>([[fused]] v: View<T, R>) -> T where T: Copy, T: Zero, T: Addition {
    let mut s = T::zero();
    reduce(+: s) for x in v { s += x; }
    return s;
}
/// The sum of the elements of an array or of an expression on arrays, without
/// a temporary: `sum(a * b)`. The order is not said; zero when there is no
/// element.
/// - `v`: An array, a view, or an expression on them.
fn sum<T, R: isize>([[fused]] v: View<T, R>) -> T where T: Copy, T: Zero, T: AdditionRef {
    let mut s = T::zero();
    reduce(+: s) for x in v { s += x; }
    return s;
}
/// The product of the elements of an array or of an expression on arrays. The
/// order is not said; one when there is no element.
/// - `v`: An array, a view, or an expression on them.
[[pure]] fn product<T, R: isize>([[fused]] v: View<T, R>) -> T where T: Numeric, T: One {
    let mut p = T::one();
    reduce(*: p) for x in v { p *= x; }
    return p;
}
/// The product of the elements of an array or of an expression on arrays. The
/// order is not said; one when there is no element.
/// - `v`: An array, a view, or an expression on them.
[[pure]] fn product<T, R: isize>([[fused]] v: View<T, R>) -> T where T: Copy, T: One, T: Multiplication {
    let mut p = T::one();
    reduce(*: p) for x in v { p *= x; }
    return p;
}
/// The product of the elements of an array or of an expression on arrays. The
/// order is not said; one when there is no element.
/// - `v`: An array, a view, or an expression on them.
fn product<T, R: isize>([[fused]] v: View<T, R>) -> T where T: Copy, T: One, T: MultiplicationRef {
    let mut p = T::one();
    reduce(*: p) for x in v { p *= x; }
    return p;
}
/// The smallest element by the `operator<` of its type, the first of those
/// that are equal; a panic when there is no element.
/// - `v`: An array, a view, or an expression on them.
fn minval<T, R: isize>([[fused]] v: View<T, R>) -> T where T: Ordered {
    let mut m = Option::<T>::None;
    for x in v {
        match m {
            Option::Some(best) => { if x < best { m = Option::Some(x); } }
            Option::None => { m = Option::Some(x); }
        }
    }
    if is_none(&m) { panic("'minval' of an array that has no element"); }
    return unwrap(m);
}
/// The greatest element by the `operator<` of its type, the first of those
/// that are equal; a panic when there is no element.
/// - `v`: An array, a view, or an expression on them.
fn maxval<T, R: isize>([[fused]] v: View<T, R>) -> T where T: Ordered {
    let mut m = Option::<T>::None;
    for x in v {
        match m {
            Option::Some(best) => { if best < x { m = Option::Some(x); } }
            Option::None => { m = Option::Some(x); }
        }
    }
    if is_none(&m) { panic("'maxval' of an array that has no element"); }
    return unwrap(m);
}
/// The smallest element by the `operator<` of its type, the first of those
/// that are equal; a panic when there is no element.
/// - `v`: An array, a view, or an expression on them.
fn minval<T, R: isize>([[fused]] v: View<T, R>) -> T where T: Copy, T: OrderedRef {
    let mut m = Option::<T>::None;
    for x in v {
        match m {
            Option::Some(best) => { if x < best { m = Option::Some(x); } }
            Option::None => { m = Option::Some(x); }
        }
    }
    if is_none(&m) { panic("'minval' of an array that has no element"); }
    return unwrap(m);
}
/// The greatest element by the `operator<` of its type, the first of those
/// that are equal; a panic when there is no element.
/// - `v`: An array, a view, or an expression on them.
fn maxval<T, R: isize>([[fused]] v: View<T, R>) -> T where T: Copy, T: OrderedRef {
    let mut m = Option::<T>::None;
    for x in v {
        match m {
            Option::Some(best) => { if best < x { m = Option::Some(x); } }
            Option::None => { m = Option::Some(x); }
        }
    }
    if is_none(&m) { panic("'maxval' of an array that has no element"); }
    return unwrap(m);
}
/// The smallest element of an array or of an expression on arrays. A NaN is
/// ignored.
/// - `v`: An array, a view, or an expression on them.
[[pure]] fn minval<T, R: isize>([[fused]] v: View<T, R>) -> T where T: Extremes {
    let mut m = T::highest();
    reduce(min: m) for x in v { m = min(m, x); }
    return m;
}
/// The greatest element of an array or of an expression on arrays:
/// `maxval(abs(a))`. A NaN is ignored.
/// - `v`: An array, a view, or an expression on them.
[[pure]] fn maxval<T, R: isize>([[fused]] v: View<T, R>) -> T where T: Extremes {
    let mut m = T::lowest();
    reduce(max: m) for x in v { m = max(m, x); }
    return m;
}
/// Whether an element of a mask is true: `any(a > 1.0)`.
/// - `v`: A mask: an array of `bool`, or a condition on arrays.
[[pure]] fn any<R: isize>([[fused]] v: View<bool, R>) -> bool {
    let mut r = false;
    for x in v { if x { r = true; } }
    return r;
}
/// Whether every element of a mask is true: `all(a == b)`.
/// - `v`: A mask: an array of `bool`, or a condition on arrays.
[[pure]] fn all<R: isize>([[fused]] v: View<bool, R>) -> bool {
    let mut r = true;
    for x in v { if !x { r = false; } }
    return r;
}
/// How many elements of a mask are true: `count(a > 1.0)`.
/// - `v`: A mask: an array of `bool`, or a condition on arrays.
[[pure]] fn count<R: isize>([[fused]] v: View<bool, R>) -> isize {
    let mut n: isize = 0;
    for x in v { n += x ? 1 : 0; }
    return n;
}
)sverd"
