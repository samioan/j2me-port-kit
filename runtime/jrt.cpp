#include "jrt.h"

#include <algorithm>
#include <charconv>
#include <limits>
#include <chrono>
#include <map>
#include <thread>

namespace j2me {

std::FILE* g_callTrace = nullptr;
void (*g_throwHook)(const char* kind) = nullptr;

void throwJava(const char* kind, const std::string& message) {
    if (g_throwHook) g_throwHook(kind);
    Ref<RuntimeException> e = jnew<RuntimeException>(jstr(message));
    e->kind = kind;
    throw JavaThrow(e);
}
void throwNullPointer() { throwJava("java.lang.NullPointerException", ""); }
void throwIndex(jint index, jint length) {
    throwJava("java.lang.ArrayIndexOutOfBoundsException", std::to_string(index) + " (length " + std::to_string(length) + ")");
}
void throwArithmetic() { throwJava("java.lang.ArithmeticException", "/ by zero"); }
void throwNegativeSize() { throwJava("java.lang.NegativeArraySizeException", ""); }
void throwClassCast() { throwJava("java.lang.ClassCastException", ""); }

jint Object::hashCode() { return static_cast<jint>(reinterpret_cast<std::uintptr_t>(this) >> 4); }
jboolean Object::equals(const Ref<Object>& other) { return other.p == this; }
Ref<String> Object::toString() { return jstr(u"Object"); }
Ref<Class> Object::getClass() { return jnew<Class>(); }

// ---------------------------------------------------------------- String

Ref<String> jstr(const char16_t* literal) { return jnew<String>(std::u16string(literal)); }
Ref<String> jstr(const std::u16string& value) { return jnew<String>(value); }
Ref<String> jlit(const char16_t* literal) { return jlit(literal, std::char_traits<char16_t>::length(literal)); }
Ref<String> jlit(const char16_t* literal, std::size_t length) {
    static std::map<std::u16string, Ref<String>> pool;
    std::u16string key(literal, length);
    auto it = pool.find(key);
    if (it != pool.end()) return it->second;
    Ref<String> s = jnew<String>(key);
    pool.emplace(std::move(key), s);
    return s;
}
Ref<String> jstr(const std::string& ascii) {
    std::u16string s;
    for (unsigned char c : ascii) s.push_back(static_cast<char16_t>(c));
    return jnew<String>(std::move(s));
}
Ref<String> jstr(jint v) { return jstr(std::to_string(v)); }
Ref<String> jstr(jlong v) { return jstr(std::to_string(v)); }
Ref<String> jstr(jchar v) { return jnew<String>(std::u16string(1, v)); }
Ref<String> jstr(jboolean v) { return jstr(v ? u"true" : u"false"); }

namespace {
// Java's Float.toString / Double.toString (JDK 19 and later): the shortest decimal that rounds back to
// the value (std::to_chars gives the same digits), plain between 1e-3 and 1e7, else d.dddE[-]n.
template<class T> std::string javaFloating(T v) {
    if (v != v) return "NaN";
    if (v == std::numeric_limits<T>::infinity()) return "Infinity";
    if (v == -std::numeric_limits<T>::infinity()) return "-Infinity";
    if (v == 0) return std::signbit(v) ? "-0.0" : "0.0";
    char buf[64];
    const auto r = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::scientific);
    std::string text(buf, r.ptr);
    const bool negative = text[0] == '-';
    if (negative) text.erase(0, 1);
    const std::size_t e = text.find('e');
    const int exponent = std::atoi(text.c_str() + e + 1);
    std::string digits;
    for (std::size_t i = 0; i < e; ++i)
        if (text[i] != '.') digits += text[i];
    const double magnitude = std::fabs(static_cast<double>(v));
    std::string out;
    if (magnitude >= 1e-3 && magnitude < 1e7) {
        const int point = exponent + 1;  // digits before the decimal point
        if (point <= 0) out = "0." + std::string(static_cast<std::size_t>(-point), '0') + digits;
        else if (point >= static_cast<int>(digits.size())) out = digits + std::string(static_cast<std::size_t>(point) - digits.size(), '0') + ".0";
        else out = digits.substr(0, static_cast<std::size_t>(point)) + "." + digits.substr(static_cast<std::size_t>(point));
    } else {
        out = digits.substr(0, 1) + "." + (digits.size() > 1 ? digits.substr(1) : std::string("0")) + "E" + std::to_string(exponent);
    }
    return negative ? "-" + out : out;
}

template<class T> T parseFloating(const Ref<String>& s) {
    if (s == nullptr) throwNullPointer();
    std::string t = jutf8(s);
    while (!t.empty() && static_cast<unsigned char>(t.back()) <= ' ') t.pop_back();
    std::size_t start = 0;
    while (start < t.size() && static_cast<unsigned char>(t[start]) <= ' ') ++start;
    t = t.substr(start);
    if (!t.empty() && (t.back() == 'f' || t.back() == 'F' || t.back() == 'd' || t.back() == 'D')) t.pop_back();
    char* end = nullptr;
    const double v = std::strtod(t.c_str(), &end);
    if (t.empty() || end != t.c_str() + t.size()) throwJava("java.lang.NumberFormatException", t);
    return static_cast<T>(v);
}
} // namespace

Ref<String> jstr(jfloat v) { return jstr(javaFloating(v)); }
Ref<String> jstr(jdouble v) { return jstr(javaFloating(v)); }
jfloat Float::parseFloat(const Ref<String>& s) { return parseFloating<jfloat>(s); }
jdouble Double::parseDouble(const Ref<String>& s) { return parseFloating<jdouble>(s); }
Ref<String> jstr(std::nullptr_t) { return jstr(u"null"); }
Ref<String> jcat(const Ref<String>& a, const Ref<String>& b) {
    static const std::u16string null = u"null";
    return jnew<String>((a.p ? a.get()->s : null) + (b.p ? b.get()->s : null));
}
std::string jutf8(const Ref<String>& s) {
    std::string out;
    if (!s.p) return "null";
    for (char16_t c : s.get()->s) {
        if (c < 0x80) out.push_back(static_cast<char>(c));
        else if (c < 0x800) { out.push_back(static_cast<char>(0xc0 | (c >> 6))); out.push_back(static_cast<char>(0x80 | (c & 0x3f))); }
        else { out.push_back(static_cast<char>(0xe0 | (c >> 12))); out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3f))); out.push_back(static_cast<char>(0x80 | (c & 0x3f))); }
    }
    return out;
}

jchar String::charAt(jint i) {
    if (i < 0 || i >= length()) throwJava("java.lang.StringIndexOutOfBoundsException", std::to_string(i));
    return s[static_cast<std::size_t>(i)];
}
Ref<String> String::substring(jint begin) { return substring(begin, length()); }
Ref<String> String::substring(jint begin, jint end) {
    if (begin < 0 || end > length() || begin > end) throwJava("java.lang.StringIndexOutOfBoundsException", std::to_string(begin));
    return jnew<String>(s.substr(static_cast<std::size_t>(begin), static_cast<std::size_t>(end - begin)));
}
jint String::indexOf(const Ref<String>& needle) { return indexOf(needle, 0); }
jint String::indexOf(const Ref<String>& needle, jint from) {
    if (!needle.p) throwNullPointer();
    if (from < 0) from = 0;
    if (from > length()) return needle.get()->s.empty() ? length() : -1;
    auto at = s.find(needle.get()->s, static_cast<std::size_t>(from));
    return at == std::u16string::npos ? -1 : static_cast<jint>(at);
}
jint String::indexOf(jint ch) { return indexOf(ch, 0); }
jint String::indexOf(jint ch, jint from) {
    if (from < 0) from = 0;
    for (jint i = from; i < length(); ++i) if (s[static_cast<std::size_t>(i)] == static_cast<char16_t>(ch)) return i;
    return -1;
}
jint String::lastIndexOf(jint ch) { return lastIndexOf(ch, length() - 1); }
jint String::lastIndexOf(jint ch, jint from) {
    if (from >= length()) from = length() - 1;
    for (jint i = from; i >= 0; --i) if (s[static_cast<std::size_t>(i)] == static_cast<char16_t>(ch)) return i;
    return -1;
}
Ref<String> String::valueOf(jint v) { return jstr(v); }
Ref<String> String::valueOf(jlong v) { return jstr(v); }
Ref<String> String::valueOf(jchar v) { return jstr(v); }
Ref<String> String::valueOf(jboolean v) { return jstr(v); }
Ref<String> String::valueOf(jfloat v) { return jstr(v); }
Ref<String> String::valueOf(jdouble v) { return jstr(v); }
Ref<String> String::valueOf(const Arr<jchar>& chars) {
    if (!chars.p) throwNullPointer();
    return jnew<String>(chars);
}
Ref<String> String::replace(jchar from, jchar to) {
    std::u16string r = s;
    for (auto& c : r) if (c == from) c = to;
    return jnew<String>(std::move(r));
}
Ref<String> String::concat(const Ref<String>& other) {
    if (other == nullptr) throwNullPointer();
    if (other->s.empty()) return Ref<String>(this);
    return jstr(s + other->s);
}
Ref<String> String::trim() {
    std::size_t a = 0, b = s.size();
    while (a < b && s[a] <= u' ') ++a;
    while (b > a && s[b - 1] <= u' ') --b;
    return jnew<String>(s.substr(a, b - a));
}
static char16_t upperChar(char16_t c) {
    if (c >= u'a' && c <= u'z') return static_cast<char16_t>(c - 32);
    if (c == 0x00b5) return 0x039c;
    if (c >= 0x00e0 && c <= 0x00fe && c != 0x00f7) return static_cast<char16_t>(c - 32);
    if (c == 0x00ff) return 0x0178;
    if (c >= 0x0100 && c <= 0x017f) {
        if (c == 0x0131) return u'I';
        if (c == 0x017f) return u'S';
        if ((c >= 0x0139 && c <= 0x0148) || (c >= 0x0179 && c <= 0x017e)) return (c & 1) ? c : static_cast<char16_t>(c - 1);
        if (c == 0x0130 || c == 0x0138 || c == 0x0149 || c == 0x0178) return c;
        return (c & 1) ? static_cast<char16_t>(c - 1) : c;
    }
    if (c >= 0x0430 && c <= 0x044f) return static_cast<char16_t>(c - 32);
    if (c >= 0x0450 && c <= 0x045f) return static_cast<char16_t>(c - 80);
    if (c >= 0x03b1 && c <= 0x03c9 && c != 0x03c2) return static_cast<char16_t>(c - 32);
    return c;
}
static char16_t lowerChar(char16_t c) {
    if (c >= u'A' && c <= u'Z') return static_cast<char16_t>(c + 32);
    if (c >= 0x00c0 && c <= 0x00de && c != 0x00d7) return static_cast<char16_t>(c + 32);
    return c;
}
Ref<String> String::toUpperCase() {
    std::u16string r;
    for (char16_t c : s) {
        if (c == 0x00df) { r += u"SS"; continue; }
        r.push_back(upperChar(c));
    }
    return jnew<String>(std::move(r));
}
Ref<String> String::toLowerCase() {
    std::u16string r = s;
    for (auto& c : r) c = lowerChar(c);
    return jnew<String>(std::move(r));
}
jint String::compareTo(const Ref<String>& other) {
    if (!other.p) throwNullPointer();
    const std::u16string& o = other.get()->s;
    std::size_t n = s.size() < o.size() ? s.size() : o.size();
    for (std::size_t i = 0; i < n; ++i) if (s[i] != o[i]) return static_cast<jint>(s[i]) - static_cast<jint>(o[i]);
    return static_cast<jint>(s.size()) - static_cast<jint>(o.size());
}
jboolean String::startsWith(const Ref<String>& prefix) {
    if (!prefix.p) throwNullPointer();
    return s.compare(0, prefix.get()->s.size(), prefix.get()->s) == 0;
}
jboolean String::endsWith(const Ref<String>& suffix) {
    if (!suffix.p) throwNullPointer();
    const auto& o = suffix.get()->s;
    return s.size() >= o.size() && s.compare(s.size() - o.size(), o.size(), o) == 0;
}
Arr<jbyte> String::getBytes() {
    Arr<jbyte> a = Arr<jbyte>::make(length());
    for (jint i = 0; i < length(); ++i) a[i] = static_cast<jbyte>(s[static_cast<std::size_t>(i)]);
    return a;
}
Arr<jbyte> String::getBytes(const Ref<String>& encoding) {
    if (!encoding.p) throwNullPointer();
    std::u16string e = encoding->s;
    for (auto& ch : e) if (ch >= u'a' && ch <= u'z') ch = static_cast<char16_t>(ch - 32);
    if (e != u"UTF-8" && e != u"UTF8") return getBytes();
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        std::uint32_t c = s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000)
            c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
        else if (c >= 0xD800 && c < 0xE000)
            c = '?'; // an unpaired surrogate, as Java's encoder replaces it
        if (c < 0x80) out += static_cast<char>(c);
        else if (c < 0x800) { out += static_cast<char>(0xC0 | (c >> 6)); out += static_cast<char>(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { out += static_cast<char>(0xE0 | (c >> 12)); out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); out += static_cast<char>(0x80 | (c & 0x3F)); }
        else { out += static_cast<char>(0xF0 | (c >> 18)); out += static_cast<char>(0x80 | ((c >> 12) & 0x3F)); out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); out += static_cast<char>(0x80 | (c & 0x3F)); }
    }
    Arr<jbyte> a = Arr<jbyte>::make(static_cast<jint>(out.size()));
    for (std::size_t i = 0; i < out.size(); ++i) a[static_cast<jint>(i)] = static_cast<jbyte>(out[i]);
    return a;
}
Arr<jchar> String::toCharArray() {
    Arr<jchar> a = Arr<jchar>::make(length());
    for (jint i = 0; i < length(); ++i) a[i] = s[static_cast<std::size_t>(i)];
    return a;
}
void String::getChars(jint srcBegin, jint srcEnd, const Arr<jchar>& dst, jint dstBegin) {
    if (srcBegin < 0 || srcBegin > srcEnd || srcEnd > length())
        throwJava("java.lang.StringIndexOutOfBoundsException", std::to_string(srcBegin < 0 ? srcBegin : srcEnd));
    if (!dst.p) throwJava("java.lang.NullPointerException", "");
    if (dstBegin < 0 || dstBegin > dst.length() - (srcEnd - srcBegin))
        throwJava("java.lang.ArrayIndexOutOfBoundsException", std::to_string(dstBegin));
    for (jint i = srcBegin; i < srcEnd; ++i) dst.p->data[dstBegin + i - srcBegin] = s[static_cast<std::size_t>(i)];
}
jint String::hashCode() {
    jint h = 0;
    for (char16_t c : s) h = static_cast<jint>(31u * static_cast<std::uint32_t>(h) + c);
    return h;
}
jboolean String::equals(const Ref<Object>& other) {
    String* o = dynamic_cast<String*>(other.p);
    return o && o->s == s;
}
Ref<String> String::toString() { return Ref<String>(this); }

static std::u16string decodeBytes(const Arr<jbyte>& bytes, jint offset, jint length, bool utf8) {
    if (!bytes.p) throwNullPointer();
    if (offset < 0 || length < 0 || offset > bytes.p->len - length) throwIndex(offset, bytes.p->len);
    const std::uint8_t* b = reinterpret_cast<const std::uint8_t*>(bytes.p->data) + offset;
    std::u16string out;
    for (jint i = 0; i < length;) {
        unsigned c = b[i];
        if (!utf8 || c < 0x80) { out.push_back(static_cast<char16_t>(c)); ++i; continue; }
        if ((c & 0xe0) == 0xc0 && i + 1 < length) { out.push_back(static_cast<char16_t>(((c & 0x1f) << 6) | (b[i + 1] & 0x3f))); i += 2; continue; }
        if ((c & 0xf0) == 0xe0 && i + 2 < length) { out.push_back(static_cast<char16_t>(((c & 0x0f) << 12) | ((b[i + 1] & 0x3f) << 6) | (b[i + 2] & 0x3f))); i += 3; continue; }
        out.push_back(u'?');
        ++i;
    }
    return out;
}
String::String(const Arr<jbyte>& bytes, jint offset, jint length, const Ref<String>& encoding) {
    if (!encoding.p) throwNullPointer();
    std::u16string e = encoding->s;
    for (auto& ch : e) if (ch >= u'a' && ch <= u'z') ch = static_cast<char16_t>(ch - 32);
    s = decodeBytes(bytes, offset, length, e == u"UTF-8" || e == u"UTF8");
}
String::String(const Arr<jbyte>& bytes, const Ref<String>& encoding) : String(bytes, 0, bytes.length(), encoding) {}
String::String(const Arr<jbyte>& bytes, jint offset, jint length) : s(decodeBytes(bytes, offset, length, false)) {}
String::String(const Arr<jbyte>& bytes) : s(decodeBytes(bytes, 0, bytes.length(), false)) {}
String::String(const Arr<jchar>& chars, jint offset, jint length) {
    if (!chars.p) throwNullPointer();
    if (offset < 0 || length < 0 || offset > chars.p->len - length) throwIndex(offset, chars.p->len);
    s.assign(chars.p->data + offset, chars.p->data + offset + length);
}
String::String(const Arr<jchar>& chars) : String(chars, 0, chars.length()) {}
String::String(const Ref<String>& other) {
    if (!other.p) throwNullPointer();
    s = other->s;
}
String::String(const Ref<StringBuffer>& buffer) {
    if (!buffer.p) throwNullPointer();
    s = buffer->s;
}

StringBuffer::StringBuffer(const Ref<String>& v) { if (!v.p) throwNullPointer(); s = v.get()->s; }
Ref<StringBuffer> StringBuffer::append(const Ref<String>& v) { s += v.p ? v.get()->s : std::u16string(u"null"); return Ref<StringBuffer>(this); }
Ref<StringBuffer> StringBuffer::append(jint v) { return append(jstr(v)); }
Ref<StringBuffer> StringBuffer::append(jlong v) { return append(jstr(v)); }
Ref<StringBuffer> StringBuffer::append(jchar v) { s.push_back(v); return Ref<StringBuffer>(this); }
Ref<StringBuffer> StringBuffer::append(jboolean v) { return append(jstr(v)); }
Ref<StringBuffer> StringBuffer::append(jfloat v) { return append(jstr(v)); }
Ref<StringBuffer> StringBuffer::append(jdouble v) { return append(jstr(v)); }
Ref<StringBuffer> StringBuffer::reverse() {
    std::reverse(s.begin(), s.end());
    return Ref<StringBuffer>(this);
}
Ref<StringBuffer> StringBuffer::append(const Arr<jchar>& v) {
    if (!v.p) throwJava("java.lang.NullPointerException", "");
    s.append(reinterpret_cast<const char16_t*>(v.p->data), static_cast<std::size_t>(v.length()));
    return Ref<StringBuffer>(this);
}
Ref<StringBuffer> StringBuffer::append(const Arr<jchar>& v, jint offset, jint len) {
    if (!v.p) throwJava("java.lang.NullPointerException", "");
    if (offset < 0 || len < 0 || offset > v.length() - len)
        throwJava("java.lang.ArrayIndexOutOfBoundsException", std::to_string(offset < 0 ? offset : offset + len));
    s.append(reinterpret_cast<const char16_t*>(v.p->data) + offset, static_cast<std::size_t>(len));
    return Ref<StringBuffer>(this);
}
Ref<StringBuffer> StringBuffer::insert(jint at, const Ref<String>& v) {
    if (at < 0 || at > length()) throwJava("java.lang.StringIndexOutOfBoundsException", std::to_string(at));
    s.insert(static_cast<std::size_t>(at), v.p ? v.get()->s : std::u16string(u"null"));
    return Ref<StringBuffer>(this);
}
Ref<StringBuffer> StringBuffer::insert(jint at, jchar v) { return insert(at, jstr(v)); }
Ref<StringBuffer> StringBuffer::insert(jint at, jint v) { return insert(at, jstr(v)); }
Ref<StringBuffer> StringBuffer::deleteCharAt(jint at) {
    if (at < 0 || at >= length()) throwJava("java.lang.StringIndexOutOfBoundsException", std::to_string(at));
    s.erase(static_cast<std::size_t>(at), 1);
    return Ref<StringBuffer>(this);
}
Ref<StringBuffer> StringBuffer::delete_(jint from, jint to) {
    if (to > length()) to = length();
    if (from < 0 || from > to) throwJava("java.lang.StringIndexOutOfBoundsException", std::to_string(from));
    s.erase(static_cast<std::size_t>(from), static_cast<std::size_t>(to - from));
    return Ref<StringBuffer>(this);
}
void StringBuffer::setLength(jint n) { s.resize(static_cast<std::size_t>(n < 0 ? 0 : n)); }
jchar StringBuffer::charAt(jint i) {
    if (i < 0 || i >= length()) throwJava("java.lang.StringIndexOutOfBoundsException", std::to_string(i));
    return s[static_cast<std::size_t>(i)];
}
void StringBuffer::setCharAt(jint i, jchar c) {
    if (i < 0 || i >= length()) throwJava("java.lang.StringIndexOutOfBoundsException", std::to_string(i));
    s[static_cast<std::size_t>(i)] = static_cast<char16_t>(c);
}
void StringBuffer::getChars(jint srcBegin, jint srcEnd, const Arr<jchar>& dst, jint dstBegin) {
    if (srcBegin < 0 || srcBegin > srcEnd || srcEnd > length())
        throwJava("java.lang.StringIndexOutOfBoundsException", std::to_string(srcBegin < 0 ? srcBegin : srcEnd));
    if (!dst.p) throwJava("java.lang.NullPointerException", "");
    if (dstBegin < 0 || dstBegin > dst.length() - (srcEnd - srcBegin))
        throwJava("java.lang.ArrayIndexOutOfBoundsException", std::to_string(dstBegin));
    for (jint i = srcBegin; i < srcEnd; ++i) dst.p->data[dstBegin + i - srcBegin] = s[static_cast<std::size_t>(i)];
}
Ref<String> StringBuffer::toString() { return jnew<String>(s); }

// ---------------------------------------------------------------- Throwable and friends

void Throwable::printStackTrace() { hostLog("exception: " + jutf8(toString())); }
Ref<String> Throwable::toString() {
    std::string text = kind;
    if (message.p && !message.get()->s.empty()) text += ": " + jutf8(message);
    return jstr(text);
}

jboolean Integer::equals(const Ref<Object>& other) {
    Integer* o = dynamic_cast<Integer*>(other.p);
    return o && o->value == value;
}
jint Integer::parseInt(const Ref<String>& s) {
    if (!s.p || s.get()->s.empty()) throwJava("java.lang.NumberFormatException", "");
    const std::u16string& t = s.get()->s;
    std::size_t i = 0;
    bool negative = false;
    if (t[0] == u'-') { negative = true; i = 1; }
    if (i >= t.size()) throwJava("java.lang.NumberFormatException", "");
    std::int64_t v = 0;
    for (; i < t.size(); ++i) {
        if (t[i] < u'0' || t[i] > u'9') throwJava("java.lang.NumberFormatException", jutf8(s));
        v = v * 10 + (t[i] - u'0');
        if (v > 2147483648LL) throwJava("java.lang.NumberFormatException", jutf8(s));
    }
    if (negative) v = -v;
    if (v > 2147483647LL) throwJava("java.lang.NumberFormatException", jutf8(s));
    return static_cast<jint>(v);
}
jlong Long::parseLong(const Ref<String>& s) {
    if (!s.p || s.get()->s.empty()) throwJava("java.lang.NumberFormatException", "");
    const std::u16string& t = s.get()->s;
    std::size_t i = 0;
    bool negative = false;
    if (t[0] == u'-') { negative = true; i = 1; }
    if (i >= t.size()) throwJava("java.lang.NumberFormatException", jutf8(s));
    // accumulate as a negative value: Long.MIN_VALUE has no positive counterpart
    std::uint64_t limit = negative ? 9223372036854775808ULL : 9223372036854775807ULL;
    std::uint64_t v = 0;
    for (; i < t.size(); ++i) {
        if (t[i] < u'0' || t[i] > u'9') throwJava("java.lang.NumberFormatException", jutf8(s));
        std::uint64_t d = static_cast<std::uint64_t>(t[i] - u'0');
        if (v > (limit - d) / 10) throwJava("java.lang.NumberFormatException", jutf8(s));
        v = v * 10 + d;
    }
    return negative ? static_cast<jlong>(0ULL - v) : static_cast<jlong>(v);
}

Ref<PrintStream> System::out = jnew<PrintStream>();
void PrintStream::println(const Ref<String>& s) { hostLog(jutf8(s)); }
void PrintStream::print(const Ref<String>& s) { hostLog(jutf8(s)); }

Ref<String> System::getProperty(const Ref<String>& key) {
    if (!key.p) throwNullPointer();
    const std::string v = hostSystemProperty(jutf8(key));
    if (v.empty()) return nullptr;
    return jstr(v);
}
jlong System::currentTimeMillis() {
    if (virtualTime >= 0) return virtualTime;
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}
Ref<Runtime> Runtime::getRuntime() { return jnew<Runtime>(); }

Random::Random() { setSeed(System::currentTimeMillis()); }
jint Random::nextInt(jint bound) {
    if (bound <= 0) throwJava("java.lang.IllegalArgumentException", "n must be positive");
    if ((bound & -bound) == bound) return static_cast<jint>((static_cast<jlong>(bound) * static_cast<jlong>(next(31))) >> 31);
    jint bits, val;
    do {
        bits = next(31);
        val = bits % bound;
    } while (static_cast<jint>(static_cast<std::uint32_t>(bits) - static_cast<std::uint32_t>(val) + static_cast<std::uint32_t>(bound - 1)) < 0);
    return val;
}

Ref<Object> Hashtable::put(const Ref<Object>& key, const Ref<Object>& value) {
    if (!key.p || !value.p) throwNullPointer();
    for (auto& e : entries)
        if (e.first->equals(key)) {
            Ref<Object> old = e.second;
            e.second = value;
            return old;
        }
    entries.emplace_back(key, value);
    return nullptr;
}
Ref<Object> Hashtable::get(const Ref<Object>& key) {
    if (!key.p) throwNullPointer();
    for (auto& e : entries) if (e.first->equals(key)) return e.second;
    return nullptr;
}
Ref<Object> Hashtable::remove(const Ref<Object>& key) {
    if (!key.p) throwNullPointer();
    for (std::size_t i = 0; i < entries.size(); ++i)
        if (entries[i].first->equals(key)) {
            Ref<Object> old = entries[i].second;
            entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(i));
            return old;
        }
    return nullptr;
}
jboolean Hashtable::containsKey(const Ref<Object>& key) { return get(key).p != nullptr; }

Ref<Object> Vector::elementAt(jint i) {
    if (i < 0 || i >= size()) throwIndex(i, size());
    return items[static_cast<std::size_t>(i)];
}
void Vector::insertElementAt(const Ref<Object>& o, jint i) {
    if (i < 0 || i > size()) throwIndex(i, size());
    items.insert(items.begin() + i, o);
}
void Vector::setElementAt(const Ref<Object>& o, jint i) {
    if (i < 0 || i >= size()) throwIndex(i, size());
    items[static_cast<std::size_t>(i)] = o;
}
void Vector::removeElementAt(jint i) {
    if (i < 0 || i >= size()) throwIndex(i, size());
    items.erase(items.begin() + i);
}
jint Vector::indexOf(const Ref<Object>& o) {
    for (jint i = 0; i < size(); ++i) {
        const Ref<Object>& e = items[static_cast<std::size_t>(i)];
        if (o.p == nullptr ? e.p == nullptr : (e.p != nullptr && o.get()->equals(e))) return i;
    }
    return -1;
}
jboolean Vector::removeElement(const Ref<Object>& o) {
    jint i = indexOf(o);
    if (i < 0) return false;
    removeElementAt(i);
    return true;
}

// ---------------------------------------------------------------- streams

jint InputStream::read(Arr<jbyte> buffer, jint offset, jint length) {
    if (!buffer.p) throwNullPointer();
    if (offset < 0 || length < 0 || length > buffer.length() - offset) throwIndex(offset, buffer.length());
    if (length == 0) return 0;
    jint n = 0;
    for (; n < length; ++n) {
        jint b = read();
        if (b < 0) break;
        buffer.p->data[offset + n] = static_cast<jbyte>(b);
    }
    return n == 0 ? -1 : n;
}
jlong InputStream::skip(jlong n) {
    jlong done = 0;
    while (done < n && read() >= 0) ++done;
    return done;
}
ByteArrayInputStream::ByteArrayInputStream(const Arr<jbyte>& b, jint offset, jint length)
    : buffer(b), pos(offset), markPos(offset), count(offset + length < b.length() ? offset + length : b.length()) {}
jint ByteArrayInputStream::read(Arr<jbyte> out, jint offset, jint length) {
    if (!out.p) throwNullPointer();
    if (offset < 0 || length < 0 || length > out.length() - offset) throwIndex(offset, out.length());
    if (pos >= count) return -1;
    if (length > count - pos) length = count - pos;
    if (length <= 0) return 0;
    std::memcpy(out.p->data + offset, buffer.p->data + pos, static_cast<std::size_t>(length));
    pos += length;
    return length;
}
jlong ByteArrayInputStream::skip(jlong n) {
    jlong k = count - pos;
    if (n < k) k = n < 0 ? 0 : n;
    pos += static_cast<jint>(k);
    return k;
}
jint DataInputStream::need() {
    jint b = in->read();
    if (b < 0) throw JavaThrow(jnew<EOFException>(jstr(u"EOF")));
    return b;
}
jshort DataInputStream::readShort() { jint a = need(); jint b = need(); return static_cast<jshort>((a << 8) | b); }
jint DataInputStream::readUnsignedShort() { jint a = need(); jint b = need(); return (a << 8) | b; }
jint DataInputStream::readInt() {
    jint a = need(); jint b = need(); jint c = need(); jint d = need();
    return static_cast<jint>((static_cast<std::uint32_t>(a) << 24) | (b << 16) | (c << 8) | d);
}
jlong DataInputStream::readLong() {
    jlong hi = readInt();
    jlong lo = readInt() & 0xffffffffLL;
    return static_cast<jlong>(static_cast<std::uint64_t>(hi) << 32) | lo;
}
void DataInputStream::readFully(Arr<jbyte> out) { readFully(out, 0, out.length()); }
void DataInputStream::readFully(Arr<jbyte> out, jint offset, jint length) {
    if (!out.p) throwNullPointer();
    if (offset < 0 || length < 0 || length > out.length() - offset) throwIndex(offset, out.length());
    for (jint i = 0; i < length; ++i) out.p->data[offset + i] = static_cast<jbyte>(need());
}
Ref<String> DataInputStream::readUTF() {
    jint n = readUnsignedShort();
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(n));
    for (jint i = 0; i < n; ++i) bytes[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(need());
    std::u16string s;
    for (std::size_t i = 0; i < bytes.size();) {
        std::uint8_t c = bytes[i];
        if (c < 0x80) { s.push_back(c); i += 1; }
        else if ((c & 0xe0) == 0xc0 && i + 1 < bytes.size()) { s.push_back(static_cast<char16_t>(((c & 0x1f) << 6) | (bytes[i + 1] & 0x3f))); i += 2; }
        else if ((c & 0xf0) == 0xe0 && i + 2 < bytes.size()) { s.push_back(static_cast<char16_t>(((c & 0x0f) << 12) | ((bytes[i + 1] & 0x3f) << 6) | (bytes[i + 2] & 0x3f))); i += 3; }
        else throwJava("java.io.UTFDataFormatException", "");
    }
    return jnew<String>(std::move(s));
}

// ---------------------------------------------------------------- java.util.Timer

void Timer::start(const Ref<TimerTask>& task, jlong delay, jlong period, bool fixedRate) {
    if (!task.p) throwNullPointer();
    if (cancelled) throwJava("java.lang.IllegalStateException", "Timer already cancelled.");
    if (delay < 0) throwJava("java.lang.IllegalArgumentException", "Negative delay.");
    if (period < 0) throwJava("java.lang.IllegalArgumentException", "Non-positive period.");
    if (Thread::startHook) Thread::startHook(jnew<TimerThread>(Ref<Timer>(this), task, delay, period, fixedRate));
}
// OracleTimer.Loop.run is the same loop over the original class files.
void TimerThread::run() {
    if (delay > 0) Thread::sleep(delay);
    jlong scheduled = System::currentTimeMillis();
    while (!timer->cancelled && !task->cancelled) {
        jlong start = System::currentTimeMillis();
        task->scheduled = scheduled;
        task->run();
        if (period == 0) {  // one-shot
            task->cancelled = true;
            return;
        }
        // fixed delay: the next run a period after this one started; fixed rate: after the last scheduled
        scheduled = fixedRate ? scheduled + period : start + period;
        jlong wait = scheduled - System::currentTimeMillis();
        if (wait > 0) Thread::sleep(wait);
        else Thread::yield();
    }
}

void OutputStream::write(Arr<jbyte> buffer, jint offset, jint length) {
    if (!buffer.p) throwNullPointer();
    if (offset < 0 || length < 0 || length > buffer.length() - offset) throwIndex(offset, buffer.length());
    for (jint i = 0; i < length; ++i) write(buffer.p->data[offset + i]);
}
ByteArrayOutputStream::ByteArrayOutputStream(jint size) {
    if (size < 0) throwJava("java.lang.IllegalArgumentException", "Negative initial size: " + std::to_string(size));
    buf.reserve(static_cast<std::size_t>(size));
}
void ByteArrayOutputStream::write(Arr<jbyte> buffer, jint offset, jint length) {
    if (!buffer.p) throwNullPointer();
    if (offset < 0 || length < 0 || length > buffer.length() - offset) throwIndex(offset, buffer.length());
    buf.insert(buf.end(), buffer.p->data + offset, buffer.p->data + offset + length);
}
Arr<jbyte> ByteArrayOutputStream::toByteArray() {
    Arr<jbyte> a = Arr<jbyte>::make(size());
    if (!buf.empty()) std::memcpy(a.p->data, buf.data(), buf.size());
    return a;
}
// the platform encoding, as String(byte[]) decodes: ISO-8859-1
Ref<String> ByteArrayOutputStream::toString() {
    std::u16string s;
    for (jbyte b : buf) s.push_back(static_cast<char16_t>(b & 0xff));
    return jnew<String>(std::move(s));
}
void DataOutputStream::writeInt(jint v) {
    std::uint32_t u = static_cast<std::uint32_t>(v);
    write(static_cast<jint>((u >> 24) & 0xff)); write(static_cast<jint>((u >> 16) & 0xff));
    write(static_cast<jint>((u >> 8) & 0xff)); write(static_cast<jint>(u & 0xff));
}
void DataOutputStream::writeLong(jlong v) {
    std::uint64_t u = static_cast<std::uint64_t>(v);
    writeInt(static_cast<jint>(static_cast<std::uint32_t>(u >> 32)));
    writeInt(static_cast<jint>(static_cast<std::uint32_t>(u)));
}
void DataOutputStream::writeChars(const Ref<String>& s) {
    if (!s.p) throwNullPointer();
    for (char16_t c : s.get()->s) writeChar(c);
}
// modified UTF-8: U+0000 as two bytes, every UTF-16 unit on its own (surrogates as three bytes each)
void DataOutputStream::writeUTF(const Ref<String>& s) {
    if (!s.p) throwNullPointer();
    std::vector<std::uint8_t> bytes;
    for (char16_t c : s.get()->s) {
        if (c >= 0x01 && c <= 0x7f) bytes.push_back(static_cast<std::uint8_t>(c));
        else if (c <= 0x7ff) {
            bytes.push_back(static_cast<std::uint8_t>(0xc0 | ((c >> 6) & 0x1f)));
            bytes.push_back(static_cast<std::uint8_t>(0x80 | (c & 0x3f)));
        } else {
            bytes.push_back(static_cast<std::uint8_t>(0xe0 | ((c >> 12) & 0x0f)));
            bytes.push_back(static_cast<std::uint8_t>(0x80 | ((c >> 6) & 0x3f)));
            bytes.push_back(static_cast<std::uint8_t>(0x80 | (c & 0x3f)));
        }
    }
    if (bytes.size() > 65535) throwJava("java.io.UTFDataFormatException", "encoded string too long: " + std::to_string(bytes.size()) + " bytes");
    writeShort(static_cast<jint>(bytes.size()));
    for (std::uint8_t b : bytes) write(b);
}

Ref<InputStream> Class::getResourceAsStream(const Ref<String>& name) {
    if (!name.p) throwNullPointer();
    std::string path = jutf8(name);
    while (!path.empty() && path[0] == '/') path.erase(0, 1);
    std::vector<std::uint8_t> bytes;
    if (!hostReadResource(path, bytes)) return nullptr;
    Arr<jbyte> data = Arr<jbyte>::make(static_cast<jint>(bytes.size()));
    if (!bytes.empty()) std::memcpy(data.p->data, bytes.data(), bytes.size());
    return jnew<ByteArrayInputStream>(data);
}

} // namespace j2me
