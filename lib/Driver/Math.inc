// The functions on floating-point numbers (plan §11, D98), in the prelude:
// a name, and who computes it. `llvm` is an intrinsic of LLVM, which the
// optimizer knows; `libm` the function of the C library, whose name ends with
// `f` for an `f32`. Those declared `const` are rounded exactly by IEEE 754,
// so they are also computed at compile time (lib/HIR/ConstEval.cpp).
// `abs`, `min` and `max` are of the compiler: they take integers, and a
// `reduce` is told by them.
R"sverd(
extern "llvm" {
    /// The square root.
    /// - `x`: A number; NaN when it is negative.
    const fn sqrt<T>(x: T) -> T where T: Float;
    /// `e` to the power `x`.
    /// - `x`: The exponent.
    fn exp<T>(x: T) -> T where T: Float;
    /// 2 to the power `x`.
    /// - `x`: The exponent.
    fn exp2<T>(x: T) -> T where T: Float;
    /// The natural logarithm.
    /// - `x`: A number; NaN when it is negative.
    fn log<T>(x: T) -> T where T: Float;
    /// The logarithm to the base 2.
    /// - `x`: A number; NaN when it is negative.
    fn log2<T>(x: T) -> T where T: Float;
    /// The logarithm to the base 10.
    /// - `x`: A number; NaN when it is negative.
    fn log10<T>(x: T) -> T where T: Float;
    /// The sine; `x` in radians.
    /// - `x`: An angle in radians.
    fn sin<T>(x: T) -> T where T: Float;
    /// The cosine; `x` in radians.
    /// - `x`: An angle in radians.
    fn cos<T>(x: T) -> T where T: Float;
    /// The tangent; `x` in radians.
    /// - `x`: An angle in radians.
    fn tan<T>(x: T) -> T where T: Float;
    /// The angle, in radians, whose sine is `x`.
    /// - `x`: From -1 to 1, else the result is NaN.
    fn asin<T>(x: T) -> T where T: Float;
    /// The angle, in radians, whose cosine is `x`.
    /// - `x`: From -1 to 1, else the result is NaN.
    fn acos<T>(x: T) -> T where T: Float;
    /// The angle, in radians, whose tangent is `x`.
    /// - `x`: A number.
    fn atan<T>(x: T) -> T where T: Float;
    /// The angle of the point `(x, y)`, from -pi to pi, as in C and Fortran.
    /// - `y`: The ordinate, which comes first.
    /// - `x`: The abscissa.
    fn atan2<T>(y: T, x: T) -> T where T: Float;
    /// The hyperbolic sine.
    /// - `x`: A number.
    fn sinh<T>(x: T) -> T where T: Float;
    /// The hyperbolic cosine.
    /// - `x`: A number.
    fn cosh<T>(x: T) -> T where T: Float;
    /// The hyperbolic tangent.
    /// - `x`: A number.
    fn tanh<T>(x: T) -> T where T: Float;
    /// `x` to the power `y`.
    /// - `x`: The base.
    /// - `y`: The exponent.
    fn pow<T>(x: T, y: T) -> T where T: Float;
    /// The greatest whole number not above `x`.
    /// - `x`: A number.
    const fn floor<T>(x: T) -> T where T: Float;
    /// The least whole number not below `x`.
    /// - `x`: A number.
    const fn ceil<T>(x: T) -> T where T: Float;
    /// The nearest whole number; a half goes away from zero.
    /// - `x`: A number.
    const fn round<T>(x: T) -> T where T: Float;
    /// The whole part: `x` without its decimals.
    /// - `x`: A number.
    const fn trunc<T>(x: T) -> T where T: Float;
    /// The magnitude of `x` with the sign of `y`.
    /// - `x`: The magnitude.
    /// - `y`: The sign.
    const fn copysign<T>(x: T, y: T) -> T where T: Float;
    /// `x * y + z`, rounded once.
    /// - `x`: A factor.
    /// - `y`: The other.
    /// - `z`: What is added to the product.
    const fn fma<T>(x: T, y: T, z: T) -> T where T: Float;
}
extern "libm" {
    /// `sqrt(x * x + y * y)`, without overflow on the way.
    /// - `x`: One side.
    /// - `y`: The other.
    fn hypot<T>(x: T, y: T) -> T where T: Float;
    /// The cube root.
    /// - `x`: A number.
    fn cbrt<T>(x: T) -> T where T: Float;
    /// `exp(x) - 1`, exact for a small `x` too.
    /// - `x`: The exponent.
    fn expm1<T>(x: T) -> T where T: Float;
    /// `log(1 + x)`, exact for a small `x` too.
    /// - `x`: A number; NaN when it is below -1.
    fn log1p<T>(x: T) -> T where T: Float;
    /// The error function.
    /// - `x`: A number.
    fn erf<T>(x: T) -> T where T: Float;
    /// `1 - erf(x)`, exact for a large `x` too.
    /// - `x`: A number.
    fn erfc<T>(x: T) -> T where T: Float;
}
)sverd"
