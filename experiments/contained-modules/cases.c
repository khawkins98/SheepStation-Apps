/* The test module: one export per trap, next to a boundary case that must work.
 *
 * Every export takes two 32-bit integers and returns one, so a single table
 * (cases.txt) can drive Node, a native host build and a Mac OS 9 guest.
 * Floating-point inputs arrive as bit patterns and 64-bit results are folded.
 * Built for wasm32 only; the __builtin_wasm_* forms select the exact trapping
 * instruction instead of the checked sequence that C would otherwise emit. */
typedef unsigned char u8;
typedef unsigned int u32;
typedef int i32;
typedef unsigned long long u64;
typedef long long i64;
typedef unsigned short __attribute__((aligned(1))) u16u;
typedef u32 __attribute__((aligned(1))) u32u;
typedef u64 __attribute__((aligned(1))) u64u;
typedef double __attribute__((aligned(1))) f64u;

#define EXPORT(name) __attribute__((export_name(#name), noinline)) u32 name
#define FOLD(v) ((u32)((v) ^ ((v) >> 32)))
#define F32(bits) (((union { u32 i; float f; }){.i = (bits)}).f)
#define F64(hi, lo) (((union { u64 i; double f; }){.i = ((u64)(hi) << 32) | (lo)}).f)

/* Loads and stores. The scalar store cases read back what they wrote. */
EXPORT(load8)(u32 a, u32 b) { return *(volatile u8 *)a + b; }
EXPORT(load16)(u32 a, u32 b) { return *(volatile u16u *)a + b; }
EXPORT(load32)(u32 a, u32 b) { return *(volatile u32u *)a + b; }
EXPORT(load64)(u32 a, u32 b) { u64 v = *(volatile u64u *)a; return FOLD(v) + b; }
EXPORT(loadf64)(u32 a, u32 b) { return (*(volatile f64u *)a > 0.5) + b; }
EXPORT(store8)(u32 a, u32 v) { *(volatile u8 *)a = (u8)v; return *(volatile u8 *)a; }
EXPORT(store16)(u32 a, u32 v) { *(volatile u16u *)a = (unsigned short)v; return *(volatile u8 *)a; }
EXPORT(store32)(u32 a, u32 v) { *(volatile u32u *)a = v; return *(volatile u8 *)a; }
EXPORT(store64)(u32 a, u32 v) {
    *(volatile u64u *)a = ((u64)v << 32) | 0x11223344u;
    return *(volatile u8 *)a;
}
EXPORT(storef64)(u32 a, u32 v) { *(volatile f64u *)a = v; return *(volatile u8 *)(a + 7); }

/* The constant part becomes the instruction's own offset. Adding it to the
 * address in 32 bits would wrap to a small, valid address. */
struct near { u8 pad[0x10000]; u32 x; };
struct far { u8 pad[0x7ffffff0]; u32 x; };
EXPORT(loadnear)(u32 a, u32 b) { return ((volatile struct near *)a)->x + b; }
EXPORT(loadfar)(u32 a, u32 b) { return ((volatile struct far *)a)->x + b; }
EXPORT(storefar)(u32 a, u32 v) { ((volatile struct far *)a)->x = v; return v; }

EXPORT(copy)(u32 to, u32 n) { __builtin_memmove((void *)to, (void *)0x10000, n); return n; }
EXPORT(fill)(u32 to, u32 n) { __builtin_memset((void *)to, 0x5a, n); return n; }

/* Integer and conversion traps. PowerPC raises none of these in hardware. */
EXPORT(divs)(u32 a, u32 b) { return (u32)((i32)a / (i32)b); }
EXPORT(divu)(u32 a, u32 b) { return a / b; }
EXPORT(rems)(u32 a, u32 b) { return (u32)((i32)a % (i32)b); }
EXPORT(remu)(u32 a, u32 b) { return a % b; }
/* 64-bit forms: a is the high word of the dividend, b is sign-extended. */
EXPORT(divs64)(u32 a, u32 b) { u64 v = (u64)((i64)((u64)a << 32) / (i64)(i32)b); return FOLD(v); }
EXPORT(rems64)(u32 a, u32 b) { u64 v = (u64)((i64)((u64)a << 32) % (i64)(i32)b); return FOLD(v); }
EXPORT(divu64)(u32 a, u32 b) { u64 v = ((u64)a << 32) / b; return FOLD(v); }

EXPORT(tos32f32)(u32 a, u32 b) { (void)b; return (u32)__builtin_wasm_trunc_s_i32_f32(F32(a)); }
EXPORT(tou32f32)(u32 a, u32 b) { (void)b; return (u32)__builtin_wasm_trunc_u_i32_f32(F32(a)); }
EXPORT(tos32f64)(u32 a, u32 b) { return (u32)__builtin_wasm_trunc_s_i32_f64(F64(a, b)); }
EXPORT(tou32f64)(u32 a, u32 b) { return (u32)__builtin_wasm_trunc_u_i32_f64(F64(a, b)); }
EXPORT(tos64f32)(u32 a, u32 b) { (void)b; u64 v = (u64)__builtin_wasm_trunc_s_i64_f32(F32(a)); return FOLD(v); }
EXPORT(tou64f64)(u32 a, u32 b) { u64 v = (u64)__builtin_wasm_trunc_u_i64_f64(F64(a, b)); return FOLD(v); }

EXPORT(stop)(u32 a, u32 b) { if (a == b) __builtin_trap(); return a; }

/* Indirect calls. slot() exposes the table index the linker chose. */
typedef u32 (*unary)(u32);
static __attribute__((noinline)) u32 triple(u32 x) { return x * 3u + 1u; }
static __attribute__((noinline)) double halve(double x) { return x / 2; }
EXPORT(slot)(u32 which, u32 b) { return (which ? (u32)&halve : (u32)&triple) + b; }
EXPORT(indirect)(u32 index, u32 x) { return ((unary)index)(x); }

/* Memory growth. A refused request returns -1; it does not trap. */
EXPORT(grow)(u32 pages, u32 b) { return (u32)__builtin_wasm_memory_grow(0, pages) + b; }
EXPORT(growtouch)(u32 pages, u32 a) {
    /* The first load lets a translator cache base and size across the grow. */
    u32 before = *(volatile u32 *)0x10000;
    (void)__builtin_wasm_memory_grow(0, pages);
    u32 fresh = *(volatile u32u *)a;
    *(volatile u32u *)a = 0x01020304u;
    return *(volatile u8 *)a + fresh + (before & 0u);
}

/* Recursion that no compiler may turn into a loop: the volatile local keeps
 * each frame, and the result is still needed after the inner call. */
static __attribute__((noinline)) u32 pong(u32 n, u32 x);
EXPORT(recurse)(u32 n, u32 x) { return n ? (recurse(n - 1u, x ^ n) * 5u) ^ n : x; }
EXPORT(ping)(u32 n, u32 x) { return n ? (pong(n - 1u, x + n) * 7u) ^ x : x; }
static u32 pong(u32 n, u32 x) { return n ? (ping(n - 1u, x ^ 9u) * 3u) + n : x; }
EXPORT(shadow)(u32 n, u32 x) {
    volatile u8 frame[256];
    frame[n & 255u] = (u8)x;
    return n ? shadow(n - 1u, x + 1u) + frame[n & 255u] : x;
}

/* Many tiny calls: the worst case for a check at every function entry. */
EXPORT(calls)(u32 n, u32 x) { return n < 2u ? n + x : calls(n - 1u, x) + calls(n - 2u, x); }

/* Correct work, used after every failure. Integer only, so all targets agree. */
static u8 pixels[64 * 64], blurred[64 * 64];
EXPORT(work)(u32 seed, u32 rounds) {
    u32 i, r, s = seed | 1u, h = 0x811c9dc5u;
    for (i = 0; i < sizeof pixels; i++) {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        pixels[i] = (u8)s;
    }
    for (r = 0; r < rounds; r++) {
        for (i = 65; i < sizeof pixels - 65; i++)
            blurred[i] = (u8)((pixels[i] * 4u + pixels[i - 1] + pixels[i + 1] +
                               pixels[i - 64] + pixels[i + 64]) >> 3);
        for (i = 65; i < sizeof pixels - 65; i++)
            pixels[i] = blurred[i];
    }
    for (i = 0; i < sizeof pixels; i++)
        h = (h ^ pixels[i]) * 0x01000193u;
    return h;
}

/* A request the app must answer while the module waits. The app doubles it. */
__attribute__((import_module("env"), import_name("ask"))) u32 ask(u32 value);
EXPORT(service)(u32 n, u32 x) {
    u32 i, sum = 0;
    for (i = 0; i < n; i++) sum += ask(x + i);
    return sum;
}

/* A document edit that can fail halfway. The app copies text in and, only on
 * success, copies the result out. divisor == 0 fails after half the bytes. */
static u8 document[4096];
EXPORT(docaddress)(u32 a, u32 b) { return (u32)document + a + b; }
EXPORT(edit)(u32 n, u32 divisor) {
    u32 i;
    for (i = 0; i < n; i++) {
        document[i] ^= 0x20u;
        if (i == n / 2u) document[i] ^= (u8)(256u / divisor);
    }
    return n;
}

/* Never returns and never calls the host. Only a loop check can stop it. */
EXPORT(forever)(u32 a, u32 b) {
    for (;;) *(volatile u32 *)0x10000 = a += b;
}
