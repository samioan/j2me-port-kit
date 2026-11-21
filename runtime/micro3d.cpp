// Mascot Capsule v3: see micro3d.h. The arithmetic mirrors the oracle's Java adapter line by line
// (Java int arithmetic wraps: those sums go through std::uint32_t here).
#include "micro3d.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace j2me {
namespace micro3d {
namespace {
// round(sin(i * pi / 2048) * 4096), i = 0..1024: the oracle's Util3D.SIN
const jint kSin[1025] = {0, 6, 13, 19, 25, 31, 38, 44, 50, 57, 63, 69, 75, 82, 88, 94, 101, 107, 113, 119, 126, 132, 138, 144, 151, 157, 163, 170, 176, 182, 188, 195, 201, 207, 214, 220, 226, 232, 239, 245, 251, 257, 264, 270, 276, 283, 289, 295, 301, 308, 314, 320, 326, 333, 339, 345, 351, 358, 364, 370, 376, 383, 389, 395, 401, 408, 414, 420, 426, 433, 439, 445, 451, 458, 464, 470, 476, 483, 489, 495, 501, 508, 514, 520, 526, 533, 539, 545, 551, 557, 564, 570, 576, 582, 589, 595, 601, 607, 613, 620, 626, 632, 638, 644, 651, 657, 663, 669, 675, 682, 688, 694, 700, 706, 713, 719, 725, 731, 737, 744, 750, 756, 762, 768, 774, 781, 787, 793, 799, 805, 811, 818, 824, 830, 836, 842, 848, 854, 861, 867, 873, 879, 885, 891, 897, 904, 910, 916, 922, 928, 934, 940, 946, 953, 959, 965, 971, 977, 983, 989, 995, 1001, 1007, 1014, 1020, 1026, 1032, 1038, 1044, 1050, 1056, 1062, 1068, 1074, 1080, 1086, 1092, 1099, 1105, 1111, 1117, 1123, 1129, 1135, 1141, 1147, 1153, 1159, 1165, 1171, 1177, 1183, 1189, 1195, 1201, 1207, 1213, 1219, 1225, 1231, 1237, 1243, 1249, 1255, 1261, 1267, 1273, 1279, 1285, 1291, 1297, 1303, 1309, 1315, 1321, 1327, 1332, 1338, 1344, 1350, 1356, 1362, 1368, 1374, 1380, 1386, 1392, 1398, 1404, 1409, 1415, 1421, 1427, 1433, 1439, 1445, 1451, 1457, 1462, 1468, 1474, 1480, 1486, 1492, 1498, 1503, 1509, 1515, 1521, 1527, 1533, 1538, 1544, 1550, 1556, 1562, 1567, 1573, 1579, 1585, 1591, 1596, 1602, 1608, 1614, 1620, 1625, 1631, 1637, 1643, 1648, 1654, 1660, 1666, 1671, 1677, 1683, 1689, 1694, 1700, 1706, 1711, 1717, 1723, 1729, 1734, 1740, 1746, 1751, 1757, 1763, 1768, 1774, 1780, 1785, 1791, 1797, 1802, 1808, 1813, 1819, 1825, 1830, 1836, 1842, 1847, 1853, 1858, 1864, 1870, 1875, 1881, 1886, 1892, 1898, 1903, 1909, 1914, 1920, 1925, 1931, 1936, 1942, 1947, 1953, 1958, 1964, 1970, 1975, 1981, 1986, 1992, 1997, 2002, 2008, 2013, 2019, 2024, 2030, 2035, 2041, 2046, 2052, 2057, 2062, 2068, 2073, 2079, 2084, 2090, 2095, 2100, 2106, 2111, 2117, 2122, 2127, 2133, 2138, 2143, 2149, 2154, 2159, 2165, 2170, 2175, 2181, 2186, 2191, 2197, 2202, 2207, 2213, 2218, 2223, 2228, 2234, 2239, 2244, 2249, 2255, 2260, 2265, 2270, 2276, 2281, 2286, 2291, 2296, 2302, 2307, 2312, 2317, 2322, 2328, 2333, 2338, 2343, 2348, 2353, 2359, 2364, 2369, 2374, 2379, 2384, 2389, 2394, 2399, 2405, 2410, 2415, 2420, 2425, 2430, 2435, 2440, 2445, 2450, 2455, 2460, 2465, 2470, 2475, 2480, 2485, 2490, 2495, 2500, 2505, 2510, 2515, 2520, 2525, 2530, 2535, 2540, 2545, 2550, 2555, 2559, 2564, 2569, 2574, 2579, 2584, 2589, 2594, 2598, 2603, 2608, 2613, 2618, 2623, 2628, 2632, 2637, 2642, 2647, 2652, 2656, 2661, 2666, 2671, 2675, 2680, 2685, 2690, 2694, 2699, 2704, 2709, 2713, 2718, 2723, 2727, 2732, 2737, 2741, 2746, 2751, 2755, 2760, 2765, 2769, 2774, 2779, 2783, 2788, 2792, 2797, 2802, 2806, 2811, 2815, 2820, 2824, 2829, 2833, 2838, 2843, 2847, 2852, 2856, 2861, 2865, 2870, 2874, 2878, 2883, 2887, 2892, 2896, 2901, 2905, 2910, 2914, 2918, 2923, 2927, 2932, 2936, 2940, 2945, 2949, 2953, 2958, 2962, 2967, 2971, 2975, 2979, 2984, 2988, 2992, 2997, 3001, 3005, 3009, 3014, 3018, 3022, 3026, 3031, 3035, 3039, 3043, 3048, 3052, 3056, 3060, 3064, 3068, 3073, 3077, 3081, 3085, 3089, 3093, 3097, 3102, 3106, 3110, 3114, 3118, 3122, 3126, 3130, 3134, 3138, 3142, 3146, 3150, 3154, 3158, 3162, 3166, 3170, 3174, 3178, 3182, 3186, 3190, 3194, 3198, 3202, 3206, 3210, 3214, 3217, 3221, 3225, 3229, 3233, 3237, 3241, 3244, 3248, 3252, 3256, 3260, 3264, 3267, 3271, 3275, 3279, 3282, 3286, 3290, 3294, 3297, 3301, 3305, 3309, 3312, 3316, 3320, 3323, 3327, 3331, 3334, 3338, 3342, 3345, 3349, 3352, 3356, 3360, 3363, 3367, 3370, 3374, 3378, 3381, 3385, 3388, 3392, 3395, 3399, 3402, 3406, 3409, 3413, 3416, 3420, 3423, 3426, 3430, 3433, 3437, 3440, 3444, 3447, 3450, 3454, 3457, 3461, 3464, 3467, 3471, 3474, 3477, 3481, 3484, 3487, 3490, 3494, 3497, 3500, 3504, 3507, 3510, 3513, 3516, 3520, 3523, 3526, 3529, 3532, 3536, 3539, 3542, 3545, 3548, 3551, 3555, 3558, 3561, 3564, 3567, 3570, 3573, 3576, 3579, 3582, 3585, 3588, 3591, 3594, 3597, 3600, 3603, 3606, 3609, 3612, 3615, 3618, 3621, 3624, 3627, 3630, 3633, 3636, 3639, 3642, 3644, 3647, 3650, 3653, 3656, 3659, 3661, 3664, 3667, 3670, 3673, 3675, 3678, 3681, 3684, 3686, 3689, 3692, 3695, 3697, 3700, 3703, 3705, 3708, 3711, 3713, 3716, 3719, 3721, 3724, 3727, 3729, 3732, 3734, 3737, 3739, 3742, 3745, 3747, 3750, 3752, 3755, 3757, 3760, 3762, 3765, 3767, 3770, 3772, 3775, 3777, 3779, 3782, 3784, 3787, 3789, 3791, 3794, 3796, 3798, 3801, 3803, 3805, 3808, 3810, 3812, 3815, 3817, 3819, 3822, 3824, 3826, 3828, 3831, 3833, 3835, 3837, 3839, 3842, 3844, 3846, 3848, 3850, 3852, 3854, 3857, 3859, 3861, 3863, 3865, 3867, 3869, 3871, 3873, 3875, 3877, 3879, 3881, 3883, 3885, 3887, 3889, 3891, 3893, 3895, 3897, 3899, 3901, 3903, 3905, 3907, 3909, 3910, 3912, 3914, 3916, 3918, 3920, 3921, 3923, 3925, 3927, 3929, 3930, 3932, 3934, 3936, 3937, 3939, 3941, 3943, 3944, 3946, 3948, 3949, 3951, 3953, 3954, 3956, 3958, 3959, 3961, 3962, 3964, 3965, 3967, 3969, 3970, 3972, 3973, 3975, 3976, 3978, 3979, 3981, 3982, 3984, 3985, 3987, 3988, 3989, 3991, 3992, 3994, 3995, 3996, 3998, 3999, 4001, 4002, 4003, 4005, 4006, 4007, 4008, 4010, 4011, 4012, 4014, 4015, 4016, 4017, 4019, 4020, 4021, 4022, 4023, 4024, 4026, 4027, 4028, 4029, 4030, 4031, 4032, 4034, 4035, 4036, 4037, 4038, 4039, 4040, 4041, 4042, 4043, 4044, 4045, 4046, 4047, 4048, 4049, 4050, 4051, 4052, 4053, 4053, 4054, 4055, 4056, 4057, 4058, 4059, 4060, 4060, 4061, 4062, 4063, 4064, 4064, 4065, 4066, 4067, 4067, 4068, 4069, 4070, 4070, 4071, 4072, 4072, 4073, 4074, 4074, 4075, 4076, 4076, 4077, 4077, 4078, 4079, 4079, 4080, 4080, 4081, 4081, 4082, 4082, 4083, 4083, 4084, 4084, 4085, 4085, 4086, 4086, 4087, 4087, 4088, 4088, 4088, 4089, 4089, 4089, 4090, 4090, 4090, 4091, 4091, 4091, 4092, 4092, 4092, 4092, 4093, 4093, 4093, 4093, 4094, 4094, 4094, 4094, 4094, 4095, 4095, 4095, 4095, 4095, 4095, 4095, 4096, 4096, 4096, 4096, 4096, 4096, 4096, 4096, 4096, 4096, 4096};

jint wrapAdd3(jint a, jint b, jint c) {
    return static_cast<jint>(static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b) + static_cast<std::uint32_t>(c));
}
jint wrapMul(jint a, jint b) { return static_cast<jint>(static_cast<std::uint32_t>(a) * static_cast<std::uint32_t>(b)); }

// floor(sqrt(v)) for v >= 0 (the oracle's Util3D.isqrt)
std::int64_t isqrt(std::int64_t v) {
    if (v <= 0) return 0;
    std::int64_t r = static_cast<std::int64_t>(std::sqrt(static_cast<double>(v)));
    while (r > 0 && r * r > v) r--;
    while ((r + 1) * (r + 1) <= v) r++;
    return r;
}

std::vector<std::uint8_t> bytesOf(const Arr<jbyte>& b) {
    if (b == nullptr) throwNullPointer();
    const auto* p = reinterpret_cast<const std::uint8_t*>(b.raw());
    return std::vector<std::uint8_t>(p, p + b.length());
}

// J2PK_DUMP3D=DIR: every model, animation and texture the game loads is saved there (as the oracle's
// -Doracle.dump3d), to compare the two sides' data.
void dump(const char* kind, const std::vector<std::uint8_t>& data) {
    static int n = 0;
    const char* dir = std::getenv("J2PK_DUMP3D");
    if (dir == nullptr || *dir == 0) return;
    char name[64];
    std::snprintf(name, sizeof name, "/%04d.%s", n++, kind);
    if (std::FILE* f = std::fopen((std::string(dir) + name).c_str(), "wb")) {
        std::fwrite(data.data(), 1, data.size(), f);
        std::fclose(f);
    }
}

Arr<jbyte> resourceBytes(const Ref<String>& name) {
    if (name == nullptr) throwNullPointer();
    std::string path = jutf8(name);
    if (!path.empty() && path[0] == '/') path.erase(0, 1);
    std::vector<std::uint8_t> data;
    if (!hostReadResource(path, data)) throwJava("java.io.IOException", "missing resource " + path);
    Arr<jbyte> a = Arr<jbyte>::make(static_cast<jint>(data.size()));
    if (!data.empty()) std::memcpy(a.raw(), data.data(), data.size());
    return a;
}

int u16(const std::vector<std::uint8_t>& b, std::size_t o) { return b[o] | (b[o + 1] << 8); }
} // namespace

// ---------------------------------------------------------------- Util3D

jint Util3D::sin(jint a) {
    a &= 4095;
    if (a < 1024) return kSin[a];
    if (a < 2048) return kSin[2048 - a];
    if (a < 3072) return -kSin[a - 2048];
    return -kSin[4096 - a];
}
jint Util3D::cos(jint a) { return sin(a + 1024); }
jint Util3D::sqrt(jint x) { return x <= 0 ? 0 : static_cast<jint>(isqrt(x)); }

// ---------------------------------------------------------------- Vector3D

Vector3D::Vector3D(const Ref<Vector3D>& v) { set(v); }
void Vector3D::set(const Ref<Vector3D>& v) {
    if (v == nullptr) throwNullPointer();
    x = v->x; y = v->y; z = v->z;
}
void Vector3D::unit() {
    const std::int64_t len = isqrt(static_cast<std::int64_t>(x) * x + static_cast<std::int64_t>(y) * y + static_cast<std::int64_t>(z) * z);
    if (len == 0) return;
    x = static_cast<jint>((static_cast<std::int64_t>(x) * 4096) / len);
    y = static_cast<jint>((static_cast<std::int64_t>(y) * 4096) / len);
    z = static_cast<jint>((static_cast<std::int64_t>(z) * 4096) / len);
}
jint Vector3D::innerProduct(const Ref<Vector3D>& v) { return innerProduct(Ref<Vector3D>(this), v); }
jint Vector3D::innerProduct(const Ref<Vector3D>& a, const Ref<Vector3D>& b) {
    if (a == nullptr || b == nullptr) throwNullPointer();
    return wrapAdd3(wrapMul(a->x, b->x), wrapMul(a->y, b->y), wrapMul(a->z, b->z));
}
void Vector3D::outerProduct(const Ref<Vector3D>& v) {
    if (v == nullptr) throwNullPointer();
    const jint nx = static_cast<jint>((static_cast<std::int64_t>(y) * v->z - static_cast<std::int64_t>(z) * v->y) >> 12);
    const jint ny = static_cast<jint>((static_cast<std::int64_t>(z) * v->x - static_cast<std::int64_t>(x) * v->z) >> 12);
    const jint nz = static_cast<jint>((static_cast<std::int64_t>(x) * v->y - static_cast<std::int64_t>(y) * v->x) >> 12);
    x = nx; y = ny; z = nz;
}
Ref<Vector3D> Vector3D::outerProduct(const Ref<Vector3D>& a, const Ref<Vector3D>& b) {
    Ref<Vector3D> r = jnew<Vector3D>(a);
    r->outerProduct(b);
    return r;
}

// ---------------------------------------------------------------- AffineTrans

void AffineTrans::set(const Ref<AffineTrans>& a) {
    if (a == nullptr) throwNullPointer();
    set(a->m00, a->m01, a->m02, a->m03, a->m10, a->m11, a->m12, a->m13, a->m20, a->m21, a->m22, a->m23);
}
void AffineTrans::set(const Arr<jint>& a, jint o) {
    set(a[o], a[o + 1], a[o + 2], a[o + 3], a[o + 4], a[o + 5], a[o + 6], a[o + 7], a[o + 8], a[o + 9], a[o + 10], a[o + 11]);
}
void AffineTrans::set(const Arr<Arr<jint>>& a) {
    set(a[0][0], a[0][1], a[0][2], a[0][3], a[1][0], a[1][1], a[1][2], a[1][3], a[2][0], a[2][1], a[2][2], a[2][3]);
}
void AffineTrans::set(jint a00, jint a01, jint a02, jint a03, jint a10, jint a11, jint a12, jint a13, jint a20, jint a21, jint a22, jint a23) {
    m00 = a00; m01 = a01; m02 = a02; m03 = a03;
    m10 = a10; m11 = a11; m12 = a12; m13 = a13;
    m20 = a20; m21 = a21; m22 = a22; m23 = a23;
}
void AffineTrans::get(const Arr<jint>& a, jint o) {
    a[o] = m00; a[o + 1] = m01; a[o + 2] = m02; a[o + 3] = m03; a[o + 4] = m10; a[o + 5] = m11;
    a[o + 6] = m12; a[o + 7] = m13; a[o + 8] = m20; a[o + 9] = m21; a[o + 10] = m22; a[o + 11] = m23;
}
void AffineTrans::setElement(jint row, jint column, jint value) {
    if (row < 0 || row > 2 || column < 0 || column > 3) throwJava("java.lang.IllegalArgumentException", "");
    jint* m[12] = {&m00, &m01, &m02, &m03, &m10, &m11, &m12, &m13, &m20, &m21, &m22, &m23};
    *m[row * 4 + column] = value;
}
jint AffineTrans::getElement(jint row, jint column) {
    if (row < 0 || row > 2 || column < 0 || column > 3) throwJava("java.lang.IllegalArgumentException", "");
    const jint m[12] = {m00, m01, m02, m03, m10, m11, m12, m13, m20, m21, m22, m23};
    return m[row * 4 + column];
}
void AffineTrans::rotationX(jint r) { const jint s = Util3D::sin(r), c = Util3D::cos(r); set(4096, 0, 0, 0, 0, c, -s, 0, 0, s, c, 0); }
void AffineTrans::rotationY(jint r) { const jint s = Util3D::sin(r), c = Util3D::cos(r); set(c, 0, s, 0, 0, 4096, 0, 0, -s, 0, c, 0); }
void AffineTrans::rotationZ(jint r) { const jint s = Util3D::sin(r), c = Util3D::cos(r); set(c, -s, 0, 0, s, c, 0, 0, 0, 0, 4096, 0); }
void AffineTrans::rotationV(const Ref<Vector3D>& v, jint r) {
    if (v == nullptr) throwNullPointer();
    const std::int64_t s = Util3D::sin(r), c = Util3D::cos(r), t = 4096 - c, x = v->x, y = v->y, z = v->z;
    set(static_cast<jint>(((x * x >> 12) * t >> 12) + c), static_cast<jint>(((x * y >> 12) * t >> 12) - (z * s >> 12)),
        static_cast<jint>(((x * z >> 12) * t >> 12) + (y * s >> 12)), 0,
        static_cast<jint>(((x * y >> 12) * t >> 12) + (z * s >> 12)), static_cast<jint>(((y * y >> 12) * t >> 12) + c),
        static_cast<jint>(((y * z >> 12) * t >> 12) - (x * s >> 12)), 0,
        static_cast<jint>(((x * z >> 12) * t >> 12) - (y * s >> 12)), static_cast<jint>(((y * z >> 12) * t >> 12) + (x * s >> 12)),
        static_cast<jint>(((z * z >> 12) * t >> 12) + c), 0);
}
void AffineTrans::setViewTrans(const Ref<Vector3D>& position, const Ref<Vector3D>& look, const Ref<Vector3D>& up) {
    if (position == nullptr || look == nullptr || up == nullptr) throwNullPointer();
    Ref<Vector3D> z = jnew<Vector3D>(look);
    z->unit();
    Ref<Vector3D> x = Vector3D::outerProduct(z, up);
    x->unit();
    Ref<Vector3D> y = Vector3D::outerProduct(z, x);
    y->unit();
    set(x->x, x->y, x->z, 0, y->x, y->y, y->z, 0, z->x, z->y, z->z, 0);
    const std::int64_t px = position->x, py = position->y, pz = position->z;
    m03 = static_cast<jint>((-(x->x * px + x->y * py + x->z * pz)) >> 12);
    m13 = static_cast<jint>((-(y->x * px + y->y * py + y->z * pz)) >> 12);
    m23 = static_cast<jint>((-(z->x * px + z->y * py + z->z * pz)) >> 12);
}
void AffineTrans::multiply(const Ref<AffineTrans>& a1, const Ref<AffineTrans>& a2) {
    if (a1 == nullptr || a2 == nullptr) throwNullPointer();
    const std::int64_t a00 = a1->m00, a01 = a1->m01, a02 = a1->m02, a03 = a1->m03, a10 = a1->m10, a11 = a1->m11, a12 = a1->m12,
                       a13 = a1->m13, a20 = a1->m20, a21 = a1->m21, a22 = a1->m22, a23 = a1->m23;
    const std::int64_t b00 = a2->m00, b01 = a2->m01, b02 = a2->m02, b03 = a2->m03, b10 = a2->m10, b11 = a2->m11, b12 = a2->m12,
                       b13 = a2->m13, b20 = a2->m20, b21 = a2->m21, b22 = a2->m22, b23 = a2->m23;
    set(static_cast<jint>((a00 * b00 + a01 * b10 + a02 * b20) >> 12), static_cast<jint>((a00 * b01 + a01 * b11 + a02 * b21) >> 12),
        static_cast<jint>((a00 * b02 + a01 * b12 + a02 * b22) >> 12), static_cast<jint>(((a00 * b03 + a01 * b13 + a02 * b23) >> 12) + a03),
        static_cast<jint>((a10 * b00 + a11 * b10 + a12 * b20) >> 12), static_cast<jint>((a10 * b01 + a11 * b11 + a12 * b21) >> 12),
        static_cast<jint>((a10 * b02 + a11 * b12 + a12 * b22) >> 12), static_cast<jint>(((a10 * b03 + a11 * b13 + a12 * b23) >> 12) + a13),
        static_cast<jint>((a20 * b00 + a21 * b10 + a22 * b20) >> 12), static_cast<jint>((a20 * b01 + a21 * b11 + a22 * b21) >> 12),
        static_cast<jint>((a20 * b02 + a21 * b12 + a22 * b22) >> 12), static_cast<jint>(((a20 * b03 + a21 * b13 + a22 * b23) >> 12) + a23));
}
void AffineTrans::multiply(const Ref<AffineTrans>& a) { multiply(Ref<AffineTrans>(this), a); }
Ref<Vector3D> AffineTrans::transform(const Ref<Vector3D>& v) {
    if (v == nullptr) throwNullPointer();
    const std::int64_t x = v->x, y = v->y, z = v->z;
    return jnew<Vector3D>(static_cast<jint>(((m00 * x + m01 * y + m02 * z) >> 12) + m03),
                          static_cast<jint>(((m10 * x + m11 * y + m12 * z) >> 12) + m13),
                          static_cast<jint>(((m20 * x + m21 * y + m22 * z) >> 12) + m23));
}
void AffineTrans::transPoint(const Arr<jint>& src, jint srcOffset, const Arr<jint>& dst, jint dstOffset, jint count) {
    for (jint i = 0; i < count; ++i) {
        Ref<Vector3D> r = transform(jnew<Vector3D>(src[srcOffset + i * 3], src[srcOffset + i * 3 + 1], src[srcOffset + i * 3 + 2]));
        dst[dstOffset + i * 3] = r->x;
        dst[dstOffset + i * 3 + 1] = r->y;
        dst[dstOffset + i * 3 + 2] = r->z;
    }
}

// ---------------------------------------------------------------- data

ActionTable::ActionTable(const Arr<jbyte>& b) {
    // the frame counts come from the walk the oracle's ActionTable.walk makes (micro3d_render.cpp)
    const std::vector<std::uint8_t> d = bytesOf(b);
    dump("mtra", d);
    motion = parseMotion(d, frames);
}
ActionTable::ActionTable(const Ref<String>& name) : ActionTable(resourceBytes(name)) {}
jint ActionTable::getNumFrame(jint action) {
    if (action < 0 || action >= static_cast<jint>(frames.size())) throwJava("java.lang.IllegalArgumentException", "");
    return frames[static_cast<std::size_t>(action)] << 16;
}

Texture::Texture(const Arr<jbyte>& b, jboolean isForModel) : forModel(isForModel) {
    const std::vector<std::uint8_t> d = bytesOf(b);
    dump("bmp", d);
    decodeTexture(*this, d);
}
Texture::Texture(const Ref<String>& name, jboolean isForModel) : Texture(resourceBytes(name), isForModel) {}

Figure::Figure(const Arr<jbyte>& b) {
    const std::vector<std::uint8_t> d = bytesOf(b);
    dump("mbac", d);
    if (d.size() < 4 || d[0] != 'M' || d[1] != 'B') throwJava("java.lang.IllegalArgumentException", "not an MBAC file");
    model = parseModel(d);
    patternCount = d.size() >= 26 && d[2] >= 4 ? u16(d, 22) : 0;
}
Figure::Figure(const Ref<String>& name) : Figure(resourceBytes(name)) {}
void Figure::setPosture(const Ref<ActionTable>& a, jint actionIndex, jint frameValue) {
    if (a == nullptr) throwNullPointer();
    if (actionIndex < 0 || actionIndex >= a->getNumActions()) throwJava("java.lang.IllegalArgumentException", "");
    act = a;
    action = actionIndex;
    frame = frameValue;
}
Ref<Texture> Figure::getTexture() { return textures == nullptr ? nullptr : textures[selected]; }
void Figure::setTexture(const Ref<Texture>& t) {
    if (t == nullptr) throwNullPointer();
    textures = Arr<Ref<Texture>>::of({t});
    selected = 0;
}
void Figure::setTexture(const Arr<Ref<Texture>>& t) {
    if (t == nullptr) throwNullPointer();
    textures = t;
    selected = 0;
}
void Figure::selectTexture(jint index) {
    if (textures == nullptr || index < 0 || index >= textures.length()) throwJava("java.lang.IllegalArgumentException", "");
    selected = index;
}
jint Figure::getNumPattern() { return patternCount; }

void FigureLayout::setAffineTrans(const Ref<AffineTrans>& t) {
    trans = t == nullptr ? Arr<Ref<AffineTrans>>() : Arr<Ref<AffineTrans>>::of({t});
    selected = 0;
}
void FigureLayout::setAffineTransArray(const Arr<Ref<AffineTrans>>& t) {
    if (t == nullptr) throwNullPointer();
    trans = t;
    selected = 0;
}
void FigureLayout::selectAffineTrans(jint index) {
    if (trans == nullptr || index < 0 || index >= trans.length()) throwJava("java.lang.IllegalArgumentException", "");
    selected = index;
}

Light::Light(const Ref<Vector3D>& dir, jint d, jint a) : dirIntensity(d), ambIntensity(a) {
    if (dir == nullptr) throwNullPointer();
    direction = dir;
}
void Light::setDirection(const Ref<Vector3D>& v) {
    if (v == nullptr) throwNullPointer();
    direction = v;
}

void Effect3D::setShading(jint s) {
    if (s != NORMAL_SHADING && s != TOON_SHADING) throwJava("java.lang.IllegalArgumentException", "");
    shading = s;
}

// ---------------------------------------------------------------- Graphics3D (argument checks as the oracle's)

void Graphics3D::bind(const Ref<Graphics>& g) {
    if (g == nullptr) throwNullPointer();
    if (target != nullptr) throwJava("java.lang.IllegalStateException", "already bound");
    target = g;
    beginFrame(*this);
}
void Graphics3D::release(const Ref<Graphics>& g) {
    if (g == nullptr) throwNullPointer();
    target = nullptr;
    pending.reset();
}
void Graphics3D::flush() {
    if (target == nullptr) throwJava("java.lang.IllegalStateException", "not bound");
    drawPending(*this);
}
void Graphics3D::renderFigure(const Ref<Figure>& figure, jint x, jint y, const Ref<FigureLayout>& layout, const Ref<Effect3D>& effect) {
    if (figure == nullptr || layout == nullptr || effect == nullptr) throwNullPointer();
    if (target == nullptr) throwJava("java.lang.IllegalStateException", "not bound");
    queueFigure(*this, *figure.get(), x, y, *layout.get(), *effect.get());
}
void Graphics3D::renderPrimitives(const Ref<Texture>& texture, jint x, jint y, const Ref<FigureLayout>& layout, const Ref<Effect3D>& effect,
                                  jint command, jint numPrimitives, const Arr<jint>& vertexCoords, const Arr<jint>& normals,
                                  const Arr<jint>& textureCoords, const Arr<jint>& colors) {
    if (layout == nullptr || effect == nullptr || vertexCoords == nullptr) throwNullPointer();
    if (target == nullptr) throwJava("java.lang.IllegalStateException", "not bound");
    queuePrimitives(*this, texture, x, y, *layout.get(), *effect.get(), command, numPrimitives, vertexCoords, normals, textureCoords, colors);
}
void Graphics3D::drawCommandList(const Arr<Ref<Texture>>&, jint, jint, const Ref<FigureLayout>& layout, const Ref<Effect3D>& effect,
                                 const Arr<jint>& commandlist) {
    if (layout == nullptr || effect == nullptr || commandlist == nullptr) throwNullPointer();
}
void Graphics3D::drawCommandList(const Ref<Texture>& texture, jint x, jint y, const Ref<FigureLayout>& layout, const Ref<Effect3D>& effect,
                                 const Arr<jint>& commandlist) {
    drawCommandList(texture == nullptr ? Arr<Ref<Texture>>() : Arr<Ref<Texture>>::of({texture}), x, y, layout, effect, commandlist);
}

} // namespace micro3d
} // namespace j2me
