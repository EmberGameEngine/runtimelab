/*
 * libatomic for the PSP (o32).
 *
 * The Allegrex has ll/sc for 32-bit words only, and pspdev's gcc does not use
 * them, so every __atomic_* and __sync_* library call lands here. The PSP has
 * one core and threads only switch on interrupts or blocking syscalls, so
 * masking interrupts (mfic/mtic, the same sequence as pspSdkDisableInterrupts)
 * makes each operation atomic. Spinlocks would deadlock: a higher priority
 * thread spinning on a lock never lets the owner run.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define NOPS20 "nop\nnop\nnop\nnop\nnop\nnop\nnop\nnop\nnop\nnop\n" \
               "nop\nnop\nnop\nnop\nnop\nnop\nnop\nnop\nnop\nnop\n"

static inline unsigned intr_off(void)
{
	unsigned state;
	__asm__ volatile(".set push\n.set noreorder\nmfic %0, $0\nmtic $0, $0\n" NOPS20 "nop\n.set pop"
			 : "=r"(state) : : "memory");
	return state;
}

static inline void intr_restore(unsigned state)
{
	__asm__ volatile(".set push\n.set noreorder\nmtic %0, $0\n" NOPS20 "nop\n.set pop"
			 : : "r"(state) : "memory");
}

#define LOCKED(expr) ({ unsigned s_ = intr_off(); __typeof__(expr) r_ = (expr); intr_restore(s_); r_; })

#define SIZED(N, T)                                                                                     \
	T load_##N(const volatile T *p, int m) __asm__("__atomic_load_" #N);                            \
	T load_##N(const volatile T *p, int m) { (void)m; return LOCKED(*p); }                          \
	void store_##N(volatile T *p, T v, int m) __asm__("__atomic_store_" #N);                         \
	void store_##N(volatile T *p, T v, int m) { (void)m; unsigned s = intr_off(); *p = v; intr_restore(s); } \
	T xchg_##N(volatile T *p, T v, int m) __asm__("__atomic_exchange_" #N);                          \
	T xchg_##N(volatile T *p, T v, int m)                                                           \
	{                                                                                               \
		(void)m;                                                                                \
		unsigned s = intr_off();                                                                \
		T old = *p;                                                                             \
		*p = v;                                                                                 \
		intr_restore(s);                                                                        \
		return old;                                                                             \
	}                                                                                               \
	bool cas_##N(volatile T *p, T *e, T d, int sm, int fm) __asm__("__atomic_compare_exchange_" #N); \
	bool cas_##N(volatile T *p, T *e, T d, int sm, int fm)                                          \
	{                                                                                               \
		(void)sm, (void)fm;                                                                     \
		unsigned s = intr_off();                                                                \
		T old = *p;                                                                             \
		bool ok = old == *e;                                                                    \
		if (ok)                                                                                 \
			*p = d;                                                                         \
		else                                                                                    \
			*e = old;                                                                       \
		intr_restore(s);                                                                        \
		return ok;                                                                              \
	}                                                                                               \
	T sval_##N(volatile T *p, T o, T d) __asm__("__sync_val_compare_and_swap_" #N);                 \
	T sval_##N(volatile T *p, T o, T d)                                                             \
	{                                                                                               \
		unsigned s = intr_off();                                                                \
		T old = *p;                                                                             \
		if (old == o)                                                                           \
			*p = d;                                                                         \
		intr_restore(s);                                                                        \
		return old;                                                                             \
	}                                                                                               \
	bool sbool_##N(volatile T *p, T o, T d) __asm__("__sync_bool_compare_and_swap_" #N);            \
	bool sbool_##N(volatile T *p, T o, T d) { return sval_##N(p, o, d) == o; }                      \
	T slock_##N(volatile T *p, T v) __asm__("__sync_lock_test_and_set_" #N);                        \
	T slock_##N(volatile T *p, T v) { return xchg_##N(p, v, 0); }                                   \
	void srel_##N(volatile T *p) __asm__("__sync_lock_release_" #N);                                \
	void srel_##N(volatile T *p) { store_##N(p, 0, 0); }                                            \
	OP(N, T, add, old + v)                                                                          \
	OP(N, T, sub, old - v)                                                                          \
	OP(N, T, and, old & v)                                                                          \
	OP(N, T, or, old | v)                                                                           \
	OP(N, T, xor, old ^ v)                                                                          \
	OP(N, T, nand, ~(old & v))

#define OP(N, T, name, expr)                                                                            \
	static inline T name##_##N(volatile T *p, T v, T *newp)                                         \
	{                                                                                               \
		unsigned s = intr_off();                                                                \
		T old = *p;                                                                             \
		*newp = (expr);                                                                         \
		*p = *newp;                                                                             \
		intr_restore(s);                                                                        \
		return old;                                                                             \
	}                                                                                               \
	T fetch_##name##_##N(volatile T *p, T v, int m) __asm__("__atomic_fetch_" #name "_" #N);        \
	T fetch_##name##_##N(volatile T *p, T v, int m) { T n; (void)m; return name##_##N(p, v, &n); }  \
	T name##_fetch_##N(volatile T *p, T v, int m) __asm__("__atomic_" #name "_fetch_" #N);          \
	T name##_fetch_##N(volatile T *p, T v, int m) { T n; (void)m; name##_##N(p, v, &n); return n; } \
	T sfetch_##name##_##N(volatile T *p, T v) __asm__("__sync_fetch_and_" #name "_" #N);            \
	T sfetch_##name##_##N(volatile T *p, T v) { T n; return name##_##N(p, v, &n); }                 \
	T s##name##_fetch_##N(volatile T *p, T v) __asm__("__sync_" #name "_and_fetch_" #N);            \
	T s##name##_fetch_##N(volatile T *p, T v) { T n; name##_##N(p, v, &n); return n; }

SIZED(1, uint8_t)
SIZED(2, uint16_t)
SIZED(4, uint32_t)
SIZED(8, uint64_t)

void gload(size_t n, const volatile void *src, void *dst, int m) __asm__("__atomic_load");
void gload(size_t n, const volatile void *src, void *dst, int m)
{
	(void)m;
	unsigned s = intr_off();
	memcpy(dst, (const void *)src, n);
	intr_restore(s);
}

void gstore(size_t n, volatile void *dst, void *src, int m) __asm__("__atomic_store");
void gstore(size_t n, volatile void *dst, void *src, int m)
{
	(void)m;
	unsigned s = intr_off();
	memcpy((void *)dst, src, n);
	intr_restore(s);
}

void gxchg(size_t n, volatile void *p, void *v, void *ret, int m) __asm__("__atomic_exchange");
void gxchg(size_t n, volatile void *p, void *v, void *ret, int m)
{
	(void)m;
	unsigned s = intr_off();
	memcpy(ret, (void *)p, n);
	memcpy((void *)p, v, n);
	intr_restore(s);
}

bool gcas(size_t n, volatile void *p, void *e, void *d, int sm, int fm) __asm__("__atomic_compare_exchange");
bool gcas(size_t n, volatile void *p, void *e, void *d, int sm, int fm)
{
	(void)sm, (void)fm;
	unsigned s = intr_off();
	bool ok = memcmp((void *)p, e, n) == 0;
	if (ok)
		memcpy((void *)p, d, n);
	else
		memcpy(e, (void *)p, n);
	intr_restore(s);
	return ok;
}

bool tas(volatile void *p, int m) __asm__("__atomic_test_and_set");
bool tas(volatile void *p, int m) { return xchg_1(p, 1, m) != 0; }

bool lockfree(size_t n, const volatile void *p) __asm__("__atomic_is_lock_free");
bool lockfree(size_t n, const volatile void *p) { (void)n, (void)p; return false; }

void sync_all(void) __asm__("__sync_synchronize");
void sync_all(void) { __asm__ volatile("sync" ::: "memory"); }
