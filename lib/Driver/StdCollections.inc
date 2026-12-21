// The collections of the prelude (plan §9, D105): `Map`, `Set`, `Deque`,
// `Heap`, `BitSet`. Sverd source, read after `Std.inc` as the same buffer.
R"sverd(
/// What the key of a `Map` or the value of a `Set` can do: give a number
/// that two equal keys share, and say whether two keys are equal. The
/// integers, `bool` and `String` are keys; a type of the program is one by
/// `impl Key<P> for P { ... }`.
pub concept Key<K> {
    /// A number that is the same for two keys that are equal.
    /// - `k`: The key.
    fn hash(k: &K) -> u64;
    /// Whether the two keys are the same key.
    /// - `a`: A key.
    /// - `b`: Another.
    fn same(a: &K, b: &K) -> bool;
}
/// Mixes the bits of `x`, so that close numbers give far ones.
/// - `x`: The number.
[[pure]] fn hash_mix(x: u64) -> u64 {
    let mut z = x + 0x9E3779B97F4A7C15u64;
    z = (z ^ (z >> 30u64)) * 0xBF58476D1CE4E5B9u64;
    z = (z ^ (z >> 27u64)) * 0x94D049BB133111EBu64;
    return z ^ (z >> 31u64);
}
/// A number for these bytes, the same for the same bytes: what `hash` is
/// for a `String`, and what the `hash` of a type of the program can be made
/// of.
/// - `v`: The bytes.
[[pure]] fn hash_bytes(v: View<u8, 1>) -> u64 {
    let mut h = 0xCBF29CE484222325u64;
    for i in 0..v.len() { h = (h ^ v[i] as u64) * 0x100000001B3u64; }
    return hash_mix(h);
}
impl Key<i8> for i8 { fn hash(k: &i8) -> u64 { return hash_mix(*k as u64); } fn same(a: &i8, b: &i8) -> bool { return *a == *b; } }
impl Key<i16> for i16 { fn hash(k: &i16) -> u64 { return hash_mix(*k as u64); } fn same(a: &i16, b: &i16) -> bool { return *a == *b; } }
impl Key<i32> for i32 { fn hash(k: &i32) -> u64 { return hash_mix(*k as u64); } fn same(a: &i32, b: &i32) -> bool { return *a == *b; } }
impl Key<i64> for i64 { fn hash(k: &i64) -> u64 { return hash_mix(*k as u64); } fn same(a: &i64, b: &i64) -> bool { return *a == *b; } }
impl Key<isize> for isize { fn hash(k: &isize) -> u64 { return hash_mix(*k as u64); } fn same(a: &isize, b: &isize) -> bool { return *a == *b; } }
impl Key<u8> for u8 { fn hash(k: &u8) -> u64 { return hash_mix(*k as u64); } fn same(a: &u8, b: &u8) -> bool { return *a == *b; } }
impl Key<u16> for u16 { fn hash(k: &u16) -> u64 { return hash_mix(*k as u64); } fn same(a: &u16, b: &u16) -> bool { return *a == *b; } }
impl Key<u32> for u32 { fn hash(k: &u32) -> u64 { return hash_mix(*k as u64); } fn same(a: &u32, b: &u32) -> bool { return *a == *b; } }
impl Key<u64> for u64 { fn hash(k: &u64) -> u64 { return hash_mix(*k); } fn same(a: &u64, b: &u64) -> bool { return *a == *b; } }
impl Key<usize> for usize { fn hash(k: &usize) -> u64 { return hash_mix(*k as u64); } fn same(a: &usize, b: &usize) -> bool { return *a == *b; } }
impl Key<bool> for bool { fn hash(k: &bool) -> u64 { return *k ? 1u64 : 0u64; } fn same(a: &bool, b: &bool) -> bool { return *a == *b; } }
impl Key<String> for String {
    fn hash(k: &String) -> u64 { return hash_bytes(bytes(k)); }
    fn same(a: &String, b: &String) -> bool { return as_str(a) == as_str(b); }
}

/// A table from keys to values (D105): a key has one value, found in a time
/// that does not depend on how many there are. `keys` and `values` give them
/// in the order they were added, as long as none is removed.
pub struct Map<K, V> where K: Key { keys: List<K>, values: List<V>, hashes: List<u64>, slots: List<isize> }

impl<K, V> Map<K, V> where K: Key {
    /// An empty table; nothing is allocated before the first key.
    fn new() -> Map<K, V> {
        return Map { keys: List::<K>::new(), values: List::<V>::new(), hashes: List::<u64>::new(), slots: List::<isize>::new() };
    }
}

/// The slot of a number in a table of `n` slots, a power of two.
[[pure]] fn map_slot(h: u64, n: isize) -> isize { return (h & (n - 1) as u64) as isize; }
/// The entry of the key, or -1.
fn map_find<K, V>(m: &Map<K, V>, k: &K, h: u64) -> isize where K: Key {
    let n = len(&m.slots);
    if n == 0 { return -1; }
    let mut s = map_slot(h, n);
    while true {
        let e = *get(&m.slots, s);
        if e < 0 { return -1; }
        if *get(&m.hashes, e) == h && same(get(&m.keys, e), k) { return e; }
        s = (s + 1) & (n - 1);
    }
    return -1;
}
/// The slot that holds the entry `e`, whose number is `h`.
fn map_slot_of(slots: &List<isize>, h: u64, e: isize) -> isize {
    let n = len(slots);
    let mut s = map_slot(h, n);
    while *get(slots, s) != e { s = (s + 1) & (n - 1); }
    return s;
}
/// Puts the entry `e` in the first free slot from where its number sends it.
fn map_place(slots: &mut List<isize>, h: u64, e: isize) {
    let n = len(slots);
    let mut s = map_slot(h, n);
    while *get(slots, s) >= 0 { s = (s + 1) & (n - 1); }
    *get_mut(slots, s) = e;
}
/// A new entry, which no key of the table equals.
fn map_add<K, V>([[replaces]] m: &mut Map<K, V>, k: K, v: V, h: u64) where K: Key {
    let n = len(&m.slots);
    // Twice the slots, when three quarters of them would be taken.
    if (len(&m.hashes) + 1) * 4 > n * 3 {
        if n > 0x1fffffffffffffff { panic("the size of a table overflows"); }
        let wide = n == 0 ? 8 : n * 2;
        let mut next = List::<isize>::with_capacity(wide);
        for i in 0..wide { push(&mut next, -1); }
        for i in 0..len(&m.hashes) { map_place(&mut next, *get(&m.hashes, i), i); }
        m.slots = next;
    }
    push(&mut m.keys, k);
    push(&mut m.values, v);
    push(&mut m.hashes, h);
    map_place(&mut m.slots, h, len(&m.hashes) - 1);
}

/// The number of keys.
fn len<K, V>(m: &Map<K, V>) -> isize where K: Key { return len(&m.keys); }
/// Whether it has no key.
fn is_empty<K, V>(m: &Map<K, V>) -> bool where K: Key { return len(&m.keys) == 0; }
/// Whether the key has a value.
/// - `k`: The key.
fn contains<K, V>(m: &Map<K, V>, k: &K) -> bool where K: Key { return map_find(m, k, hash(k)) >= 0; }
/// The value of the key; `None` when it has none.
/// - `k`: The key.
fn get<K, V>(m: &Map<K, V>, k: &K) -> Option<&V> where K: Key {
    let e = map_find(m, k, hash(k));
    if e < 0 { return Option::None; }
    return Option::Some(get(&m.values, e));
}
/// Gives the key this value: the one it had, or `None` when it is new.
/// - `k`: The key, moved into the table.
/// - `v`: Its value, moved into the table.
fn insert<K, V>([[replaces]] m: &mut Map<K, V>, k: K, v: V) -> Option<V> where K: Key {
    let h = hash(&k);
    let e = map_find(m, &k, h);
    if e >= 0 { return Option::Some(set(&mut m.values, e, v)); }
    map_add(m, k, v, h);
    return Option::None;
}
/// The value of the key, to be changed in place: `*m.at(k, 0) += 1` counts.
/// A key that has none is first given `v`.
/// - `k`: The key, moved into the table when it is new.
/// - `v`: The value of a new key.
fn at<K, V>([[replaces]] m: &mut Map<K, V>, k: K, v: V) -> &mut V where K: Key {
    let h = hash(&k);
    let mut e = map_find(m, &k, h);
    if e < 0 {
        map_add(m, k, v, h);
        e = len(&m.keys) - 1;
    }
    return get_mut(&mut m.values, e);
}
/// Takes the key out: the value it had, or `None`. The last key added takes
/// its place in the order of `keys` and `values`.
/// - `k`: The key.
fn remove<K, V>([[replaces]] m: &mut Map<K, V>, k: &K) -> Option<V> where K: Key {
    let h = hash(k);
    let e = map_find(m, k, h);
    if e < 0 { return Option::None; }
    let n = len(&m.slots);
    let last = len(&m.keys) - 1;
    // The slot of the last entry now names the place it will take.
    let tail = map_slot_of(&m.slots, *get(&m.hashes, last), last);
    let mut hole = map_slot_of(&m.slots, h, e);
    if last != e { *get_mut(&mut m.slots, tail) = e; }
    // The slots after the one that empties move back, so that no search
    // stops before its key.
    let mut i = (hole + 1) & (n - 1);
    while *get(&m.slots, i) >= 0 {
        let at = *get(&m.slots, i);
        let home = map_slot(*get(&m.hashes, at == e && last != e ? last : at), n);
        if ((i - home) & (n - 1)) >= ((i - hole) & (n - 1)) {
            *get_mut(&mut m.slots, hole) = at;
            hole = i;
        }
        i = (i + 1) & (n - 1);
    }
    *get_mut(&mut m.slots, hole) = -1;
    swap_remove(&mut m.hashes, e);
    swap_remove(&mut m.keys, e);
    return Option::Some(swap_remove(&mut m.values, e));
}
/// Every key taken out.
fn clear<K, V>([[replaces]] m: &mut Map<K, V>) where K: Key {
    clear(&mut m.keys);
    clear(&mut m.values);
    clear(&mut m.hashes);
    clear(&mut m.slots);
}
/// The keys one after another, by reference: `for k in m.keys() { ... }`.
fn keys<K, V>(m: &Map<K, V>) -> ListIter<K> where K: Key { return iter(&m.keys); }
/// The values one after another, by reference, in the order of `keys`.
fn values<K, V>(m: &Map<K, V>) -> ListIter<V> where K: Key { return iter(&m.values); }
/// The key of rank `i` in the order of `keys`: `for i in 0..m.len()` reads
/// each key with its value.
/// - `i`: Its rank, from 0; a panic when there is none.
fn key_at<K, V>(m: &Map<K, V>, i: isize) -> &K where K: Key { return get(&m.keys, i); }
/// The value of rank `i` in the order of `keys`.
/// - `i`: Its rank, from 0; a panic when there is none.
fn value_at<K, V>(m: &Map<K, V>, i: isize) -> &V where K: Key { return get(&m.values, i); }

fn map_find_str<V>(m: &Map<String, V>, k: str) -> isize {
    let n = len(&m.slots);
    if n == 0 { return -1; }
    let h = hash_bytes(bytes(k));
    let mut s = map_slot(h, n);
    while true {
        let e = *get(&m.slots, s);
        if e < 0 { return -1; }
        if *get(&m.hashes, e) == h && as_str(get(&m.keys, e)) == k { return e; }
        s = (s + 1) & (n - 1);
    }
    return -1;
}
/// The value of a key given as a text, without making a `String` of it.
/// - `k`: The key.
fn get<V>(m: &Map<String, V>, k: str) -> Option<&V> {
    let e = map_find_str(m, k);
    if e < 0 { return Option::None; }
    return Option::Some(get(&m.values, e));
}
/// Whether a key given as a text has a value.
/// - `k`: The key.
fn contains<V>(m: &Map<String, V>, k: str) -> bool { return map_find_str(m, k) >= 0; }

/// Values without order nor repetition (D105): whether one is there is
/// found in a time that does not depend on how many there are.
pub struct Set<T> where T: Key { m: Map<T, Unit> }
impl<T> Set<T> where T: Key {
    /// An empty set.
    fn new() -> Set<T> { return Set { m: Map::<T, Unit>::new() }; }
}
/// The number of values.
fn len<T>(s: &Set<T>) -> isize where T: Key { return len(&s.m); }
/// Whether it has no value.
fn is_empty<T>(s: &Set<T>) -> bool where T: Key { return len(&s.m) == 0; }
/// Whether the value is there.
/// - `x`: The value.
fn contains<T>(s: &Set<T>, x: &T) -> bool where T: Key { return contains(&s.m, x); }
/// Adds the value: whether it was new.
/// - `x`: The value, moved into the set.
fn insert<T>([[replaces]] s: &mut Set<T>, x: T) -> bool where T: Key {
    if contains(&s.m, &x) { return false; }
    insert(&mut s.m, x, Unit { });
    return true;
}
/// Takes the value out: whether it was there.
/// - `x`: The value.
fn remove<T>([[replaces]] s: &mut Set<T>, x: &T) -> bool where T: Key {
    return is_some(&remove(&mut s.m, x));
}
/// Every value taken out.
fn clear<T>([[replaces]] s: &mut Set<T>) where T: Key { clear(&mut s.m); }
/// The values one after another, by reference: `for x in s.iter() { ... }`.
fn iter<T>(s: &Set<T>) -> ListIter<T> where T: Key { return keys(&s.m); }
/// Whether a value given as a text is there.
/// - `x`: The value.
fn contains(s: &Set<String>, x: str) -> bool { return contains(&s.m, x); }

/// A queue with two ends (D105): values are added and taken at the front
/// and at the back in a time that does not depend on how many there are.
pub struct Deque<T> { p: *mut T, cap: isize, head: isize, n: isize }
fn drop<T>(d: &mut Deque<T>) {
    while d.n > 0 {
        d.n -= 1;
        unsafe { let gone = d.p.offset(deque_at(d, d.n)).read(); }
    }
    unsafe { sverd_mem_free(d.p as *mut u8); }
}
impl<T> Deque<T> {
    /// An empty queue; nothing is allocated before the first value.
    fn new() -> Deque<T> {
        unsafe { return Deque { p: 0 as usize as *mut T, cap: 0, head: 0, n: 0 }; }
    }
}
/// Where the value of rank `i` is in the block. The capacity is a power
/// of two (4, then doubled by `deque_grow`): a mask, no comparison.
fn deque_at<T>(d: &Deque<T>, i: isize) -> isize {
    return (d.head + i) & (d.cap - 1);
}
/// A block twice as long, the values in order from its start.
fn deque_grow<T>([[replaces]] d: &mut Deque<T>) {
    if d.n < d.cap { return; }
    if d.cap > 0x1fffffffffffffff { panic("the size of a queue overflows"); }
    let cap = d.cap == 0 ? 4 : d.cap * 2;
    unsafe {
        let p = sverd_mem_realloc(0 as usize as *mut u8, cap, sizeof(T)) as *mut T;
        let first = d.cap - d.head;
        if d.n > 0 {
            sverd_mem_move(p as *mut u8, d.p.offset(d.head) as *u8, first, sizeof(T));
            sverd_mem_move(p.offset(first) as *mut u8, d.p as *u8, d.n - first, sizeof(T));
        }
        sverd_mem_free(d.p as *mut u8);
        d.p = p;
    }
    d.cap = cap;
    d.head = 0;
}
/// The number of values.
fn len<T>(d: &Deque<T>) -> isize { return d.n; }
/// Whether it has no value.
fn is_empty<T>(d: &Deque<T>) -> bool { return d.n == 0; }
/// `v` added at the back.
/// - `v`: The value, moved into the queue.
fn push_back<T>([[replaces]] d: &mut Deque<T>, v: T) {
    deque_grow(d);
    unsafe { d.p.offset(deque_at(d, d.n)).write(v); }
    d.n += 1;
}
/// `v` added at the front.
/// - `v`: The value, moved into the queue.
fn push_front<T>([[replaces]] d: &mut Deque<T>, v: T) {
    deque_grow(d);
    d.head = (d.head - 1) & (d.cap - 1);
    unsafe { d.p.offset(d.head).write(v); }
    d.n += 1;
}
/// The value at the front taken out; `None` when there is none.
fn pop_front<T>([[replaces]] d: &mut Deque<T>) -> Option<T> {
    if d.n == 0 { return Option::None; }
    let at = d.head;
    d.head = deque_at(d, 1);
    d.n -= 1;
    unsafe { return Option::Some(d.p.offset(at).read()); }
}
/// The value at the back taken out; `None` when there is none.
fn pop_back<T>([[replaces]] d: &mut Deque<T>) -> Option<T> {
    if d.n == 0 { return Option::None; }
    d.n -= 1;
    unsafe { return Option::Some(d.p.offset(deque_at(d, d.n)).read()); }
}
/// The value of rank `i` from the front; a panic when there is none.
/// - `i`: Its rank, from 0.
fn get<T>(d: &Deque<T>, i: isize) -> &T {
    if (i as usize) >= (d.n as usize) { panic("index out of the range of a queue"); }
    unsafe { return &*d.p.offset(deque_at(d, i)); }
}
/// The value of rank `i` from the front, to be changed in place.
/// - `i`: Its rank, from 0.
fn get_mut<T>(d: &mut Deque<T>, i: isize) -> &mut T {
    if (i as usize) >= (d.n as usize) { panic("index out of the range of a queue"); }
    unsafe { return &mut *d.p.offset(deque_at(d, i)); }
}
/// Every value destroyed; the block is kept.
fn clear<T>([[replaces]] d: &mut Deque<T>) {
    while d.n > 0 {
        d.n -= 1;
        unsafe { let gone = d.p.offset(deque_at(d, d.n)).read(); }
    }
    d.head = 0;
}

/// A queue by priority (D105): `pop` gives the smallest value, in a time
/// that grows as the logarithm of how many there are. For the largest
/// first, a type whose `<` is the other way.
pub struct Heap<T> where T: Ordered { l: List<T> }
impl<T> Heap<T> where T: Ordered {
    /// An empty queue.
    fn new() -> Heap<T> { return Heap { l: List::<T>::new() }; }
}
/// The number of values.
fn len<T>(h: &Heap<T>) -> isize where T: Ordered { return len(&h.l); }
/// Whether it has no value.
fn is_empty<T>(h: &Heap<T>) -> bool where T: Ordered { return len(&h.l) == 0; }
/// Adds a value.
/// - `x`: The value.
fn push<T>([[replaces]] h: &mut Heap<T>, x: T) where T: Ordered {
    push(&mut h.l, x);
    let v = view_mut(&mut h.l);
    let mut i = v.len() - 1;
    while i > 0 {
        let up = (i - 1) / 2;
        if !(x < v[up]) { break; }
        v[i] = v[up];
        i = up;
    }
    v[i] = x;
}
/// The smallest value, which stays; `None` when there is none.
fn peek<T>(h: &Heap<T>) -> Option<T> where T: Ordered {
    if len(&h.l) == 0 { return Option::None; }
    return Option::Some(*get(&h.l, 0));
}
/// The smallest value taken out; `None` when there is none.
fn pop<T>([[replaces]] h: &mut Heap<T>) -> Option<T> where T: Ordered {
    match pop(&mut h.l) {
        Option::None => { return Option::None; }
        Option::Some(x) => {
            let v = view_mut(&mut h.l);
            let n = v.len();
            if n == 0 { return Option::Some(x); }
            let top = v[0];
            let mut i = 0;
            while 2 * i + 1 < n {
                let mut c = 2 * i + 1;
                if c + 1 < n && v[c + 1] < v[c] { c += 1; }
                if !(v[c] < x) { break; }
                v[i] = v[c];
                i = c;
            }
            v[i] = x;
            return Option::Some(top);
        }
    }
}

/// Whole numbers from 0 to a limit, one bit each (D105): the set of the
/// marked ones, the sieve, the visited nodes of a graph.
pub struct BitSet { words: List<u64>, n: isize }
impl BitSet {
    /// None of the numbers below `n` is in it.
    /// - `n`: How many numbers it can hold: 0 to `n - 1`.
    fn new(n: isize) -> BitSet {
        if n < 0 { panic("the size of a set of bits is negative"); }
        let mut words = List::<u64>::with_capacity((n + 63) / 64);
        for i in 0..(n + 63) / 64 { push(&mut words, 0u64); }
        return BitSet { words: words, n: n };
    }
}
/// How many numbers it can hold.
fn len(b: &BitSet) -> isize { return b.n; }
/// Whether `i` is in it; a panic when it is not below the limit.
/// - `i`: The number.
fn contains(b: &BitSet, i: isize) -> bool {
    if (i as usize) >= (b.n as usize) { panic("index out of the range of a set of bits"); }
    return (*get(&b.words, i / 64) >> (i % 64) as u64) & 1u64 != 0u64;
}
/// Puts `i` in it.
/// - `i`: The number.
fn insert(b: &mut BitSet, i: isize) {
    if (i as usize) >= (b.n as usize) { panic("index out of the range of a set of bits"); }
    *get_mut(&mut b.words, i / 64) |= 1u64 << (i % 64) as u64;
}
/// Takes `i` out of it.
/// - `i`: The number.
fn remove(b: &mut BitSet, i: isize) {
    if (i as usize) >= (b.n as usize) { panic("index out of the range of a set of bits"); }
    *get_mut(&mut b.words, i / 64) &= ~(1u64 << (i % 64) as u64);
}
/// How many numbers are in it.
fn ones(b: &BitSet) -> isize {
    let mut total = 0;
    for w in view(&b.words) {
        let mut x = w;
        while x != 0u64 { x &= x - 1u64; total += 1; }
    }
    return total;
}
/// Takes every number out.
fn clear(b: &mut BitSet) {
    for i in 0..len(&b.words) { *get_mut(&mut b.words, i) = 0u64; }
}
)sverd"
