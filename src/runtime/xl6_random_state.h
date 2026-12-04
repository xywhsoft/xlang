#ifndef XL6_RANDOM_STATE_H
#define XL6_RANDOM_STATE_H
/* Private owned state shared by reached RNG adapters and resident cleanup.
 * xrng is inline state; owner is a thread ID, not a retained language thread. */
typedef struct xlir_random_state { xrng rng; uint64_t owner; } xlir_random_state;
/* Generated private owners use the same lifecycle as boxed native handles.
 * Define the resident symbols directly so even non-inlining C compilers
 * need no extra call through the public allocator or destructor. */
#ifdef XL6_RANDOM_STATE_RESIDENT
#define XL6_RANDOM_STATE_API XL6_TEXT_API
#define XL6_RANDOM_STATE_FN(native, local) xl6_xrt_rng_##native
#else
#define XL6_RANDOM_STATE_API static inline
#define XL6_RANDOM_STATE_FN(native, local) xl6RandomState##local
void* xl6_xrt_rng_create(uint64_t seed, uint64_t stream);
void* xl6_xrt_rng_create_default(uint64_t seed);
void xl6_xrt_rng_destroy(void* handle);
#endif

XL6_RANDOM_STATE_API void* XL6_RANDOM_STATE_FN(create, Create)(uint64_t seed, uint64_t stream)
{
    if (stream >> 63u) {
        xrtSetErrorKind(XERR_RANGE);
        return NULL;
    }
    xlir_random_state* state = (xlir_random_state*)xrtMalloc(sizeof(*state));
    if (state == NULL) return NULL;
    state->owner = xrtThreadCurrentId();
    xrtRngSeed(&state->rng, seed, stream);
    return state;
}

XL6_RANDOM_STATE_API void* XL6_RANDOM_STATE_FN(create_default, CreateDefault)(uint64_t seed)
{
    return XL6_RANDOM_STATE_FN(create, Create)(seed, 1u);
}

XL6_RANDOM_STATE_API void XL6_RANDOM_STATE_FN(destroy, Destroy)(void* handle)
{
    if (handle != NULL) {
        xrtSecureZero(handle, sizeof(xlir_random_state));
        xrtFree(handle);
    }
}

#undef XL6_RANDOM_STATE_FN
#undef XL6_RANDOM_STATE_API
#endif
