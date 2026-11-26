// Minimal Java runtime for the translated game (see tools/j2cpp).
// Reference counted objects/arrays, Java integer semantics, and the few java.* classes the game uses.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <initializer_list>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace j2me {

// Method-entry trace for j2pk bisect: J2Cpp puts J2ME_CALL("Class.name(desc)ret") at the top of every
// translated method; the checker's --calls TICK FILE opens g_callTrace for one tick.
extern std::FILE* g_callTrace;
#define J2ME_CALL(sig) do { if (::j2me::g_callTrace) { std::fputs(sig "\n", ::j2me::g_callTrace); } } while (0)

typedef std::int32_t jint;
typedef std::int64_t jlong;
typedef std::int16_t jshort;
typedef std::int8_t jbyte;
typedef char16_t jchar;
typedef bool jboolean;
typedef float jfloat;
typedef double jdouble;

// Java float/double (CLDC 1.1). The constants J2Cpp emits for NaN and the infinities, and the
// float-to-integral conversions: saturating, NaN to 0 (f2i, f2l, d2i, d2l).
inline jfloat jfloat_nan() { return std::numeric_limits<jfloat>::quiet_NaN(); }
inline jfloat jfloat_inf() { return std::numeric_limits<jfloat>::infinity(); }
inline jdouble jdouble_nan() { return std::numeric_limits<jdouble>::quiet_NaN(); }
inline jdouble jdouble_inf() { return std::numeric_limits<jdouble>::infinity(); }
inline jint jf2i(jdouble v) {
    if (v != v) return 0;
    if (v >= 2147483647.0) return 2147483647;
    if (v <= -2147483648.0) return -2147483647 - 1;
    return static_cast<jint>(v);
}
inline jlong jf2l(jdouble v) {
    if (v != v) return 0;
    if (v >= 9223372036854775807.0) return INT64_C(9223372036854775807);
    if (v <= -9223372036854775808.0) return -INT64_C(9223372036854775807) - 1;
    return static_cast<jlong>(v);
}

struct String;
struct StringBuffer;
struct Class;
template<class T> struct Ref;

// Diagnostic hook: called with the exception kind just before a runtime-raised Java exception is thrown.
extern void (*g_throwHook)(const char* kind);
[[noreturn]] void throwNullPointer();
[[noreturn]] void throwIndex(jint index, jint length);
[[noreturn]] void throwArithmetic();
[[noreturn]] void throwNegativeSize();
[[noreturn]] void throwClassCast();

struct Object {
    int rc = 1; // creation hold, adopted by jnew
    Object() = default;
    Object(const Object&) = delete;
    Object& operator=(const Object&) = delete;
    virtual ~Object() = default;
    virtual jint hashCode();
    virtual jboolean equals(const Ref<Object>& other);
    virtual Ref<String> toString();
    Ref<Class> getClass();
    // Monitors: the scheduler runs one Java thread at a time, so nothing ever waits to be notified.
    // A thread that would block in wait() is not run as a thread (port.json oracle.threads "hook":
    // the glue services it at tick ends); reaching wait() means that setup is missing.
    void notify() {}
    void notifyAll() {}
    [[noreturn]] void wait() {
        std::fprintf(stderr, "Object.wait() in a scheduled thread: use port.json oracle.threads \"hook\"\n");
        std::abort();
    }
};

template<class T> struct Ref {
    Object* p;
    constexpr Ref() : p(nullptr) {}
    constexpr Ref(std::nullptr_t) : p(nullptr) {}
    Ref(T* raw) : p(raw) { if (p) ++p->rc; }
    Ref(const Ref& o) : p(o.p) { if (p) ++p->rc; }
    Ref(Ref&& o) noexcept : p(o.p) { o.p = nullptr; }
    template<class U, class = std::enable_if_t<std::is_convertible<U*, T*>::value>>
    Ref(const Ref<U>& o) : p(o.p) { if (p) ++p->rc; }
    ~Ref() { release(); }
    Ref& operator=(const Ref& o) {
        if (o.p) ++o.p->rc;
        Object* old = p;
        p = o.p;
        if (old && --old->rc == 0) delete old;
        return *this;
    }
    Ref& operator=(Ref&& o) noexcept {
        if (this != &o) {
            Object* old = p;
            p = o.p;
            o.p = nullptr;
            if (old && --old->rc == 0) delete old;
        }
        return *this;
    }
    Ref& operator=(std::nullptr_t) { release(); p = nullptr; return *this; }
    void release() { if (p && --p->rc == 0) delete p; }
    T* get() const { return static_cast<T*>(p); }
    T* operator->() const { if (!p) throwNullPointer(); return static_cast<T*>(p); }
    T& operator*() const { if (!p) throwNullPointer(); return *static_cast<T*>(p); }
    explicit operator bool() const { return p != nullptr; }
    static Ref adopt(T* raw) { Ref r; r.p = raw; return r; }
};

template<class A, class B> inline bool operator==(const Ref<A>& a, const Ref<B>& b) { return a.p == b.p; }
template<class A, class B> inline bool operator!=(const Ref<A>& a, const Ref<B>& b) { return a.p != b.p; }
template<class A> inline bool operator==(const Ref<A>& a, std::nullptr_t) { return a.p == nullptr; }
template<class A> inline bool operator!=(const Ref<A>& a, std::nullptr_t) { return a.p != nullptr; }
template<class A> inline bool operator==(std::nullptr_t, const Ref<A>& a) { return a.p == nullptr; }
template<class A> inline bool operator!=(std::nullptr_t, const Ref<A>& a) { return a.p != nullptr; }
template<class A> inline bool operator==(const Ref<A>& a, const Object* b) { return a.p == b; }
template<class A> inline bool operator!=(const Ref<A>& a, const Object* b) { return a.p != b; }
template<class A> inline bool operator==(const Object* b, const Ref<A>& a) { return a.p == b; }
template<class A> inline bool operator!=(const Object* b, const Ref<A>& a) { return a.p != b; }

template<class T, class... Args> inline Ref<T> jnew(Args&&... args) {
    return Ref<T>::adopt(new T(std::forward<Args>(args)...));
}

// ---------------------------------------------------------------- arrays

template<class T> struct JArray : Object {
    jint len;
    T* data;
    explicit JArray(jint n) : len(n), data(new T[static_cast<std::size_t>(n)]()) {}
    ~JArray() override { delete[] data; }
};

// Java arrays of references are covariant (a String[] is an Object[]). Every Ref holds an Object*,
// so JArray<Ref<V>> and JArray<Ref<U>> have the same layout and the wider view shares the array.
template<class A, class B> struct CovariantRefs : std::false_type {};
template<class U, class V> struct CovariantRefs<Ref<U>, Ref<V>>
    : std::bool_constant<!std::is_same<U, V>::value && std::is_convertible<V*, U*>::value> {};

template<class T> struct Arr {
    typedef T elem_type;
    JArray<T>* p;
    constexpr Arr() : p(nullptr) {}
    constexpr Arr(std::nullptr_t) : p(nullptr) {}
    Arr(const Arr& o) : p(o.p) { if (p) ++p->rc; }
    template<class E, class = std::enable_if_t<CovariantRefs<T, E>::value>>
    Arr(const Arr<E>& o) : p(reinterpret_cast<JArray<T>*>(o.p)) { if (p) ++p->rc; }
    Arr(Arr&& o) noexcept : p(o.p) { o.p = nullptr; }
    ~Arr() { release(); }
    Arr& operator=(const Arr& o) {
        if (o.p) ++o.p->rc;
        JArray<T>* old = p;
        p = o.p;
        if (old && --old->rc == 0) delete old;
        return *this;
    }
    Arr& operator=(Arr&& o) noexcept {
        if (this != &o) {
            JArray<T>* old = p;
            p = o.p;
            o.p = nullptr;
            if (old && --old->rc == 0) delete old;
        }
        return *this;
    }
    Arr& operator=(std::nullptr_t) { release(); p = nullptr; return *this; }
    void release() { if (p && --p->rc == 0) delete p; }
    static Arr make(jint n) {
        if (n < 0) throwNegativeSize();
        Arr a;
        a.p = new JArray<T>(n);
        return a;
    }
    static Arr of(std::initializer_list<T> items) {
        Arr a = make(static_cast<jint>(items.size()));
        jint i = 0;
        for (const T& item : items) a.p->data[i++] = item;
        return a;
    }
    T& operator[](jint i) const {
        if (!p) throwNullPointer();
        if (static_cast<std::uint32_t>(i) >= static_cast<std::uint32_t>(p->len)) throwIndex(i, p->len);
        return p->data[i];
    }
    jint length() const { if (!p) throwNullPointer(); return p->len; }
    T* raw() const { return p ? p->data : nullptr; }
    explicit operator bool() const { return p != nullptr; }
    operator Ref<Object>() const { return Ref<Object>(static_cast<Object*>(p)); }
};

template<class T> inline bool operator==(const Arr<T>& a, const Arr<T>& b) { return a.p == b.p; }
template<class T> inline bool operator!=(const Arr<T>& a, const Arr<T>& b) { return a.p != b.p; }
template<class T> inline bool operator==(const Arr<T>& a, std::nullptr_t) { return a.p == nullptr; }
template<class T> inline bool operator!=(const Arr<T>& a, std::nullptr_t) { return a.p != nullptr; }
template<class T> inline bool operator==(std::nullptr_t, const Arr<T>& a) { return a.p == nullptr; }
template<class T> inline bool operator!=(std::nullptr_t, const Arr<T>& a) { return a.p != nullptr; }

template<class A> inline A jnewarray(jint n) { return A::make(n); }
template<class A, class... Rest> inline A jnewarray(jint n, jint next, Rest... rest) {
    A a = A::make(n);
    for (jint i = 0; i < n; ++i) a.p->data[i] = jnewarray<typename A::elem_type>(next, rest...);
    return a;
}

// reference casts
template<class T> struct CastTo;
template<class T> struct CastTo<Ref<T>> {
    template<class U> static Ref<T> from(const Ref<U>& v) {
        if (!v.p) return nullptr;
        T* t = dynamic_cast<T*>(v.p);
        if (!t) throwClassCast();
        return Ref<T>(t);
    }
    static Ref<T> from(std::nullptr_t) { return nullptr; }
    // `(Sub)this` in a base class's method: J2Cpp passes the raw this pointer
    template<class U> static Ref<T> from(U* v) {
        if (!v) return nullptr;
        T* t = dynamic_cast<T*>(v);
        if (!t) throwClassCast();
        return Ref<T>(t);
    }
};
template<class T> struct CastTo<Arr<T>> {
    template<class U> static Arr<T> from(const Ref<U>& v) {
        if (!v.p) return nullptr;
        JArray<T>* t = dynamic_cast<JArray<T>*>(v.p);
        if (!t) throwClassCast();
        Arr<T> a;
        a.p = t;
        ++t->rc;
        return a;
    }
    static Arr<T> from(const Arr<T>& v) { return v; }
    static Arr<T> from(std::nullptr_t) { return nullptr; }
};
template<class To, class From> inline To jcast(const From& v) { return CastTo<To>::from(v); }
template<class T, class U> inline bool jinstanceof(const Ref<U>& v) { return v.p && dynamic_cast<T*>(v.p) != nullptr; }

// ---------------------------------------------------------------- integer semantics

// Java int/long arithmetic wraps; signed overflow is undefined in C++, so +, -, * and negation go
// through unsigned arithmetic (same machine instructions, defined result).
inline jint jadd32(jint a, jint b) { return static_cast<jint>(static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b)); }
inline jint jsub32(jint a, jint b) { return static_cast<jint>(static_cast<std::uint32_t>(a) - static_cast<std::uint32_t>(b)); }
inline jint jmul32(jint a, jint b) { return static_cast<jint>(static_cast<std::uint32_t>(a) * static_cast<std::uint32_t>(b)); }
inline jint jneg32(jint a) { return static_cast<jint>(0u - static_cast<std::uint32_t>(a)); }
inline jlong jadd64(jlong a, jlong b) { return static_cast<jlong>(static_cast<std::uint64_t>(a) + static_cast<std::uint64_t>(b)); }
inline jlong jsub64(jlong a, jlong b) { return static_cast<jlong>(static_cast<std::uint64_t>(a) - static_cast<std::uint64_t>(b)); }
inline jlong jmul64(jlong a, jlong b) { return static_cast<jlong>(static_cast<std::uint64_t>(a) * static_cast<std::uint64_t>(b)); }
inline jlong jneg64(jlong a) { return static_cast<jlong>(0ull - static_cast<std::uint64_t>(a)); }

inline jint jdiv32(jint a, jint b) {
    if (b == 0) throwArithmetic();
    if (b == -1) return static_cast<jint>(0u - static_cast<std::uint32_t>(a));
    return a / b;
}
inline jint jrem32(jint a, jint b) {
    if (b == 0) throwArithmetic();
    if (b == -1) return 0;
    return a % b;
}
inline jlong jdiv64(jlong a, jlong b) {
    if (b == 0) throwArithmetic();
    if (b == -1) return static_cast<jlong>(0ull - static_cast<std::uint64_t>(a));
    return a / b;
}
inline jlong jrem64(jlong a, jlong b) {
    if (b == 0) throwArithmetic();
    if (b == -1) return 0;
    return a % b;
}
inline jint jshl32(jint a, jint n) { return static_cast<jint>(static_cast<std::uint32_t>(a) << (n & 31)); }
inline jint jshr32(jint a, jint n) { return a >> (n & 31); }
inline jint jushr32(jint a, jint n) { return static_cast<jint>(static_cast<std::uint32_t>(a) >> (n & 31)); }
inline jlong jshl64(jlong a, jint n) { return static_cast<jlong>(static_cast<std::uint64_t>(a) << (n & 63)); }
inline jlong jshr64(jlong a, jint n) { return a >> (n & 63); }
inline jlong jushr64(jlong a, jint n) { return static_cast<jlong>(static_cast<std::uint64_t>(a) >> (n & 63)); }

// ---------------------------------------------------------------- java.lang

struct String : Object {
    std::u16string s;
    String() = default;
    explicit String(std::u16string v) : s(std::move(v)) {}
    // java.lang.String constructors the games use (bytes decode as UTF-8 when named, else ISO-8859-1)
    String(const Arr<jbyte>& bytes, jint offset, jint length, const Ref<String>& encoding);
    String(const Arr<jbyte>& bytes, jint offset, jint length);
    String(const Arr<jbyte>& bytes, const Ref<String>& encoding);
    explicit String(const Arr<jbyte>& bytes);
    String(const Arr<jchar>& chars, jint offset, jint length);
    explicit String(const Arr<jchar>& chars);
    explicit String(const Ref<String>& other);
    explicit String(const Ref<StringBuffer>& buffer);
    jint length() { return static_cast<jint>(s.size()); }
    jchar charAt(jint i);
    Ref<String> substring(jint begin);
    Ref<String> substring(jint begin, jint end);
    jint indexOf(const Ref<String>& needle);
    jint indexOf(const Ref<String>& needle, jint from);
    jint indexOf(jint ch);
    jint indexOf(jint ch, jint from);
    jint lastIndexOf(jint ch);
    jint lastIndexOf(jint ch, jint from);
    static Ref<String> valueOf(jint v);
    static Ref<String> valueOf(jlong v);
    static Ref<String> valueOf(jchar v);
    static Ref<String> valueOf(jboolean v);
    static Ref<String> valueOf(jfloat v);
    static Ref<String> valueOf(jdouble v);
    static Ref<String> valueOf(const Arr<jchar>& chars);
    template<class T> static Ref<String> valueOf(const Ref<T>& v);
    Ref<String> replace(jchar from, jchar to);
    Ref<String> trim();
    Ref<String> concat(const Ref<String>& other);
    Ref<String> toUpperCase();
    Ref<String> toLowerCase();
    jint compareTo(const Ref<String>& other);
    jboolean startsWith(const Ref<String>& prefix);
    jboolean endsWith(const Ref<String>& suffix);
    Arr<jbyte> getBytes();
    Arr<jbyte> getBytes(const Ref<String>& encoding); // UTF-8, else ISO-8859-1 like getBytes()
    Arr<jchar> toCharArray();
    void getChars(jint srcBegin, jint srcEnd, const Arr<jchar>& dst, jint dstBegin);
    jint hashCode() override;
    jboolean equals(const Ref<Object>& other) override;
    Ref<String> toString() override;
};

Ref<String> jstr(const char16_t* literal);
Ref<String> jlit(const char16_t* literal); // interned, like Java string literals (the game compares with ==)
Ref<String> jlit(const char16_t* literal, std::size_t length); // a literal holding \0
Ref<String> jstr(const std::u16string& value);
Ref<String> jstr(const std::string& ascii);
Ref<String> jstr(jint v);
Ref<String> jstr(jlong v);
Ref<String> jstr(jchar v);
Ref<String> jstr(jboolean v);
Ref<String> jstr(jfloat v);   // Java's Float.toString / Double.toString (shortest round-trip digits)
Ref<String> jstr(jdouble v);
Ref<String> jstr(std::nullptr_t);
template<class T> inline Ref<String> jstr(const Ref<T>& v);
Ref<String> jcat(const Ref<String>& a, const Ref<String>& b);
std::string jutf8(const Ref<String>& s);

template<class T> inline Ref<String> jstr(const Ref<T>& v) {
    if (!v.p) return jstr(u"null");
    return static_cast<Object*>(v.p)->toString();
}
template<class T> inline Ref<String> String::valueOf(const Ref<T>& v) { return jstr(v); }

struct StringBuffer : Object {
    std::u16string s;
    StringBuffer() = default;
    explicit StringBuffer(const Ref<String>& v);
    explicit StringBuffer(jint) {}
    Ref<StringBuffer> append(const Ref<String>& v);
    Ref<StringBuffer> append(jint v);
    Ref<StringBuffer> append(jlong v);
    Ref<StringBuffer> append(jchar v);
    Ref<StringBuffer> append(jboolean v);
    Ref<StringBuffer> append(jfloat v);
    Ref<StringBuffer> append(jdouble v);
    // append(Object) of an array: Java's "[L...;@hash" has no stable value; a fixed text
    template<class T> Ref<StringBuffer> append(const Arr<T>&) { return append(jstr(std::string("[array]"))); }
    Ref<StringBuffer> append(const Arr<jchar>& v);
    Ref<StringBuffer> append(const Arr<jchar>& v, jint offset, jint len);
    // append(Object): its toString(), "null" for null
    template<class T, std::enable_if_t<!std::is_same_v<T, String>, int> = 0>
    Ref<StringBuffer> append(const Ref<T>& v) { return append(jstr(v)); }
    Ref<StringBuffer> insert(jint at, const Ref<String>& v);
    Ref<StringBuffer> insert(jint at, jchar v);
    Ref<StringBuffer> insert(jint at, jint v);
    Ref<StringBuffer> deleteCharAt(jint at);
    Ref<StringBuffer> reverse();
    Ref<StringBuffer> delete_(jint from, jint to);
    void setLength(jint n);
    jint length() { return static_cast<jint>(s.size()); }
    jchar charAt(jint i);
    void setCharAt(jint i, jchar c);
    void getChars(jint srcBegin, jint srcEnd, const Arr<jchar>& dst, jint dstBegin);
    Ref<String> toString() override;
};

struct Throwable : Object {
    Ref<String> message;
    const char* kind = "java.lang.Throwable";
    Throwable() = default;
    explicit Throwable(const Ref<String>& m) : message(m) {}
    Ref<String> getMessage() { return message; }
    void printStackTrace();
    Ref<String> toString() override;
};
struct Exception : Throwable {
    Exception() { kind = "java.lang.Exception"; }
    explicit Exception(const Ref<String>& m) : Throwable(m) { kind = "java.lang.Exception"; }
};
struct RuntimeException : Exception {
    RuntimeException() { kind = "java.lang.RuntimeException"; }
    explicit RuntimeException(const Ref<String>& m) : Exception(m) { kind = "java.lang.RuntimeException"; }
};
struct IOException : Exception {
    IOException() { kind = "java.io.IOException"; }
    explicit IOException(const Ref<String>& m) : Exception(m) { kind = "java.io.IOException"; }
};
struct UnsupportedEncodingException : IOException {
    UnsupportedEncodingException() { kind = "java.io.UnsupportedEncodingException"; }
    explicit UnsupportedEncodingException(const Ref<String>& m) : IOException(m) { kind = "java.io.UnsupportedEncodingException"; }
};
struct EOFException : IOException {
    EOFException() { kind = "java.io.EOFException"; }
    explicit EOFException(const Ref<String>& m) : IOException(m) { kind = "java.io.EOFException"; }
};

struct IllegalArgumentException : RuntimeException {
    IllegalArgumentException() { kind = "java.lang.IllegalArgumentException"; }
    explicit IllegalArgumentException(const Ref<String>& m) : RuntimeException(m) { kind = "java.lang.IllegalArgumentException"; }
};
struct NumberFormatException : IllegalArgumentException {
    NumberFormatException() { kind = "java.lang.NumberFormatException"; }
    explicit NumberFormatException(const Ref<String>& m) : IllegalArgumentException(m) { kind = "java.lang.NumberFormatException"; }
};
struct IllegalStateException : RuntimeException {
    IllegalStateException() { kind = "java.lang.IllegalStateException"; }
    explicit IllegalStateException(const Ref<String>& m) : RuntimeException(m) { kind = "java.lang.IllegalStateException"; }
};
struct NullPointerException : RuntimeException {
    NullPointerException() { kind = "java.lang.NullPointerException"; }
    explicit NullPointerException(const Ref<String>& m) : RuntimeException(m) { kind = "java.lang.NullPointerException"; }
};
struct ArithmeticException : RuntimeException {
    ArithmeticException() { kind = "java.lang.ArithmeticException"; }
    explicit ArithmeticException(const Ref<String>& m) : RuntimeException(m) { kind = "java.lang.ArithmeticException"; }
};
struct IndexOutOfBoundsException : RuntimeException {
    IndexOutOfBoundsException() { kind = "java.lang.IndexOutOfBoundsException"; }
    explicit IndexOutOfBoundsException(const Ref<String>& m) : RuntimeException(m) { kind = "java.lang.IndexOutOfBoundsException"; }
};
struct ArrayIndexOutOfBoundsException : IndexOutOfBoundsException {
    ArrayIndexOutOfBoundsException() { kind = "java.lang.ArrayIndexOutOfBoundsException"; }
    explicit ArrayIndexOutOfBoundsException(const Ref<String>& m) : IndexOutOfBoundsException(m) { kind = "java.lang.ArrayIndexOutOfBoundsException"; }
};
struct ClassCastException : RuntimeException {
    ClassCastException() { kind = "java.lang.ClassCastException"; }
    explicit ClassCastException(const Ref<String>& m) : RuntimeException(m) { kind = "java.lang.ClassCastException"; }
};
struct Error : Throwable {
    Error() { kind = "java.lang.Error"; }
    explicit Error(const Ref<String>& m) : Throwable(m) { kind = "java.lang.Error"; }
};
struct OutOfMemoryError : Error {
    OutOfMemoryError() { kind = "java.lang.OutOfMemoryError"; }
    explicit OutOfMemoryError(const Ref<String>& m) : Error(m) { kind = "java.lang.OutOfMemoryError"; }
};
struct NoClassDefFoundError : Error {
    NoClassDefFoundError() { kind = "java.lang.NoClassDefFoundError"; }
    explicit NoClassDefFoundError(const Ref<String>& m) : Error(m) { kind = "java.lang.NoClassDefFoundError"; }
};
struct ClassNotFoundException : Exception {
    ClassNotFoundException() { kind = "java.lang.ClassNotFoundException"; }
    explicit ClassNotFoundException(const Ref<String>& m) : Exception(m) { kind = "java.lang.ClassNotFoundException"; }
};
struct InterruptedException : Exception {
    InterruptedException() { kind = "java.lang.InterruptedException"; }
    explicit InterruptedException(const Ref<String>& m) : Exception(m) { kind = "java.lang.InterruptedException"; }
};

struct JavaThrow {
    Ref<Throwable> ex;
    template<class T> explicit JavaThrow(const Ref<T>& e) : ex(e) {}
};
template<class T> inline Ref<T> jcaught(JavaThrow& t) { return Ref<T>(static_cast<T*>(t.ex.get())); }
// Whether `catch (T e)` takes this exception, for a try with several catch clauses (J2Cpp tests each
// but the last, which takes the rest as a single catch clause always has). The runtime raises its own
// exceptions as RuntimeException with the Java class name in `kind`, so that name is compared too.
template<class T> inline bool jcatches(JavaThrow& t) {
    Throwable* e = t.ex.get();
    if (e == nullptr) return false;
    if (dynamic_cast<T*>(e) != nullptr) return true;
    static const std::string name = T().kind;
    return name == e->kind;
}
[[noreturn]] void throwJava(const char* kind, const std::string& message);

// A Java finally block (J2Cpp: `auto _finN = jfinally([&] { ... });` before the try): runs when the
// scope ends, by return, break, the end of the catch, or an exception passing through, after a
// returned value is evaluated, as Java does. J2Cpp refuses finalizers with return, break or continue.
// An exception out of the finalizer replaces the pending one in Java; C++ cannot, so that aborts.
template<class F> struct Finally {
    F f;
    int pending = std::uncaught_exceptions();
    explicit Finally(F fn) : f(std::move(fn)) {}
    Finally(const Finally&) = delete;
    Finally& operator=(const Finally&) = delete;
    ~Finally() noexcept(false) {
        if (std::uncaught_exceptions() == pending) { f(); return; }
        try { f(); } catch (...) {
            std::fprintf(stderr, "an exception left a finally block while another was pending\n");
            std::abort();
        }
    }
};
template<class F> inline Finally<F> jfinally(F f) { return Finally<F>(std::move(f)); }

struct Integer : Object {
    jint value;
    explicit Integer(jint v) : value(v) {}
    jint intValue() { return value; }
    jbyte byteValue() { return static_cast<jbyte>(value); }
    jshort shortValue() { return static_cast<jshort>(value); }
    jlong longValue() { return value; }
    jint hashCode() override { return value; }
    jboolean equals(const Ref<Object>& other) override;
    Ref<String> toString() override { return jstr(value); }
    static jint parseInt(const Ref<String>& s);
    static Ref<String> toString(jint v) { return jstr(v); }
    static Ref<String> toHexString(jint v) {
        char buf[9];
        std::snprintf(buf, sizeof buf, "%x", static_cast<unsigned>(v));
        return jstr(std::string(buf));
    }
};

struct Long : Object {
    jlong value;
    explicit Long(jlong v) : value(v) {}
    jlong longValue() { return value; }
    jint hashCode() override { return static_cast<jint>(value ^ static_cast<jlong>(static_cast<std::uint64_t>(value) >> 32)); }
    Ref<String> toString() override { return jstr(value); }
    static jlong parseLong(const Ref<String>& s);
    static Ref<String> toString(jlong v) { return jstr(v); }
};

struct Boolean : Object {
    jboolean value;
    explicit Boolean(jboolean v) : value(v) {}
    jboolean booleanValue() { return value; }
    jint hashCode() override { return value ? 1231 : 1237; }
    jboolean equals(const Ref<Object>& other) override {
        Boolean* o = dynamic_cast<Boolean*>(other.p);
        return o != nullptr && o->value == value;
    }
    Ref<String> toString() override { return jstr(value); }
};

struct Float : Object {
    static constexpr jfloat MAX_VALUE = 3.4028235e38f, MIN_VALUE = 1.4e-45f;
    static jint floatToIntBits(jfloat v) {
        if (v != v) return 0x7fc00000;
        jint b;
        std::memcpy(&b, &v, 4);
        return b;
    }
    static jint floatToRawIntBits(jfloat v) { jint b; std::memcpy(&b, &v, 4); return b; }
    static jfloat intBitsToFloat(jint b) { jfloat v; std::memcpy(&v, &b, 4); return v; }
    static jboolean isNaN(jfloat v) { return v != v; }
    static jboolean isInfinite(jfloat v) { return v == jfloat_inf() || v == -jfloat_inf(); }
    static Ref<String> toString(jfloat v) { return jstr(v); }
    static jfloat parseFloat(const Ref<String>& s);
};
struct Double : Object {
    static constexpr jdouble MAX_VALUE = 1.7976931348623157e308, MIN_VALUE = 4.9e-324;
    static jlong doubleToLongBits(jdouble v) {
        if (v != v) return INT64_C(0x7ff8000000000000);
        jlong b;
        std::memcpy(&b, &v, 8);
        return b;
    }
    static jlong doubleToRawLongBits(jdouble v) { jlong b; std::memcpy(&b, &v, 8); return b; }
    static jdouble longBitsToDouble(jlong b) { jdouble v; std::memcpy(&v, &b, 8); return v; }
    static jboolean isNaN(jdouble v) { return v != v; }
    static jboolean isInfinite(jdouble v) { return v == jdouble_inf() || v == -jdouble_inf(); }
    static Ref<String> toString(jdouble v) { return jstr(v); }
    static jdouble parseDouble(const Ref<String>& s);
};

struct Math {
    static jint abs(jint v) { return v < 0 ? static_cast<jint>(0u - static_cast<std::uint32_t>(v)) : v; }
    // CLDC 1.1 floating point (Java's min/max: NaN wins, -0.0 is less than 0.0)
    static jfloat abs(jfloat v) { return v <= 0.0f ? 0.0f - v : v; }
    static jdouble abs(jdouble v) { return v <= 0.0 ? 0.0 - v : v; }
    static jfloat min(jfloat a, jfloat b) { return fmin(a, b); }
    static jfloat max(jfloat a, jfloat b) { return fmax(a, b); }
    static jdouble min(jdouble a, jdouble b) { return fmin(a, b); }
    static jdouble max(jdouble a, jdouble b) { return fmax(a, b); }
    static jdouble floor(jdouble v) { return std::floor(v); }
    static jdouble ceil(jdouble v) { return std::ceil(v); }
    static jdouble sin(jdouble v) { return std::sin(v); }
    static jdouble cos(jdouble v) { return std::cos(v); }
    static jdouble tan(jdouble v) { return std::tan(v); }
    static jdouble toRadians(jdouble v) { return v / 180.0 * 3.141592653589793; }
    static jdouble toDegrees(jdouble v) { return v * 180.0 / 3.141592653589793; }
    template<class T> static T fmin(T a, T b) {
        if (a != a) return a;
        if (a == 0 && b == 0) return std::signbit(a) ? a : b;
        return a <= b ? a : b;
    }
    template<class T> static T fmax(T a, T b) {
        if (a != a) return a;
        if (a == 0 && b == 0) return std::signbit(a) ? b : a;
        return a >= b ? a : b;
    }
    static jlong abs(jlong v) { return v < 0 ? static_cast<jlong>(0ull - static_cast<std::uint64_t>(v)) : v; }
    static jint min(jint a, jint b) { return a < b ? a : b; }
    static jlong min(jlong a, jlong b) { return a < b ? a : b; }
    static jint max(jint a, jint b) { return a > b ? a : b; }
    static jlong max(jlong a, jlong b) { return a > b ? a : b; }
    // CLDC 1.1. The game only truncates it to int; a negative argument (NaN in Java, which (int)
    // turns into 0) returns 0.
    static double sqrt(double v) { return std::sqrt(v); }  // NaN below 0, as Java (jf2i makes (int) of it 0)
};

struct PrintStream : Object {
    void println(const Ref<String>& s);
    void println(jint v) { println(jstr(v)); }
    void println(jlong v) { println(jstr(v)); }
    void println(jchar v) { println(jstr(v)); }
    void println(jboolean v) { println(jstr(v)); }
    void println() { println(jstr(u"")); }
    void print(const Ref<String>& s);
    void print(jint v) { print(jstr(v)); }
    template<class T> void println(const Ref<T>& v) { println(jstr(v)); }
};

struct System {
    static Ref<PrintStream> out;
    // The game's clock. The glue drives it per simulation tick (see engine_glue.cpp) so timers in the
    // game follow the simulation, not the wall clock; until then it is the real time.
    static inline jlong virtualTime = -1;
    static jlong currentTimeMillis();
    static Ref<String> getProperty(const Ref<String>& key);
    static void gc() {}
    // MIDP: a MIDlet may not exit the VM (System.exit throws SecurityException)
    static void exit(jint) { throwJava("java.lang.SecurityException", "System.exit"); }
    template<class A, class B> static void arraycopy(const A& src, jint srcPos, const B& dst, jint dstPos, jint n) {
        if (!src.p || !dst.p) throwNullPointer();
        using S = typename A::elem_type;
        using D = typename B::elem_type;
        if constexpr (!std::is_same<S, D>::value && (std::is_arithmetic<S>::value || std::is_arithmetic<D>::value)) {
            // different primitive types, or primitives and references: java.lang.ArrayStoreException
            throwJava("java.lang.ArrayStoreException", "arraycopy: type mismatch");
        } else {
            if (n < 0 || srcPos < 0 || dstPos < 0 || srcPos > src.p->len - n || dstPos > dst.p->len - n) throwIndex(n, src.p->len);
            auto* s = src.p->data;
            auto* d = dst.p->data;
            if constexpr (std::is_same<S, D>::value) {
                if (static_cast<const void*>(s) == static_cast<const void*>(d) && srcPos < dstPos) {
                    for (jint i = n - 1; i >= 0; --i) d[dstPos + i] = s[srcPos + i];
                } else {
                    for (jint i = 0; i < n; ++i) d[dstPos + i] = s[srcPos + i];
                }
            } else {
                // reference arrays of different static types: each element is checked like a store
                for (jint i = 0; i < n; ++i) d[dstPos + i] = jcast<D>(Ref<Object>(s[srcPos + i]));
            }
        }
    }
    // Arrays passed as Object (a helper taking `Object src, Object dst`): the copy for the source's
    // runtime element type; a destination of another type is java.lang.ArrayStoreException.
    static void arraycopy(const Ref<Object>& src, jint srcPos, const Ref<Object>& dst, jint dstPos, jint n) {
        if (!src.p || !dst.p) throwNullPointer();
        if (copyAs<jbyte>(src, srcPos, dst, dstPos, n) || copyAs<jshort>(src, srcPos, dst, dstPos, n) ||
            copyAs<jint>(src, srcPos, dst, dstPos, n) || copyAs<jchar>(src, srcPos, dst, dstPos, n) ||
            copyAs<jlong>(src, srcPos, dst, dstPos, n) || copyAs<jboolean>(src, srcPos, dst, dstPos, n) ||
            copyAs<Ref<Object>>(src, srcPos, dst, dstPos, n))
            return;
        throwJava("java.lang.ArrayStoreException", "arraycopy: not an array of a supported type");
    }

private:
    template<class T> static bool copyAs(const Ref<Object>& src, jint srcPos, const Ref<Object>& dst, jint dstPos, jint n) {
        if (!dynamic_cast<JArray<T>*>(src.p)) return false;
        if (!dynamic_cast<JArray<T>*>(dst.p)) throwJava("java.lang.ArrayStoreException", "arraycopy: type mismatch");
        arraycopy(jcast<Arr<T>>(src), srcPos, jcast<Arr<T>>(dst), dstPos, n);
        return true;
    }
};

struct Runtime : Object {
    static Ref<Runtime> getRuntime();
    jlong freeMemory() { return 64 * 1024 * 1024; }
    jlong totalMemory() { return 128 * 1024 * 1024; }
    void gc() {}
};

// java.lang.Thread. The game's own thread runs cooperatively (a fiber driven by the glue, see
// engine_glue.cpp): yield/sleep are the points where it advances the game clock and may hand control
// back to the host. Threads the game starts are reported to the glue through startHook.
struct Thread : Object {
    Ref<Object> target;
    Thread() = default;
    explicit Thread(const Ref<Object>& runnable) : target(runnable) {}
    void start() { if (startHook) startHook(target); }
    void setPriority(jint) {}
    jboolean isAlive() { return true; }
    void join() {}
    static void sleep(jlong ms) { if (sleepHook) sleepHook(ms); }
    static void yield() { if (yieldHook) yieldHook(); }
    static Ref<Thread> currentThread() { return jnew<Thread>(); }
    static jint activeCount() { return 1; } // as the oracle's OracleThread.activeCount
    static inline void (*startHook)(const Ref<Object>& runnable) = nullptr;
    static inline void (*sleepHook)(jlong ms) = nullptr;
    static inline void (*yieldHook)() = nullptr;
};

// java.util.TimerTask and java.util.Timer. A Timer's thread is an ordinary started thread (Thread's
// startHook; the scheduler's first thread is the game fiber): it sleeps the delay, then runs the task
// and sleeps until the next period, on the game clock. kit/oracle/adapter/oracle/OracleTimer.java
// runs the original class files the same way.
struct TimerTask : Object {
    bool cancelled = false;
    jlong scheduled = 0;
    virtual void run() = 0;
    jboolean cancel() { bool was = !cancelled; cancelled = true; return was; }
    jlong scheduledExecutionTime() { return scheduled; }
};
struct Timer : Object {
    bool cancelled = false;
    void schedule(const Ref<TimerTask>& task, jlong delay) { start(task, delay, 0, false); }
    void schedule(const Ref<TimerTask>& task, jlong delay, jlong period) { start(task, delay, period, false); }
    void scheduleAtFixedRate(const Ref<TimerTask>& task, jlong delay, jlong period) { start(task, delay, period, true); }
    void cancel() { cancelled = true; }
    void start(const Ref<TimerTask>& task, jlong delay, jlong period, bool fixedRate);
};
struct TimerThread : Object {
    Ref<Timer> timer;  // the thread keeps its Timer (cancel()); the Timer does not keep its threads
    Ref<TimerTask> task;
    jlong delay, period;
    bool fixedRate;
    TimerThread(const Ref<Timer>& tm, const Ref<TimerTask>& t, jlong d, jlong p, bool rate)
        : timer(tm), task(t), delay(d), period(p), fixedRate(rate) {}
    void run();
};

// ---------------------------------------------------------------- java.util

struct Random : Object {
    std::uint64_t seed = 0;
    Random();
    explicit Random(jlong s) { setSeed(s); }
    void setSeed(jlong s) { seed = (static_cast<std::uint64_t>(s) ^ 0x5DEECE66DULL) & ((1ULL << 48) - 1); }
    jint next(jint bits) {
        seed = (seed * 0x5DEECE66DULL + 0xBULL) & ((1ULL << 48) - 1);
        return static_cast<jint>(static_cast<std::int64_t>(seed) >> (48 - bits));
    }
    jint nextInt() { return next(32); }
    jint nextInt(jint bound);
    jlong nextLong() { jlong hi = next(32); return static_cast<jlong>(static_cast<std::uint64_t>(hi) << 32) + next(32); }
};

struct Hashtable : Object {
    std::vector<std::pair<Ref<Object>, Ref<Object>>> entries;
    Ref<Object> put(const Ref<Object>& key, const Ref<Object>& value);
    Ref<Object> get(const Ref<Object>& key);
    Ref<Object> remove(const Ref<Object>& key);
    jboolean containsKey(const Ref<Object>& key);
    void clear() { entries.clear(); }
    jint size() { return static_cast<jint>(entries.size()); }
    jboolean isEmpty() { return entries.empty(); }
};

struct Vector : Object {
    std::vector<Ref<Object>> items;
    Vector() = default;
    explicit Vector(jint) {}
    Vector(jint, jint) {}
    jint size() { return static_cast<jint>(items.size()); }
    jboolean isEmpty() { return items.empty(); }
    Ref<Object> elementAt(jint i);
    Ref<Object> firstElement() { return elementAt(0); }
    Ref<Object> lastElement() { return elementAt(size() - 1); }
    void addElement(const Ref<Object>& o) { items.push_back(o); }
    void insertElementAt(const Ref<Object>& o, jint i);
    void setElementAt(const Ref<Object>& o, jint i);
    void removeElementAt(jint i);
    jboolean removeElement(const Ref<Object>& o);
    void removeAllElements() { items.clear(); }
    jint indexOf(const Ref<Object>& o);
    jboolean contains(const Ref<Object>& o) { return indexOf(o) >= 0; }
    // copyInto(Object[]): each element checked like an array store (a String[] takes only Strings)
    template<class A> void copyInto(const A& array) {
        const jint n = size();
        if (n > array.length()) throwIndex(n - 1, array.length());
        for (jint i = 0; i < n; ++i) array[i] = jcast<typename A::elem_type>(items[static_cast<std::size_t>(i)]);
    }
};

// ---------------------------------------------------------------- java.io

struct InputStream : Object {
    virtual jint read() = 0;
    virtual jint read(Arr<jbyte> buffer, jint offset, jint length);
    jint read(Arr<jbyte> buffer) { return read(buffer, 0, buffer.length()); }
    virtual jlong skip(jlong n);
    virtual jint available() { return 0; }
    virtual void close() {}
    virtual void reset() {}
    virtual void mark(jint) {}
    virtual jboolean markSupported() { return false; }
};

struct ByteArrayInputStream : InputStream {
    Arr<jbyte> buffer;
    jint pos = 0, markPos = 0, count = 0;
    explicit ByteArrayInputStream(const Arr<jbyte>& b) : buffer(b), count(b.length()) {}
    ByteArrayInputStream(const Arr<jbyte>& b, jint offset, jint length);
    using InputStream::read;
    jint read() override { return pos < count ? (buffer.p->data[pos++] & 0xff) : -1; }
    jint read(Arr<jbyte> out, jint offset, jint length) override;
    jlong skip(jlong n) override;
    jint available() override { return count - pos; }
    void reset() override { pos = markPos; }
    void mark(jint) override { markPos = pos; }
    jboolean markSupported() override { return true; }
};

struct DataInputStream : InputStream {
    Ref<InputStream> in;
    explicit DataInputStream(const Ref<InputStream>& i) : in(i) {}
    using InputStream::read;
    jint read() override { return in->read(); }
    jint read(Arr<jbyte> out, jint offset, jint length) override { return in->read(out, offset, length); }
    jlong skip(jlong n) override { return in->skip(n); }
    jint available() override { return in->available(); }
    void close() override { in->close(); }
    jint skipBytes(jint n) { return static_cast<jint>(in->skip(n)); }
    jint need();
    jbyte readByte() { return static_cast<jbyte>(need()); }
    jint readUnsignedByte() { return need(); }
    jboolean readBoolean() { return need() != 0; }
    jshort readShort();
    jint readUnsignedShort();
    jchar readChar() { return static_cast<jchar>(readUnsignedShort()); }
    jint readInt();
    jlong readLong();
    Ref<String> readUTF();
    void readFully(Arr<jbyte> out);
    void readFully(Arr<jbyte> out, jint offset, jint length);
};

struct OutputStream : Object {
    virtual void write(jint b) = 0;
    virtual void write(Arr<jbyte> buffer, jint offset, jint length);
    void write(Arr<jbyte> buffer) { write(buffer, 0, buffer.length()); }
    virtual void flush() {}
    virtual void close() {}
};

struct ByteArrayOutputStream : OutputStream {
    std::vector<jbyte> buf;
    ByteArrayOutputStream() = default;
    explicit ByteArrayOutputStream(jint size);
    using OutputStream::write;
    void write(jint b) override { buf.push_back(static_cast<jbyte>(b)); }
    void write(Arr<jbyte> buffer, jint offset, jint length) override;
    Arr<jbyte> toByteArray();
    jint size() { return static_cast<jint>(buf.size()); }
    void reset() { buf.clear(); }
    Ref<String> toString() override;
};

// java.io.DataOutputStream: big-endian values and Java's modified UTF-8, as DataInputStream reads them.
struct DataOutputStream : OutputStream {
    Ref<OutputStream> out;
    jint written = 0;
    explicit DataOutputStream(const Ref<OutputStream>& o) : out(o) {}
    using OutputStream::write;
    void write(jint b) override { out->write(b); ++written; }
    void write(Arr<jbyte> buffer, jint offset, jint length) override { out->write(buffer, offset, length); written += length; }
    void flush() override { out->flush(); }
    void close() override { out->close(); }
    void writeBoolean(jboolean v) { write(v ? 1 : 0); }
    void writeByte(jint v) { write(v); }
    void writeShort(jint v) { write((v >> 8) & 0xff); write(v & 0xff); }
    void writeChar(jint v) { writeShort(v); }
    void writeInt(jint v);
    void writeLong(jlong v);
    void writeChars(const Ref<String>& s);
    void writeUTF(const Ref<String>& s);
    jint size() { return written; }
};
// java.io.DataInput / DataOutput: interfaces are not base classes in the translation, and the only
// implementations a CLDC game has are the data streams.
using DataInput = DataInputStream;
using DataOutput = DataOutputStream;

struct Class : Object {
    Ref<InputStream> getResourceAsStream(const Ref<String>& name);
    // Games use it only to reach getResourceAsStream (Galaxy on Fire: Class.forName("java.lang.Class")),
    // whose resources do not depend on the class.
    static Ref<Class> forName(const Ref<String>& name) {
        if (name == nullptr) throwNullPointer();
        return jnew<Class>();
    }
};

// ---------------------------------------------------------------- state capture

// Order-sensitive fingerprint of game fields; tools/reference_checks/EngineOracle.java computes the
// same values from the original class files by reflection.
struct StateSink {
    static constexpr std::uint64_t kSeed = 1469598103934665603ULL, kPrime = 1099511628211ULL;
    std::uint64_t hash = kSeed;
    std::vector<std::string>* lines = nullptr;
    std::string prefix;
    // port.json oracle.ignore: "Class.field" (original class, source field) hashed by array length only
    std::vector<std::string> ignored;
    static std::uint64_t mix(std::uint64_t h, std::uint64_t v) { return (h ^ v) * kPrime; }
    static std::uint64_t value(jint v) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(v)); }
    static std::uint64_t value(jlong v) { return static_cast<std::uint64_t>(v); }
    static std::uint64_t value(jshort v) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(v)); }
    static std::uint64_t value(jbyte v) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(v)); }
    static std::uint64_t value(jchar v) { return static_cast<std::uint64_t>(v); }
    static std::uint64_t value(jboolean v) { return v ? 1 : 0; }
    // the oracle's Float.floatToIntBits / Double.doubleToLongBits (one NaN)
    static std::uint64_t value(jfloat v) {
        std::uint32_t bits;
        std::memcpy(&bits, &v, 4);
        if (v != v) bits = 0x7fc00000u;
        return bits;
    }
    static std::uint64_t value(jdouble v) {
        std::uint64_t bits;
        std::memcpy(&bits, &v, 8);
        if (v != v) bits = 0x7ff8000000000000ull;
        return bits;
    }
    static std::uint64_t value(const Ref<String>& v) {
        if (!v.p) return 0;
        std::uint64_t h = mix(kSeed, v.get()->s.size());
        for (char16_t c : v.get()->s) h = mix(h, c);
        return h;
    }
    // Other objects as the oracle's value(Object): a boxed value or a String by its contents, whatever
    // the field's declared type (an Integer used as a lock: Orcs & Elves' m.a), anything else 1.
    template<class T> static std::uint64_t value(const Ref<T>& v) {
        Object* o = v.p;
        if (o == nullptr) return 0;
        if (auto* x = dynamic_cast<Integer*>(o)) return value(x->value);
        if (auto* x = dynamic_cast<Long*>(o)) return value(x->value);
        if (auto* x = dynamic_cast<Boolean*>(o)) return value(x->value);
        if (auto* x = dynamic_cast<String*>(o)) return value(Ref<String>(x));
        return 1;
    }
    template<class T> static std::uint64_t value(const Arr<T>& v) {
        if (!v.p) return 0;
        std::uint64_t h = mix(kSeed, static_cast<std::uint64_t>(v.p->len));
        for (jint i = 0; i < v.p->len; ++i) h = mix(h, value(v.p->data[i]));
        return h;
    }
    // Dumps also list the elements of small primitive arrays, so a divergence shows which cell differs.
    template<class T> static std::string elements(const T&) { return std::string(); }
    template<class T> static std::string elements(const Arr<T>& v, std::enable_if_t<std::is_arithmetic<T>::value>* = nullptr) {
        if (!v.p || v.p->len > 4096) return std::string();
        std::string s = " [";
        for (jint i = 0; i < v.p->len; ++i) { if (i) s += ','; s += std::to_string(static_cast<long long>(v.p->data[i])); }
        return s + "]";
    }
    template<class T> static std::uint64_t lengthOnly(const T&) { return 0; }
    template<class T> static std::uint64_t lengthOnly(const Arr<T>& v) { return v.p ? mix(kSeed, static_cast<std::uint64_t>(v.p->len)) : 0; }
    bool isIgnored(const char* name) const {
        for (const std::string& f : ignored)
            if (f.size() == prefix.size() + std::strlen(name) && f.compare(0, prefix.size(), prefix) == 0
                && f.compare(prefix.size(), std::string::npos, name) == 0) return true;
        return false;
    }
    template<class T> void put(const char* name, const T& v) {
        if (!ignored.empty() && isIgnored(name)) {
            std::uint64_t x = lengthOnly(v);
            hash = mix(hash, x);
            if (lines) lines->push_back(prefix + name + "=" + std::to_string(x) + " (ignored)");
            return;
        }
        std::uint64_t x = value(v);
        hash = mix(hash, x);
        if (lines) lines->push_back(prefix + name + "=" + std::to_string(x) + elements(v));
    }
};

// Host hooks (implemented by the platform layer).
bool hostReadResource(const std::string& name, std::vector<std::uint8_t>& out);
std::string hostSystemProperty(const std::string& key);
void hostLog(const std::string& line);

} // namespace j2me
