#ifndef WEBSIX_WASM_H
#define WEBSIX_WASM_H

/* a WebAssembly engine for slices where JavaScriptCore has none (armv7): a decoder and validator that compile
   each function to a compact code array, and an interpreter over it. portable C99, no dependency, the
   embedder brings the JavaScript API. supported: the core of specification 2.0 without vectors, bulk memory,
   reference types, multiple results, mutable globals, several tables. refused with WEBSIX_WASM_UNSUPPORTED:
   simd, threads and atomics, exceptions, gc types, tail calls, memory64, multiple memories, extended constant
   expressions */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WEBSIX_WASM_OK = 0,
    /* the bytes are not a module: bad magic, truncated, a number that does not fit */
    WEBSIX_WASM_MALFORMED,
    /* a module that does not type check */
    WEBSIX_WASM_INVALID,
    WEBSIX_WASM_UNSUPPORTED,
    WEBSIX_WASM_TOO_LARGE,
    WEBSIX_WASM_NO_MEMORY,
    /* an import that is missing or of another type */
    WEBSIX_WASM_LINK_ERROR,
    /* the program trapped, the message of the call says how */
    WEBSIX_WASM_TRAP,
    /* a host function failed and the embedder keeps the reason: the call unwinds with this status */
    WEBSIX_WASM_HOST_ERROR,
    /* the interrupt hook of the context asked to stop: the call unwinds and the embedder decides what the program sees */
    WEBSIX_WASM_INTERRUPTED
} websix_wasm_status;

/* the values of a slot: i32 and f32 in the low 32 bits, i64 and f64 in all 64, a reference as a handle (0 is null) */
typedef uint64_t websix_wasm_slot;

enum {
    WEBSIX_WASM_I32 = 0x7f,
    WEBSIX_WASM_I64 = 0x7e,
    WEBSIX_WASM_F32 = 0x7d,
    WEBSIX_WASM_F64 = 0x7c,
    WEBSIX_WASM_FUNCREF = 0x70,
    WEBSIX_WASM_EXTERNREF = 0x6f
};

enum { WEBSIX_WASM_KIND_FUNCTION = 0, WEBSIX_WASM_KIND_TABLE = 1, WEBSIX_WASM_KIND_MEMORY = 2, WEBSIX_WASM_KIND_GLOBAL = 3 };

/* hard limits, all of them bounded so a hostile module cannot make the engine allocate without end */
#define WEBSIX_WASM_MAX_MODULE_BYTES (64u * 1024u * 1024u)
#define WEBSIX_WASM_MAX_PAGES 65536u
#define WEBSIX_WASM_MAX_TABLE_ELEMENTS 10000000u
#define WEBSIX_WASM_PAGE_SIZE 65536u
#define WEBSIX_WASM_MAX_RESULTS 16u
#define WEBSIX_WASM_MAX_PARAMS 1000u

typedef struct websix_wasm_module websix_wasm_module;
typedef struct websix_wasm_instance websix_wasm_instance;
typedef struct websix_wasm_memory websix_wasm_memory;
typedef struct websix_wasm_table websix_wasm_table;
typedef struct websix_wasm_global websix_wasm_global;
typedef struct websix_wasm_func websix_wasm_func;
typedef struct websix_wasm_context websix_wasm_context;

typedef struct {
    uint32_t nparams, nresults;
    const uint8_t *params;
    const uint8_t *results;
} websix_wasm_functype;

typedef struct {
    uint8_t kind;
    /* a function import: the type; a global: value type and mutable; a table: element type; limits for tables and memories */
    websix_wasm_functype function;
    uint8_t value_type;
    uint8_t mutable_global;
    uint32_t minimum;
    uint32_t maximum;
    uint8_t has_maximum;
} websix_wasm_externtype;

/* a module is immutable: decoded, validated and compiled once. objects are reference counted, release frees
   at zero */
websix_wasm_status websix_wasm_module_create(const uint8_t *bytes, size_t size, websix_wasm_module **out, char *error, size_t error_capacity);
/* the same decoding and validation without the module */
websix_wasm_status websix_wasm_validate(const uint8_t *bytes, size_t size, char *error, size_t error_capacity);
void websix_wasm_module_retain(websix_wasm_module *);
void websix_wasm_module_release(websix_wasm_module *);

uint32_t websix_wasm_module_import_count(const websix_wasm_module *);
/* the names are valid as long as the module is */
int websix_wasm_module_import(const websix_wasm_module *, uint32_t index, const char **module_name, const char **field_name, websix_wasm_externtype *type);
uint32_t websix_wasm_module_export_count(const websix_wasm_module *);
int websix_wasm_module_export(const websix_wasm_module *, uint32_t index, const char **name, websix_wasm_externtype *type);
/* the contents of the custom sections with this name, in order, 0 when there are no more */
int websix_wasm_module_custom_section(const websix_wasm_module *, const char *name, uint32_t index, const uint8_t **bytes, size_t *size);

/* the objects an instance shares with its embedder and with other instances */
websix_wasm_memory *websix_wasm_memory_create(uint32_t minimum, uint32_t maximum, int has_maximum);
void websix_wasm_memory_retain(websix_wasm_memory *);
void websix_wasm_memory_release(websix_wasm_memory *);
uint8_t *websix_wasm_memory_data(websix_wasm_memory *);
size_t websix_wasm_memory_size(const websix_wasm_memory *);
uint32_t websix_wasm_memory_pages(const websix_wasm_memory *);
/* counts the growths: a buffer the embedder made over the memory is stale when this changed */
uint32_t websix_wasm_memory_generation(const websix_wasm_memory *);
/* called just before a growth moves the bytes, from wasm or the embedder: drop views of the old bytes here,
   they are freed right after */
typedef void (*websix_wasm_memory_observer)(void *user);
/* one observer for a memory: destroy runs when the memory is freed, on whatever thread drops the last reference */
void websix_wasm_memory_set_observer(websix_wasm_memory *, websix_wasm_memory_observer before_grow, void (*destroy)(void *user), void *user);
void *websix_wasm_memory_observer_user(const websix_wasm_memory *);
/* returns the old size in pages, or -1 when the memory cannot grow */
int64_t websix_wasm_memory_grow(websix_wasm_memory *, uint32_t delta);

websix_wasm_table *websix_wasm_table_create(uint8_t element_type, uint32_t minimum, uint32_t maximum, int has_maximum, websix_wasm_slot initial);
void websix_wasm_table_retain(websix_wasm_table *);
void websix_wasm_table_release(websix_wasm_table *);
uint32_t websix_wasm_table_size(const websix_wasm_table *);
uint8_t websix_wasm_table_type(const websix_wasm_table *);
/* a funcref is a retained function handle in the table, an externref the handle of the embedder; 0 is null */
int websix_wasm_table_get(const websix_wasm_table *, uint32_t index, websix_wasm_slot *out);
int websix_wasm_table_set(websix_wasm_table *, uint32_t index, websix_wasm_slot value);
int64_t websix_wasm_table_grow(websix_wasm_table *, uint32_t delta, websix_wasm_slot initial);

websix_wasm_global *websix_wasm_global_create(uint8_t type, int is_mutable, websix_wasm_slot value);
void websix_wasm_global_retain(websix_wasm_global *);
void websix_wasm_global_release(websix_wasm_global *);
websix_wasm_slot websix_wasm_global_get(const websix_wasm_global *);
int websix_wasm_global_set(websix_wasm_global *, websix_wasm_slot value);
uint8_t websix_wasm_global_type(const websix_wasm_global *);
int websix_wasm_global_mutable(const websix_wasm_global *);

/* a host function reads its arguments and writes its results as slots, a status other than OK unwinds the
   whole call and is returned by it */
typedef websix_wasm_status (*websix_wasm_host_function)(void *user, websix_wasm_context *context, const websix_wasm_slot *arguments, websix_wasm_slot *results);
websix_wasm_func *websix_wasm_func_create_host(uint32_t nparams, const uint8_t *params, uint32_t nresults, const uint8_t *results, websix_wasm_host_function function,
    void *user, void (*finalize)(void *user));
void websix_wasm_func_retain(websix_wasm_func *);
void websix_wasm_func_release(websix_wasm_func *);
websix_wasm_functype websix_wasm_func_type(const websix_wasm_func *);
/* the instance a function of a module belongs to, null for a function of the host. and its index in the function space */
websix_wasm_instance *websix_wasm_func_instance(const websix_wasm_func *);
uint32_t websix_wasm_func_index(const websix_wasm_func *);
void *websix_wasm_func_user(const websix_wasm_func *);

typedef struct {
    uint8_t kind;
    union {
        websix_wasm_func *function;
        websix_wasm_table *table;
        websix_wasm_memory *memory;
        websix_wasm_global *global;
    } object;
} websix_wasm_extern;

/* an instance takes a reference to each import. the start function runs here and a trap ends in
   WEBSIX_WASM_TRAP or the status of the host */
websix_wasm_status websix_wasm_instantiate(websix_wasm_context *context, websix_wasm_module *module, const websix_wasm_extern *imports, uint32_t import_count,
    websix_wasm_instance **out, char *error, size_t error_capacity);
void websix_wasm_instance_retain(websix_wasm_instance *);
void websix_wasm_instance_release(websix_wasm_instance *);
/* the exports as objects, each returned with a reference of its own for the caller */
int websix_wasm_instance_export(websix_wasm_instance *, uint32_t index, websix_wasm_extern *out);

/* a context owns the stacks the interpreter runs on, one per thread that runs wasm. a host function may call
   back into wasm with the same context */
websix_wasm_context *websix_wasm_context_create(void);
void websix_wasm_context_destroy(websix_wasm_context *);
/* the call depth and value stack of a context, set before the first call */
void websix_wasm_context_set_limits(websix_wasm_context *, uint32_t max_depth, uint32_t stack_slots);
/* the interpreter asks every 65536 branches and calls, a program that never calls out would hold the thread
   for good. a nonzero answer ends the call with WEBSIX_WASM_INTERRUPTED. the hook runs on the calling thread */
typedef int (*websix_wasm_interrupt)(void *user);
void websix_wasm_context_set_interrupt(websix_wasm_context *, websix_wasm_interrupt hook, void *user);

/* calls a function: arguments and results are slots in the order of its type. a trap leaves its reason in error */
websix_wasm_status websix_wasm_call(websix_wasm_context *, websix_wasm_func *function, const websix_wasm_slot *arguments, websix_wasm_slot *results, char *error,
    size_t error_capacity);

#ifdef __cplusplus
}
#endif
#endif
