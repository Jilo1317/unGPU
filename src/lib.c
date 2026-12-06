





















#ifndef UNGPU_LIB_DECLARATIONS_ONLY
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L   
#  endif
#endif




































#ifndef UNGPU_LIB_H
#define UNGPU_LIB_H

#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define UNGPU_VERSION           "2.0.0"
#define UNGPU_RELEASE           "rc2"
#define UNGPU_STEP_LABEL        "Step 4 (M4)"   
#define UNGPU_NO_INDEX          UINT32_MAX
#define UNGPU_MAX_OP_RES        4            
#define UNGPU_MAX_REGIONS       4            
#define UNGPU_MAX_DATASET_OPS   (1u << 24)   
#define UNGPU_MAX_COORD         (1 << 30)    







#define UNGPU_SCRATCH_ID_BASE   0x80000000u




typedef enum {
    UNGPU_OK = 0,
    UNGPU_NO_DATA,             
    UNGPU_ERR_INVALID_ARG,
    UNGPU_ERR_NO_MEMORY,
    UNGPU_ERR_STATE,           
    UNGPU_ERR_UNSUPPORTED,
    UNGPU_ERR_BACKEND,         
    UNGPU_ERR_LIFETIME,        
    UNGPU_ERR_VALIDATION,      
    UNGPU_ERR_SESSION_INVALID  
} unGPUStatus;

const char *ungpu_status_str(unGPUStatus s);




static inline uint64_t ungpu_mix64(uint64_t x)
{
    x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27; x *= 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return x;
}

static inline uint64_t ungpu_hash_combine(uint64_t seed, uint64_t v)
{
    return ungpu_mix64(seed ^ (v + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2)));
}

static inline uint64_t ungpu_sat_add_u64(uint64_t a, uint64_t b)
{ return a > UINT64_MAX - b ? UINT64_MAX : a + b; }

uint64_t ungpu_hash_bytes(const void *data, size_t len);   
uint64_t ungpu_now_ns(void);                               
void     ungpu_sleep_ns(uint64_t ns);



typedef struct { int32_t x0, y0, x1, y1; } unGPURect;

static inline int32_t ungpu_sat32(int64_t v)
{ return v > INT32_MAX ? INT32_MAX : (v < INT32_MIN ? INT32_MIN : (int32_t)v); }

static inline unGPURect ungpu_rect_make(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{ unGPURect r = { x0, y0, x1, y1 }; return r; }
static inline bool ungpu_rect_empty(unGPURect r) { return r.x1 <= r.x0 || r.y1 <= r.y0; }
static inline bool ungpu_rect_intersects(unGPURect a, unGPURect b)
{
    return !ungpu_rect_empty(a) && !ungpu_rect_empty(b) &&
           a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1;
}
static inline unGPURect ungpu_rect_intersect(unGPURect a, unGPURect b)
{
    unGPURect r = { a.x0 > b.x0 ? a.x0 : b.x0, a.y0 > b.y0 ? a.y0 : b.y0,
                    a.x1 < b.x1 ? a.x1 : b.x1, a.y1 < b.y1 ? a.y1 : b.y1 };
    if (ungpu_rect_empty(r)) { r.x0 = r.y0 = r.x1 = r.y1 = 0; }
    return r;
}
static inline unGPURect ungpu_rect_union(unGPURect a, unGPURect b)
{
    if (ungpu_rect_empty(a)) return b;
    if (ungpu_rect_empty(b)) return a;
    unGPURect r = { a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0,
                    a.x1 > b.x1 ? a.x1 : b.x1, a.y1 > b.y1 ? a.y1 : b.y1 };
    return r;
}
static inline int64_t ungpu_rect_area(unGPURect r)
{
    if (ungpu_rect_empty(r)) return 0;
    const int64_t w = (int64_t)r.x1 - (int64_t)r.x0;          
    const int64_t h = (int64_t)r.y1 - (int64_t)r.y0;
    return (w > INT64_MAX / h) ? INT64_MAX : w * h;           
}
static inline unGPURect ungpu_rect_inflate(unGPURect r, int32_t m)
{
    unGPURect o = { ungpu_sat32((int64_t)r.x0 - m), ungpu_sat32((int64_t)r.y0 - m),
                    ungpu_sat32((int64_t)r.x1 + m), ungpu_sat32((int64_t)r.y1 + m) };
    return o;
}
static inline unGPURect ungpu_rect_translate(unGPURect r, int32_t dx, int32_t dy)
{
    unGPURect o = { ungpu_sat32((int64_t)r.x0 + dx), ungpu_sat32((int64_t)r.y0 + dy),
                    ungpu_sat32((int64_t)r.x1 + dx), ungpu_sat32((int64_t)r.y1 + dy) };
    return o;
}




uint64_t ungpu_rect_union_area(const unGPURect *rects, size_t count, unGPURect clip);






typedef struct {
    double    target_loops_per_second;       
    bool      enable_micro_pixel;
    bool      enable_camera;
    float     camera_max_reuse_angle;        
    float     camera_position_epsilon;       
    float     camera_roll_epsilon;
    float     camera_shift_tolerance_px;     

    int32_t   exposed_margin_px;             
    float     micro_pixel_max_area_fraction; 
    uint32_t  baseline_sample_interval;      

    uint32_t  full_refresh_interval;         
} unGPUConfig;

void        ungpu_config_defaults(unGPUConfig *cfg);
unGPUStatus ungpu_config_validate(const unGPUConfig *cfg);   




typedef struct { uint32_t id; uint32_t generation; } unGPUResourceId;

static inline bool ungpu_res_equal(unGPUResourceId a, unGPUResourceId b)
{ return a.id == b.id && a.generation == b.generation; }
static inline uint64_t ungpu_res_key(unGPUResourceId r)
{ return ((uint64_t)r.id << 32) | r.generation; }

typedef enum {
    UNGPU_OP_DRAW = 0,
    UNGPU_OP_DISPATCH,
    UNGPU_OP_RES_CREATE,
    UNGPU_OP_RES_UPDATE,
    UNGPU_OP_RES_COPY,
    UNGPU_OP_RES_DESTROY,
    UNGPU_OP_STATE_CHANGE,
    UNGPU_OP_SET_CAMERA,
    UNGPU_OP_SYNC,         
    UNGPU_OP_PRESENT,
    UNGPU_OP_OPAQUE        
} unGPUOpKind;

const char *ungpu_op_kind_str(unGPUOpKind k);






static inline bool ungpu_op_is_mandatory(unGPUOpKind k)
{
    return k == UNGPU_OP_RES_CREATE || k == UNGPU_OP_STATE_CHANGE ||
           k == UNGPU_OP_SET_CAMERA || k == UNGPU_OP_SYNC || k == UNGPU_OP_PRESENT;
}




#define UNGPU_OPF_CLEARS_TARGET (1u << 0)





typedef enum {
    UNGPU_PROJ_UNKNOWN = 0,   
    UNGPU_PROJ_PAN_2D,        
    UNGPU_PROJ_PERSPECTIVE
} unGPUProjection;




typedef struct {
    float           position[3];
    float           yaw, pitch, roll;   

    float           fov_x, fov_y;       
    int32_t         surface_w, surface_h;
    unGPUProjection projection;
} unGPUCameraPose;

typedef struct {
    unGPUOpKind     kind;
    uint32_t        flags;
    unGPUResourceId reads[UNGPU_MAX_OP_RES];   uint8_t read_count;
    unGPUResourceId writes[UNGPU_MAX_OP_RES];  uint8_t write_count;
    



    uint64_t        payload_hash;
    unGPURect       region;                    
    bool            region_valid;
    unGPUCameraPose camera;                    
    bool            camera_valid;
    uint64_t        size_bytes;                
    uint8_t        *blob;                      
    size_t          blob_size;
} unGPURawOp;



typedef struct {
    uint64_t    sequence;                      
    uint64_t    timestamp_ns;                  
    unGPURawOp *ops;                           
    size_t      op_count, op_capacity;
    bool        complete;                      
    bool        capture_failed;                

    bool        already_forwarded;             




} unGPURawDataset;

void        ungpu_dataset_init(unGPURawDataset *ds);
void        ungpu_dataset_release(unGPURawDataset *ds);
unGPUStatus ungpu_dataset_append(unGPURawDataset *ds, const unGPURawOp *op); 


bool        ungpu_dataset_is_submittable(const unGPURawDataset *ds);


void        ungpu_dataset_mark_forwarded(unGPURawDataset *ds);




















typedef struct { unGPURawDataset current; uint64_t next_sequence; } unGPUCapture;

void        ungpu_capture_init(unGPUCapture *c);
void        ungpu_capture_shutdown(unGPUCapture *c);
unGPUStatus ungpu_capture_feed(unGPUCapture *c, const unGPURawOp *op,
                               unGPURawDataset *out , bool *ready);

void        ungpu_capture_mark_forwarded(unGPUCapture *c);









typedef enum {
    GIR_ROLE_MANDATORY     = 1u << 0,  
    GIR_ROLE_PRESENT       = 1u << 1,
    GIR_ROLE_CAMERA        = 1u << 2,
    GIR_ROLE_DESTROY       = 1u << 3,  
    GIR_ROLE_OPAQUE        = 1u << 4,  
    GIR_ROLE_TARGET_WRITER = 1u << 5,  
    GIR_ROLE_INTER_WRITER  = 1u << 6,  
    GIR_ROLE_READS_TARGET  = 1u << 7,  
    GIR_ROLE_CLEARS_TARGET = 1u << 8,  
    GIR_ROLE_REPLAYABLE    = 1u << 9   
} GirRecordRole;

typedef enum {
    GIR_RES_TARGET    = 1u << 0,       
    GIR_RES_WRITTEN   = 1u << 1,
    GIR_RES_CREATED   = 1u << 2,
    GIR_RES_DESTROYED = 1u << 3
} GirResourceRole;

typedef struct {
    uint64_t        sig;              

    unGPUOpKind     kind;
    uint32_t        flags;
    uint32_t        role;             
    uint32_t        source_index;     
    unGPUResourceId reads[UNGPU_MAX_OP_RES];   uint8_t read_count;
    unGPUResourceId writes[UNGPU_MAX_OP_RES];  uint8_t write_count;
    unGPURect       region;           bool region_valid;
    unGPUCameraPose camera;           bool camera_valid;
    bool            opaque;           
} GirRecord;



typedef enum { GIR_DEP_RAW, GIR_DEP_WAW } GirDepKind;

typedef struct {                       
    uint32_t        from, to;
    GirDepKind      kind;
    unGPUResourceId res;
} GirDep;

typedef struct {                       
    unGPUResourceId id;
    uint32_t role;                        
    uint32_t first_writer, last_writer;   
} GirResource;

typedef struct {
    uint64_t     dataset_sequence;
    GirRecord   *records;   size_t record_count;
    GirDep      *deps;      size_t dep_count;
    GirResource *resources; size_t resource_count;
    uint32_t    *res_table; size_t res_table_mask;   
    size_t       opaque_count;
    size_t       camera_count;                       
    bool         has_present_target;  unGPUResourceId present_target;
    bool         has_surface;         unGPURect surface;
    bool         has_camera;          uint32_t camera_record;   
    bool         valid;
} GirDataset;

typedef enum { GIR_CHG_ADDED, GIR_CHG_REMOVED, GIR_CHG_MODIFIED } GirChangeKind;

typedef struct {
    GirChangeKind kind;
    uint32_t      x_index;            
    uint32_t      y_index;            
} GirChange;

typedef struct {
    bool       identical;
    GirChange *changes;  size_t change_count;
    size_t     prefix_len, suffix_len;
    bool       structure_changed;     
    bool       camera_changed;        
    bool       non_camera_change;     
} GirDelta;

unGPUStatus       gir_build(GirDataset *out, const unGPURawDataset *raw);
void              gir_release(GirDataset *g);
const GirResource *gir_find_resource(const GirDataset *g, unGPUResourceId id);
unGPUStatus       gir_compare(const GirDataset *x, const GirDataset *y, GirDelta *out);
void              gir_delta_release(GirDelta *d);







static inline bool gir_record_has(const GirRecord *r, uint32_t role)
{ return (r->role & role) != 0; }
static inline bool gir_resource_has(const GirResource *r, uint32_t role)
{ return (r->role & role) != 0; }
size_t gir_propagate_affected(const GirDataset *g, const uint8_t *seed, uint8_t *out);




typedef enum {
    UNGPU_Z_ORDINARY,       
    UNGPU_Z_NO_IMPACT,      
    UNGPU_Z_INCREMENTAL     
} unGPUZMode;

typedef enum {
    UNGPU_STREAM_BOTH,                
    UNGPU_STREAM_MICRO_PIXEL,         
    UNGPU_STREAM_CAMERA,              
    UNGPU_STREAM_FALLBACK_NO_IMPACT,  
    UNGPU_STREAM_FALLBACK_ORDINARY    
} unGPUStreamAction;

const char *ungpu_stream_action_str(unGPUStreamAction a);

typedef struct { uint32_t op_index; bool scissored; } unGPUReplayOp;

typedef struct {
    float   delta_yaw, delta_pitch;
    float   fov_x, fov_y;
    int32_t surface_w, surface_h;
    int32_t shift_x, shift_y;          
} unGPUReprojection;

typedef struct {                       
    unGPUZMode        mode;
    unGPUReplayOp    *replay;  size_t replay_count;  
    unGPURect         regions[UNGPU_MAX_REGIONS];    
    uint8_t           region_count;
    bool              reproject;
    unGPUReprojection reprojection;
} unGPUZPlan;

typedef struct {
    bool              micro_pixel;     
    bool              camera;          
    const char       *micro_reason;
    const char       *camera_reason;
    const char       *fallback_reason;
    unGPUStreamAction action;
    double            record_changes_per_second;   

    uint64_t          changed_pixels;              



    uint64_t          affected_pixels;             

    unGPUZPlan        plan;
} unGPUStreamlineResult;

typedef struct {                       
    bool supports_retained_results;    
    bool supports_scissor_replay;
    bool supports_reproject;
    bool supports_gpu_timing;
} unGPUBackendCaps;

unGPUStatus streamline_decide(const unGPUConfig *cfg, const unGPUBackendCaps *caps,
                              const GirDataset *x, const GirDataset *y, const GirDelta *d,
                              double dt_seconds, unGPUStreamlineResult *out);
void        streamline_force_ordinary(unGPUStreamlineResult *r, const char *reason);
void        streamline_result_release(unGPUStreamlineResult *r);














































typedef struct {
    const unGPUReplayOp *ops;      size_t op_count;
    unGPURect            regions[UNGPU_MAX_REGIONS];
    uint8_t              region_count;
    bool                 reproject;
    unGPUReprojection    reprojection;
    bool                 has_scratch;
    unGPUResourceId      scratch;      
} unGPUUpdateWork;

typedef struct unGPUBackend unGPUBackend;
struct unGPUBackend {
    const char       *name;
    unGPUBackendCaps  caps;
    void             *ctx;
    unGPUStatus (*attach)(void *ctx);
    void        (*detach)(void *ctx);
    bool        (*session_valid)(void *ctx);
    unGPUStatus (*next_dataset)(void *ctx, unGPURawDataset *out);   
    unGPUStatus (*submit)(void *ctx, const unGPURawDataset *ds,
                          const unGPUUpdateWork *work ,
                          uint64_t *fence_out);
    uint64_t    (*completed_fence)(void *ctx);
    void        (*wait_idle)(void *ctx);
    unGPUStatus (*create_scratch)(void *ctx, unGPUResourceId id, uint64_t bytes);
    unGPUStatus (*destroy_resource)(void *ctx, unGPUResourceId id);
    uint64_t    (*gpu_time_ns)(void *ctx, uint64_t fence);          
    uint64_t    (*presented_count)(void *ctx);
    uint64_t    (*error_count)(void *ctx);
    void        (*destroy)(unGPUBackend *self);   
};

unGPUStatus ungpu_backend_validate(const unGPUBackend *be);   
void        ungpu_backend_destroy(unGPUBackend *be);          











typedef enum { UNGPU_OWNER_X, UNGPU_OWNER_Y, UNGPU_OWNER_Z, UNGPU_OWNER_COUNT } unGPURefOwner;

typedef struct unGPUMemRes unGPUMemRes;

typedef struct {
    uint64_t bytes_tracked, bytes_tracked_peak;   
    size_t   resources_tracked;
    uint64_t reclaimed_count, reclaimed_bytes;
    uint64_t destroy_failures;                    
    

    uint64_t saved_count, saved_bytes;            
    uint64_t carved_count, carved_bytes;          
    uint64_t save_skips;                          
    uint64_t cursor_end;                          
} unGPUMemStats;

typedef struct {
    const unGPUBackend *backend;
    unGPUMemRes       **buckets;  size_t bucket_count, live_count;
    uint32_t            next_scratch_id;
    uint64_t            mem_cursor;               
    unGPUMemStats       stats;
} unGPUMemoryManager;

unGPUStatus mem_init(unGPUMemoryManager *m, const unGPUBackend *be);
void        mem_shutdown(unGPUMemoryManager *m);
unGPUStatus mem_track(unGPUMemoryManager *m, unGPUResourceId id, uint64_t size, bool scratch);
unGPUStatus mem_track_raw(unGPUMemoryManager *m, const unGPURawDataset *raw);

unGPUStatus mem_sync_owner_refs(unGPUMemoryManager *m, unGPURefOwner owner, const GirDataset *g);
void        mem_note_raw_submission(unGPUMemoryManager *m, const unGPURawDataset *raw, uint64_t fence);
void        mem_note_use(unGPUMemoryManager *m, unGPUResourceId id, uint64_t fence);
unGPUStatus mem_request_release(unGPUMemoryManager *m, unGPUResourceId id);
unGPUStatus mem_acquire_scratch(unGPUMemoryManager *m, uint64_t bytes, unGPUResourceId *out);
size_t      mem_collect(unGPUMemoryManager *m);
void        mem_get_stats(const unGPUMemoryManager *m, unGPUMemStats *out);

bool        mem_creates_tracked_identity(const unGPUMemoryManager *m, const unGPURawDataset *raw);

void        mem_reset_fences(unGPUMemoryManager *m);














typedef struct {
    const GirDataset            *x;        
    const GirDataset            *y;        
    const unGPUStreamlineResult *decision; 
} unGPUMemInput;

typedef struct {
    size_t          saved_count, carved_count, already_resident, skipped_count;
    uint64_t        saved_bytes, carved_bytes, cursor_end;
    bool            have_scratch;
    unGPUResourceId scratch;
    uint64_t        scratch_bytes;
} unGPUMemSave;

unGPUStatus memalloc(unGPUMemoryManager *m, const unGPUMemInput *in, unGPUMemSave *out);





typedef struct {
    size_t   ops_in_dataset;
    size_t   ops_submitted;
    unGPUZMode mode;               
    bool     incremental;
    uint64_t fence;
} unGPURebuildResult;

unGPUStatus dataset_rebuilder_execute(const unGPUZPlan *plan, const unGPURawDataset *y,
                                      const unGPUBackend *be, const unGPUResourceId *scratch,
                                      unGPURebuildResult *out);




#define UNGPU_GOV_MAX_HZ 1000000.0

typedef struct {
    bool     enabled;
    double   target_hz;
    uint64_t interval_ns;                 
    uint64_t deadline_ns, start_ns, last_ns, loops;
    bool     present_seen;
    uint64_t present_first, present_last, present_first_ns, present_last_ns;
} unGPUGovernor;



unGPUStatus gov_init(unGPUGovernor *g, double target_loops_per_second);
void        gov_wait(unGPUGovernor *g);                       
void        gov_note_presented(unGPUGovernor *g, uint64_t presented_total);
double      gov_loop_rate(const unGPUGovernor *g);            
double      gov_present_rate(const unGPUGovernor *g);         




typedef struct {
    uint64_t cycles, baseline_cycles, incremental_cycles, no_impact_cycles;
    uint64_t fallback_cycles;       
    uint64_t failed_rebuilds;
    uint64_t capture_failed_datasets, forwarded_datasets, bookkeeping_errors, baseline_losses;
    uint64_t ops_total, ops_submitted;
    uint64_t changed_pixels_total;  
    uint64_t affected_pixels_total; 
    uint64_t cpu_ns_total, cpu_ns_max;
    uint64_t gpu_ns_incremental, gpu_samples_incremental;
    uint64_t gpu_ns_ordinary,    gpu_samples_ordinary;
    uint64_t gpu_ns_baseline,    gpu_samples_baseline;   
    uint64_t vram_sum, vram_samples, vram_peak;
    uint64_t mem_saved, mem_carved, mem_carved_bytes;   
    uint64_t lifetime_errors;
    uint64_t interval_count;  double interval_mean_ns, interval_m2;   
    uint64_t last_cycle_ns;
} unGPUMetrics;

void ungpu_metrics_init(unGPUMetrics *m);
void ungpu_metrics_note_cycle_time(unGPUMetrics *m, uint64_t now_ns);
void ungpu_metrics_report(const unGPUMetrics *m, const unGPUGovernor *gov, FILE *out);
int  ungpu_selftest(FILE *out);       




typedef enum { UNGPU_RT_IDLE, UNGPU_RT_RUNNING, UNGPU_RT_STOPPED, UNGPU_RT_FAILED } unGPURuntimeState;

typedef struct {
    unGPUConfig         config;
    unGPUBackend       *backend;
    unGPURuntimeState   state;
    GirDataset          gir_x;                
    bool                have_baseline;
    unGPUMemoryManager  mem;
    unGPUGovernor       gov;
    unGPUMetrics        metrics;
    uint64_t            cycle, last_dataset_ts_ns, last_fence;
    bool                last_cycle_optimized;
    bool                last_cycle_z_built;   
    bool                processing_y;
} unGPURuntime;

typedef struct {                               
    unGPURuntimeState state;
    bool graphics_path_active;
    bool baseline_exists;
    bool y_in_progress;
    bool z_constructed;
    bool gpu_in_flight;
    bool optimizing;                           
    bool session_valid;
} unGPURuntimeStatus;

typedef struct {
    bool              had_dataset, was_baseline, session_invalid;
    bool              forced_baseline;         

    unGPUStreamAction decision;                
    unGPUZMode        submitted_mode;          
    bool              micro_pixel, camera;     
    bool              fell_back_after_failure;
    bool              baseline_lost;           
    const char       *reason;
    const char       *micro_reason, *camera_reason;   
    size_t            ops_total, ops_submitted, changes;
    double            record_changes_per_second;
    uint64_t          changed_pixels;   
    uint64_t          affected_pixels;  
    uint64_t          gpu_ns, cpu_ns;
} unGPUCycleInfo;

typedef void (*unGPUCycleCallback)(const unGPUCycleInfo *info, void *user);

unGPUStatus ungpu_runtime_init(unGPURuntime *rt, const unGPUConfig *cfg, unGPUBackend *backend);
unGPUStatus ungpu_runtime_start(unGPURuntime *rt);
unGPUStatus ungpu_runtime_step(unGPURuntime *rt, unGPUCycleInfo *info);
unGPUStatus ungpu_runtime_run(unGPURuntime *rt, volatile sig_atomic_t *stop,
                              bool stop_when_idle, unGPUCycleCallback cb, void *user);
void        ungpu_runtime_stop(unGPURuntime *rt);          
void        ungpu_runtime_status(const unGPURuntime *rt, unGPURuntimeStatus *out);
const char *ungpu_runtime_state_str(unGPURuntimeState s);

#endif 




#ifndef UNGPU_LIB_DECLARATIONS_ONLY
#ifndef UNGPU_LIB_IMPLEMENTED
#define UNGPU_LIB_IMPLEMENTED

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <time.h>
#endif




typedef struct { int32_t a, b; } unGPUI32Span;

static int i32_cmp(const void *pa, const void *pb)
{
    const int32_t a = *(const int32_t *)pa, b = *(const int32_t *)pb;
    return (a > b) - (a < b);
}

static int span_cmp(const void *pa, const void *pb)
{
    const unGPUI32Span *a = (const unGPUI32Span *)pa, *b = (const unGPUI32Span *)pb;
    if (a->a != b->a) return (a->a > b->a) - (a->a < b->a);
    return (a->b > b->b) - (a->b < b->b);
}

#define UNGPU_UNION_SWEEP_CAP 512   

uint64_t ungpu_rect_union_area(const unGPURect *rects, size_t count, unGPURect clip)
{
    if (!rects || count == 0 || ungpu_rect_empty(clip)) return 0;
    const uint64_t clip_area = (uint64_t)ungpu_rect_area(clip);

    unGPURect c[UNGPU_UNION_SWEEP_CAP];
    size_t nc = 0;
    uint64_t sum = 0;
    for (size_t i = 0; i < count; i++) {
        const unGPURect r = ungpu_rect_intersect(rects[i], clip);
        const uint64_t a = (uint64_t)ungpu_rect_area(r);
        sum = ungpu_sat_add_u64(sum, a);
        if (nc < UNGPU_UNION_SWEEP_CAP && !ungpu_rect_empty(r)) c[nc++] = r;
    }
    if (count > UNGPU_UNION_SWEEP_CAP)              
        return sum > clip_area ? clip_area : sum;
    if (nc == 0) return 0;

    int32_t xs[2 * UNGPU_UNION_SWEEP_CAP];
    size_t nx = 0;
    for (size_t i = 0; i < nc; i++) { xs[nx++] = c[i].x0; xs[nx++] = c[i].x1; }
    qsort(xs, nx, sizeof xs[0], i32_cmp);
    size_t ux = 0;                                     
    for (size_t i = 0; i < nx; i++)
        if (ux == 0 || xs[i] != xs[ux - 1]) xs[ux++] = xs[i];

    uint64_t total = 0;
    for (size_t xi = 0; xi + 1 < ux; xi++) {
        const int32_t x0 = xs[xi], x1 = xs[xi + 1];
        if (x1 <= x0) continue;
        unGPUI32Span ys[UNGPU_UNION_SWEEP_CAP];
        size_t ny = 0;
        for (size_t i = 0; i < nc; i++)
            if (c[i].x0 <= x0 && c[i].x1 >= x1) { ys[ny].a = c[i].y0; ys[ny].b = c[i].y1; ny++; }
        if (ny == 0) continue;
        qsort(ys, ny, sizeof ys[0], span_cmp);
        int64_t covered = 0;
        int32_t a = ys[0].a, b = ys[0].b;
        for (size_t i = 1; i < ny; i++) {
            if (ys[i].a > b) { covered += (int64_t)b - (int64_t)a; a = ys[i].a; b = ys[i].b; }
            else if (ys[i].b > b) b = ys[i].b;
        }
        covered += (int64_t)b - (int64_t)a;
        total = ungpu_sat_add_u64(total, (uint64_t)((int64_t)x1 - (int64_t)x0) * (uint64_t)covered);
    }
    return total > clip_area ? clip_area : total;
}






















struct unGPUMemRes {
    unGPUResourceId id;
    uint64_t        size;
    uint8_t         refmask;            
    bool            scratch;            
    bool            release_requested;
    uint64_t        last_use_fence;
    unGPUMemRes    *next;               
};

static bool mm_ready(const unGPUMemoryManager *m)
{
    return m && m->buckets && m->backend;
}

static size_t bucket_index(const unGPUMemoryManager *m, unGPUResourceId id)
{
    return (size_t)ungpu_mix64(ungpu_res_key(id)) & (m->bucket_count - 1);
}

static unGPUMemRes *find_node(const unGPUMemoryManager *m, unGPUResourceId id)
{
    for (unGPUMemRes *n = m->buckets[bucket_index(m, id)]; n; n = n->next)
        if (ungpu_res_equal(n->id, id)) return n;
    return NULL;
}

static unGPUStatus grow_table(unGPUMemoryManager *m)
{
    const size_t nb = m->bucket_count * 2;
    unGPUMemRes **nt = (unGPUMemRes **)calloc(nb, sizeof *nt);
    if (!nt) return UNGPU_ERR_NO_MEMORY;
    unGPUMemRes **old = m->buckets;
    const size_t ob = m->bucket_count;
    m->buckets = nt;
    m->bucket_count = nb;
    for (size_t b = 0; b < ob; b++) {
        for (unGPUMemRes *n = old[b], *nx; n; n = nx) {
            nx = n->next;
            const size_t i = bucket_index(m, n->id);
            n->next = m->buckets[i];
            m->buckets[i] = n;
        }
    }
    free(old);
    return UNGPU_OK;
}

static void link_node(unGPUMemoryManager *m, unGPUMemRes *n)
{
    const size_t i = bucket_index(m, n->id);
    n->next = m->buckets[i];
    m->buckets[i] = n;
    m->live_count++;
}

static void account_add(unGPUMemoryManager *m, uint64_t bytes)
{
    unGPUMemStats *s = &m->stats;
    s->bytes_tracked = ungpu_sat_add_u64(s->bytes_tracked, bytes);
    if (s->bytes_tracked > s->bytes_tracked_peak) s->bytes_tracked_peak = s->bytes_tracked;
}

static void account_sub(unGPUMemoryManager *m, uint64_t bytes)
{
    m->stats.bytes_tracked = bytes > m->stats.bytes_tracked ? 0 : m->stats.bytes_tracked - bytes;
}

unGPUStatus mem_init(unGPUMemoryManager *m, const unGPUBackend *be)
{
    if (!m) return UNGPU_ERR_INVALID_ARG;
    memset(m, 0, sizeof *m);
    unGPUStatus st = ungpu_backend_validate(be);        
    if (st != UNGPU_OK) return st;
    m->backend = be;
    m->next_scratch_id = UNGPU_SCRATCH_ID_BASE;
    m->bucket_count = 256;
    m->buckets = (unGPUMemRes **)calloc(m->bucket_count, sizeof *m->buckets);
    return m->buckets ? UNGPU_OK : UNGPU_ERR_NO_MEMORY;
}

unGPUStatus mem_track(unGPUMemoryManager *m, unGPUResourceId id, uint64_t size, bool scratch)
{
    if (!mm_ready(m)) return UNGPU_ERR_INVALID_ARG;
    if (scratch != (id.id >= UNGPU_SCRATCH_ID_BASE)) return UNGPU_ERR_INVALID_ARG;   

    unGPUMemRes *n = find_node(m, id);
    if (n) {                                          
        if (n->scratch != scratch) return UNGPU_ERR_INVALID_ARG;
        if (size > n->size) { account_add(m, size - n->size); n->size = size; }
        return UNGPU_OK;
    }
    if (m->live_count * 4 > m->bucket_count * 3) {
        unGPUStatus st = grow_table(m);
        if (st != UNGPU_OK) return st;
    }
    n = (unGPUMemRes *)calloc(1, sizeof *n);
    if (!n) return UNGPU_ERR_NO_MEMORY;
    n->id = id;
    n->size = size;
    n->scratch = scratch;
    link_node(m, n);
    account_add(m, size);
    return UNGPU_OK;
}



unGPUStatus mem_track_raw(unGPUMemoryManager *m, const unGPURawDataset *raw)
{
    if (!mm_ready(m) || !raw) return UNGPU_ERR_INVALID_ARG;
    unGPUStatus first = UNGPU_OK;
    for (size_t i = 0; i < raw->op_count; i++) {
        const unGPURawOp *op = &raw->ops[i];
        for (uint8_t k = 0; k < op->read_count; k++) {
            unGPUStatus st = mem_track(m, op->reads[k], 0, false);
            if (st != UNGPU_OK && first == UNGPU_OK) first = st;
        }
        for (uint8_t k = 0; k < op->write_count; k++) {
            const uint64_t sz = op->kind == UNGPU_OP_RES_CREATE ? op->size_bytes : 0;
            unGPUStatus st = mem_track(m, op->writes[k], sz, false);
            if (st != UNGPU_OK && first == UNGPU_OK) first = st;
        }
    }
    return first;
}



unGPUStatus mem_sync_owner_refs(unGPUMemoryManager *m, unGPURefOwner owner, const GirDataset *g)
{
    if (!mm_ready(m) || (unsigned)owner >= (unsigned)UNGPU_OWNER_COUNT) return UNGPU_ERR_INVALID_ARG;
    const uint8_t bit = (uint8_t)(1u << owner);

    if (g) {                                            
        for (size_t i = 0; i < g->resource_count; i++) {
            if (find_node(m, g->resources[i].id)) continue;
            unGPUStatus st = mem_track(m, g->resources[i].id, 0, false);
            if (st != UNGPU_OK) return st;              
        }
    }
    for (size_t b = 0; b < m->bucket_count; b++)        
        for (unGPUMemRes *n = m->buckets[b]; n; n = n->next) n->refmask &= (uint8_t)~bit;
    if (g) {
        for (size_t i = 0; i < g->resource_count; i++) {
            unGPUMemRes *n = find_node(m, g->resources[i].id);
            if (n) n->refmask |= bit;
        }
    }
    return UNGPU_OK;
}

void mem_note_use(unGPUMemoryManager *m, unGPUResourceId id, uint64_t fence)
{
    if (!mm_ready(m)) return;
    unGPUMemRes *n = find_node(m, id);
    if (n && fence > n->last_use_fence) n->last_use_fence = fence;
}



void mem_note_raw_submission(unGPUMemoryManager *m, const unGPURawDataset *raw, uint64_t fence)
{
    if (!mm_ready(m) || !raw) return;
    for (size_t i = 0; i < raw->op_count; i++) {
        const unGPURawOp *op = &raw->ops[i];
        for (uint8_t k = 0; k < op->read_count; k++)  mem_note_use(m, op->reads[k], fence);
        for (uint8_t k = 0; k < op->write_count; k++) mem_note_use(m, op->writes[k], fence);
    }
}

unGPUStatus mem_request_release(unGPUMemoryManager *m, unGPUResourceId id)
{
    if (!mm_ready(m)) return UNGPU_ERR_INVALID_ARG;
    unGPUMemRes *n = find_node(m, id);
    if (!n) {
        if (id.id >= UNGPU_SCRATCH_ID_BASE) return UNGPU_ERR_INVALID_ARG;    
        unGPUStatus st = mem_track(m, id, 0, false);
        if (st != UNGPU_OK) return st;                  
        n = find_node(m, id);
    }
    n->release_requested = true;
    return UNGPU_OK;
}



typedef enum { UNGPU_MEM_KEEP, UNGPU_MEM_DROP } unGPUMemVerdict;

static unGPUMemVerdict mem_classify(const unGPUMemRes *n, uint64_t done)
{
    if (!n->release_requested) return UNGPU_MEM_KEEP;   
    if (n->refmask != 0)       return UNGPU_MEM_KEEP;   
    if (n->last_use_fence > done) return UNGPU_MEM_KEEP; 
    return UNGPU_MEM_DROP;
}

size_t mem_collect(unGPUMemoryManager *m)
{
    if (!mm_ready(m)) return 0;
    const uint64_t done = m->backend->completed_fence(m->backend->ctx);
    size_t released = 0;

    for (size_t b = 0; b < m->bucket_count; b++) {
        unGPUMemRes **pp = &m->buckets[b];
        while (*pp) {
            unGPUMemRes *n = *pp;
            if (mem_classify(n, done) != UNGPU_MEM_DROP) {
                pp = &n->next;
                continue;
            }
            if (m->backend->destroy_resource(m->backend->ctx, n->id) != UNGPU_OK) {
                m->stats.destroy_failures++;            
                pp = &n->next;
                continue;
            }
            *pp = n->next;
            m->live_count--;
            account_sub(m, n->size);
            m->stats.reclaimed_count++;
            m->stats.reclaimed_bytes = ungpu_sat_add_u64(m->stats.reclaimed_bytes, n->size);
            free(n);
            released++;
        }
    }
    return released;
}








#define UNGPU_MEM_ALIGN 256u

static uint64_t mem_align_up(uint64_t v)
{
    return (v + (UNGPU_MEM_ALIGN - 1u)) & ~(uint64_t)(UNGPU_MEM_ALIGN - 1u);
}

static unGPUStatus mem_carve(unGPUMemoryManager *m, uint64_t bytes, unGPUResourceId *out)
{
    if (!mm_ready(m) || !out || bytes == 0) return UNGPU_ERR_INVALID_ARG;
    if (!m->backend->create_scratch) return UNGPU_ERR_UNSUPPORTED;
    if (m->next_scratch_id == UINT32_MAX) return UNGPU_ERR_NO_MEMORY;       

    const uint64_t at = mem_align_up(m->mem_cursor);
    if (at < m->mem_cursor || bytes > UINT64_MAX - at) return UNGPU_ERR_NO_MEMORY;

    unGPUResourceId id = { m->next_scratch_id++, 1 };
    unGPUStatus st = m->backend->create_scratch(m->backend->ctx, id, bytes);
    if (st != UNGPU_OK) return st;
    st = mem_track(m, id, bytes, true);
    if (st != UNGPU_OK) {
        if (m->backend->destroy_resource(m->backend->ctx, id) != UNGPU_OK) m->stats.destroy_failures++;
        return st;
    }
    m->mem_cursor = at + bytes;
    m->stats.carved_count++;
    m->stats.carved_bytes = ungpu_sat_add_u64(m->stats.carved_bytes, bytes);
    if (m->mem_cursor > m->stats.cursor_end) m->stats.cursor_end = m->mem_cursor;
    *out = id;
    return UNGPU_OK;
}



unGPUStatus mem_acquire_scratch(unGPUMemoryManager *m, uint64_t bytes, unGPUResourceId *out)
{
    return mem_carve(m, bytes, out);
}

static int mem_res_ptr_cmp(const void *pa, const void *pb)
{
    const GirResource *a = *(const GirResource *const *)pa;
    const GirResource *b = *(const GirResource *const *)pb;
    const uint64_t ka = ungpu_res_key(a->id), kb = ungpu_res_key(b->id);
    return (ka > kb) - (ka < kb);
}




unGPUStatus memalloc(unGPUMemoryManager *m, const unGPUMemInput *in, unGPUMemSave *out)
{
    if (!mm_ready(m) || !in || !out) return UNGPU_ERR_INVALID_ARG;
    memset(out, 0, sizeof *out);

    m->mem_cursor = 0;                          
    if (!in->y) return UNGPU_OK;                

    const uint64_t done = m->backend->completed_fence(m->backend->ctx);
    const size_t n = in->y->resource_count;

    

    const GirResource **order = NULL;
    if (n) order = (const GirResource **)calloc(n, sizeof *order);
    if (order) {
        for (size_t i = 0; i < n; i++) order[i] = &in->y->resources[i];
        qsort(order, n, sizeof *order, mem_res_ptr_cmp);
    }

    for (size_t i = 0; i < n; i++) {
        const GirResource *r = order ? order[i] : &in->y->resources[i];
        if (gir_resource_has(r, GIR_RES_DESTROYED)) continue;   

        unGPUMemRes *node = find_node(m, r->id);
        if (!node) {
            if (mem_track(m, r->id, 0, false) != UNGPU_OK) { out->skipped_count++; continue; }
            node = find_node(m, r->id);
            if (!node) { out->skipped_count++; continue; }
        }
        if (mem_classify(node, done) != UNGPU_MEM_KEEP) {
            out->skipped_count++;               
            m->stats.save_skips++;
            continue;
        }
        out->saved_count++;
        out->already_resident++;                
        out->saved_bytes = ungpu_sat_add_u64(out->saved_bytes, node->size);
        m->stats.saved_count++;
        m->stats.saved_bytes = ungpu_sat_add_u64(m->stats.saved_bytes, node->size);
    }
    free(order);

    

    if (in->decision && in->decision->plan.mode == UNGPU_Z_INCREMENTAL &&
        in->decision->plan.reproject) {
        const unGPUReprojection *rp = &in->decision->plan.reprojection;
        const uint64_t w = (uint64_t)(rp->surface_w > 0 ? rp->surface_w : 0);
        const uint64_t h = (uint64_t)(rp->surface_h > 0 ? rp->surface_h : 0);
        if (w && h && w <= UINT64_MAX / 4u / h) {
            const uint64_t bytes = w * h * 4u;
            unGPUResourceId scratch;
            const unGPUStatus st = mem_carve(m, bytes, &scratch);
            if (st == UNGPU_OK) {
                out->have_scratch = true;
                out->scratch = scratch;
                out->scratch_bytes = bytes;
                out->carved_count++;
                out->carved_bytes = ungpu_sat_add_u64(out->carved_bytes, bytes);
            } else {
                out->cursor_end = m->mem_cursor;
                return st;                      
            }
        }
    }
    out->cursor_end = m->mem_cursor;
    return UNGPU_OK;
}

void mem_get_stats(const unGPUMemoryManager *m, unGPUMemStats *out)
{
    if (!m || !out) return;
    *out = m->stats;
    out->resources_tracked = m->live_count;
}

bool mem_creates_tracked_identity(const unGPUMemoryManager *m, const unGPURawDataset *raw)
{
    if (!mm_ready(m) || !raw || !raw->ops) return false;
    if (raw->op_count > UNGPU_MAX_DATASET_OPS) return false;
    for (size_t i = 0; i < raw->op_count; i++) {
        const unGPURawOp *op = &raw->ops[i];
        if (op->kind != UNGPU_OP_RES_CREATE) continue;
        
        const uint8_t n = op->write_count > UNGPU_MAX_OP_RES ? UNGPU_MAX_OP_RES : op->write_count;
        for (uint8_t k = 0; k < n; k++)
            if (find_node(m, op->writes[k])) return true;
    }
    return false;
}

void mem_reset_fences(unGPUMemoryManager *m)
{
    if (!m || !m->buckets || m->bucket_count == 0) return;
    for (size_t b = 0; b < m->bucket_count; b++)
        for (unGPUMemRes *n = m->buckets[b]; n; n = n->next)
            n->last_use_fence = 0;
}

void mem_shutdown(unGPUMemoryManager *m)
{
    if (!m || !m->buckets) return;
    if (m->backend && m->backend->wait_idle) m->backend->wait_idle(m->backend->ctx);
    for (size_t b = 0; b < m->bucket_count; b++) {
        unGPUMemRes *n = m->buckets[b];
        while (n) {
            unGPUMemRes *nx = n->next;
            if (n->scratch || n->release_requested)     
                if (m->backend->destroy_resource(m->backend->ctx, n->id) != UNGPU_OK) m->stats.destroy_failures++;
            free(n);                                    
            n = nx;
        }
        m->buckets[b] = NULL;
    }
    free(m->buckets);
    m->buckets = NULL;
    m->live_count = 0;
}











































typedef struct {
    bool       ok;
    const char *reason;
    uint8_t   *in_set;          
    uint8_t   *scissored;       
    unGPURect  regions[UNGPU_MAX_REGIONS];
    uint8_t    region_count;
    bool       reproject;
    unGPUReprojection rp;
    uint64_t   changed_pixels;  
} Partial;

typedef struct { bool target, other; } WriteClass;

const char *ungpu_stream_action_str(unGPUStreamAction a)
{
    switch (a) {
    case UNGPU_STREAM_BOTH:                return "micro-pixel+camera";
    case UNGPU_STREAM_MICRO_PIXEL:         return "micro-pixel";
    case UNGPU_STREAM_CAMERA:              return "camera";
    case UNGPU_STREAM_FALLBACK_NO_IMPACT:  return "fallback:no-impact";
    case UNGPU_STREAM_FALLBACK_ORDINARY:   return "fallback:ordinary";
    }
    return "?";
}




static bool partial_init(Partial *p, size_t n)
{
    memset(p, 0, sizeof *p);
    p->in_set    = (uint8_t *)calloc(n ? n : 1, 1);
    p->scissored = (uint8_t *)calloc(n ? n : 1, 1);
    return p->in_set && p->scissored;
}

static void partial_free(Partial *p)
{
    free(p->in_set);
    free(p->scissored);
    memset(p, 0, sizeof *p);
}

static bool is_target(const GirDataset *g, unGPUResourceId id)
{
    return g->has_present_target && ungpu_res_equal(id, g->present_target);
}

static bool is_mandatory_kind(unGPUOpKind k) { return ungpu_op_is_mandatory(k); }

static WriteClass classify_writes(const GirDataset *g, const GirRecord *r)
{
    (void)g;
    WriteClass w = { gir_record_has(r, GIR_ROLE_TARGET_WRITER),
                     gir_record_has(r, GIR_ROLE_INTER_WRITER) };
    return w;
}

static bool reads_target(const GirDataset *g, const GirRecord *r)
{
    (void)g;
    return gir_record_has(r, GIR_ROLE_READS_TARGET);
}




static const char *producers_intact(const GirDataset *y, const uint8_t *in_set)
{
    for (size_t k = 0; k < y->dep_count; k++) {
        const GirDep *e = &y->deps[k];
        if (e->kind != GIR_DEP_RAW) continue;
        const bool consumer_runs = in_set[e->to] || is_mandatory_kind(y->records[e->to].kind);
        const bool producer_runs = in_set[e->from] || is_mandatory_kind(y->records[e->from].kind);
        if (!consumer_runs || producer_runs) continue;
        if (is_target(y, e->res)) continue;              
        const GirResource *res = gir_find_resource(y, e->res);
        if (!res || res->last_writer != e->from) return "producer output is not retained";
    }
    return NULL;
}



static bool target_cleared_first(const GirDataset *y)
{
    const GirResource *t = gir_find_resource(y, y->present_target);
    if (!t || t->first_writer == UNGPU_NO_INDEX) return false;
    return (y->records[t->first_writer].flags & UNGPU_OPF_CLEARS_TARGET) != 0;
}




static void eval_camera(const unGPUConfig *cfg, const unGPUBackendCaps *caps,
                        const GirDataset *x, const GirDataset *y, const GirDelta *d, Partial *p)
{
#define CAM_FAIL(msg) do { p->reason = (msg); return; } while (0)
    p->ok = false;
    if (!cfg->enable_camera) CAM_FAIL("camera unit disabled");
    if (!caps->supports_reproject || !caps->supports_scissor_replay)
        CAM_FAIL("backend lacks reprojection or scissored replay");
    if (x->camera_count > 1 || y->camera_count > 1) CAM_FAIL("multiple camera records: no authoritative pose");
    if (!x->has_camera || !y->has_camera) CAM_FAIL("camera pose not captured");
    const GirRecord *cx = &x->records[x->camera_record];
    const GirRecord *cy = &y->records[y->camera_record];
    if (!cx->camera_valid || !cy->camera_valid) CAM_FAIL("camera pose not decodable");
    if (!d->camera_changed) CAM_FAIL("camera unchanged");
    if (d->structure_changed) CAM_FAIL("operation structure changed");

    const unGPUCameraPose *a = &cx->camera, *b = &cy->camera;
    if (a->projection == UNGPU_PROJ_PERSPECTIVE || b->projection == UNGPU_PROJ_PERSPECTIVE)
        CAM_FAIL("perspective reprojection needs resampling and is not exact");
    if (a->projection != UNGPU_PROJ_PAN_2D || b->projection != UNGPU_PROJ_PAN_2D)
        CAM_FAIL("camera projection model not declared");
    if (fabsf(a->fov_x - b->fov_x) > 1e-6f || fabsf(a->fov_y - b->fov_y) > 1e-6f ||
        a->surface_w != b->surface_w || a->surface_h != b->surface_h)
        CAM_FAIL("projection or surface changed");

    const float dx = b->position[0] - a->position[0];
    const float dy = b->position[1] - a->position[1];
    const float dz = b->position[2] - a->position[2];
    if (sqrtf(dx * dx + dy * dy + dz * dz) > cfg->camera_position_epsilon)
        CAM_FAIL("camera translated: parallax invalidates reuse");
    if (fabsf(b->roll - a->roll) > cfg->camera_roll_epsilon) CAM_FAIL("camera rolled");

    const float dyaw = b->yaw - a->yaw, dpitch = b->pitch - a->pitch;
    if (fabsf(dyaw) > cfg->camera_max_reuse_angle || fabsf(dpitch) > cfg->camera_max_reuse_angle)
        CAM_FAIL("rotation exceeds reuse limit");

    if (!y->has_present_target || !y->has_surface) CAM_FAIL("present target or surface unknown");
    const int32_t W = b->surface_w, H = b->surface_h;
    if (y->surface.x0 != 0 || y->surface.y0 != 0 || y->surface.x1 != W || y->surface.y1 != H)
        CAM_FAIL("camera surface does not match target surface");

    


    size_t writers = 0;
    for (size_t i = 0; i < y->record_count; i++) {
        const GirRecord *r = &y->records[i];
        if (r->kind != UNGPU_OP_PRESENT && reads_target(y, r)) {
            const WriteClass w = classify_writes(y, r);
            if (!(w.target && !w.other)) CAM_FAIL("present target consumed by another pass");
        }
        if (r->kind == UNGPU_OP_DRAW || r->kind == UNGPU_OP_DISPATCH || r->kind == UNGPU_OP_RES_COPY) {
            const WriteClass w = classify_writes(y, r);
            if (!w.target || w.other) CAM_FAIL("frame has intermediate passes");
            p->in_set[i] = 1;
            p->scissored[i] = 1;
            writers++;
        }
    }
    if (writers == 0) CAM_FAIL("no operations write the present target");
    if (!target_cleared_first(y)) CAM_FAIL("target is not fully cleared at the start of the frame");
    { const char *why = producers_intact(y, p->in_set); if (why) CAM_FAIL(why); }

    

    const double fx = -((double)dyaw   / (double)b->fov_x * (double)W);
    const double fy =  ((double)dpitch / (double)b->fov_y * (double)H);
    const int32_t sx = (int32_t)lround(fx), sy = (int32_t)lround(fy);
    const double tol = (double)cfg->camera_shift_tolerance_px;
    if (fabs(fx - (double)sx) > tol || fabs(fy - (double)sy) > tol)
        CAM_FAIL("rotation is not a whole-pixel shift: reprojection would not be exact");

    const int32_t m = cfg->exposed_margin_px;
    p->rp.delta_yaw = dyaw;   p->rp.delta_pitch = dpitch;
    p->rp.fov_x = b->fov_x;   p->rp.fov_y = b->fov_y;
    p->rp.surface_w = W;      p->rp.surface_h = H;
    p->rp.shift_x = sx;       p->rp.shift_y = sy;

    if (sx == 0 && sy == 0) {     
        memset(p->in_set, 0, y->record_count);
        memset(p->scissored, 0, y->record_count);
        p->region_count = 0;
        p->reproject = false;
        p->ok = true;
        return;
    }
    const int32_t ax = sx < 0 ? -sx : sx, ay = sy < 0 ? -sy : sy;
    if ((sx != 0 && ax + m >= W) || (sy != 0 && ay + m >= H))
        CAM_FAIL("exposed strip covers the surface");

    

    int32_t hx0 = 0, hx1 = W;
    if (sx < 0) { p->regions[p->region_count++] = ungpu_rect_make(W + sx - m, 0, W, H); hx1 = W + sx - m; }
    if (sx > 0) { p->regions[p->region_count++] = ungpu_rect_make(0, 0, sx + m, H);     hx0 = sx + m; }
    if (sy > 0) p->regions[p->region_count++] = ungpu_rect_make(hx0, 0, hx1, sy + m);
    if (sy < 0) p->regions[p->region_count++] = ungpu_rect_make(hx0, H + sy - m, hx1, H);
    p->reproject = true;
    p->ok = true;
#undef CAM_FAIL
}








static void eval_micro(const unGPUConfig *cfg, const GirDataset *x, const GirDataset *y,
                       const GirDelta *d, int32_t shift_x, int32_t shift_y, Partial *p)
{
    const size_t ny = y->record_count;
    uint8_t *affected = (uint8_t *)calloc(ny ? ny : 1, 1);
    uint8_t *resflag  = (uint8_t *)calloc(y->resource_count ? y->resource_count : 1, 1);
    unGPURect *chrects = (unGPURect *)calloc(UNGPU_UNION_SWEEP_CAP, sizeof *chrects);
    size_t chrect_n = 0;
    uint64_t choverflow = 0;
    unGPURect R = { 0, 0, 0, 0 };
    const int32_t margin = (shift_x != 0 || shift_y != 0) ? cfg->exposed_margin_px : 0;
    const GirResource *tres = NULL;
    const char *why = NULL;

    


#define COLLECT_RECT(rr) do {                                                        \
        const unGPURect cr_ = ungpu_rect_intersect((rr), y->surface);                 \
        if (!ungpu_rect_empty(cr_)) {                                                \
            if (chrect_n < UNGPU_UNION_SWEEP_CAP) chrects[chrect_n++] = cr_;          \
            else choverflow = ungpu_sat_add_u64(choverflow,                           \
                                                (uint64_t)ungpu_rect_area(cr_));      \
        }                                                                            \
    } while (0)

#define MP_FAIL(msg) do { p->reason = (msg); goto done; } while (0)
    p->ok = false;
    if (!affected || !resflag || !chrects) MP_FAIL("out of memory");
    if (!cfg->enable_micro_pixel) MP_FAIL("micro-pixel unit disabled");
    if (!d->non_camera_change) MP_FAIL("no non-camera changes");
    if (d->structure_changed) MP_FAIL("operation structure changed");
    if (!y->has_present_target || !y->has_surface) MP_FAIL("present target or surface unknown");
    if (!x->has_present_target || !ungpu_res_equal(x->present_target, y->present_target))
        MP_FAIL("present target changed");
    tres = gir_find_resource(y, y->present_target);
    if (!tres) MP_FAIL("present target not referenced");

    for (size_t i = 0; i < ny; i++) {                      
        const GirRecord *r = &y->records[i];
        if (r->kind == UNGPU_OP_PRESENT || !reads_target(y, r)) continue;
        const WriteClass w = classify_writes(y, r);
        if (!(w.target && !w.other)) MP_FAIL("present target consumed by another pass");
    }

    


    for (size_t c = 0; c < d->change_count; c++) {
        const GirChange *ch = &d->changes[c];
        const GirRecord *ry = &y->records[ch->y_index];
        const GirRecord *rx = &x->records[ch->x_index];
        if (ry->kind == UNGPU_OP_SET_CAMERA && rx->kind == UNGPU_OP_SET_CAMERA) continue;
        if (ry->kind != rx->kind) MP_FAIL("operation kind changed");
        if (!(ry->kind == UNGPU_OP_DRAW || ry->kind == UNGPU_OP_DISPATCH ||
              ry->kind == UNGPU_OP_RES_UPDATE || ry->kind == UNGPU_OP_RES_COPY))
            MP_FAIL("changed operation kind is not eligible");
        affected[ch->y_index] = 1;
        if (classify_writes(y, ry).target && ry->region_valid)      
            COLLECT_RECT(ry->region);
        if (classify_writes(x, rx).target) {               
            if (!rx->region_valid) MP_FAIL("previous footprint unknown");
            const unGPURect old = ungpu_rect_translate(rx->region, shift_x, shift_y);
            COLLECT_RECT(old);                             
            R = ungpu_rect_union(R, ungpu_rect_inflate(old, margin));
        }
    }

    

    (void)gir_propagate_affected(y, affected, affected);

    
    for (size_t i = 0; i < ny; i++) {
        if (!affected[i]) continue;
        const GirRecord *r = &y->records[i];
        const WriteClass w = classify_writes(y, r);
        if (w.target && w.other) MP_FAIL("operation writes the target and an intermediate");
        p->in_set[i] = 1;
        if (w.target) {
            if (!r->region_valid) MP_FAIL("affected operation has no reliable footprint");
            R = ungpu_rect_union(R, r->region);
            p->scissored[i] = 1;
        } else {
            for (uint8_t k = 0; k < r->write_count; k++) {
                const GirResource *res = gir_find_resource(y, r->writes[k]);
                if (res) resflag[res - y->resources] = 1;
            }
        }
    }
    R = ungpu_rect_intersect(R, y->surface);
    if (ungpu_rect_empty(R)) {                              
        for (size_t i = 0; i < ny; i++) if (p->scissored[i]) { p->scissored[i] = 0; p->in_set[i] = 0; }
    }

    

    for (size_t ri = 0; ri < y->resource_count; ri++) {
        if (!resflag[ri]) continue;
        const GirResource *res = &y->resources[ri];
        if (res->first_writer == UNGPU_NO_INDEX ||
            !(y->records[res->first_writer].flags & UNGPU_OPF_CLEARS_TARGET))
            MP_FAIL("intermediate resource is not fully rewritten by its first writer");
        for (size_t j = 0; j < ny; j++) {
            const GirRecord *r = &y->records[j];
            for (uint8_t k = 0; k < r->write_count; k++) {
                if (!ungpu_res_equal(r->writes[k], res->id)) continue;
                if (classify_writes(y, r).target) MP_FAIL("intermediate writer also writes the target");
                p->in_set[j] = 1;
                break;
            }
        }
    }

    
    if (!ungpu_rect_empty(R)) {
        if (!target_cleared_first(y)) MP_FAIL("target is not fully cleared at the start of the frame");
        for (size_t j = 0; j < ny; j++) {
            const GirRecord *r = &y->records[j];
            if (!classify_writes(y, r).target || p->in_set[j]) continue;
            if (r->flags & UNGPU_OPF_CLEARS_TARGET) { p->in_set[j] = 1; p->scissored[j] = 1; continue; }
            if (!r->region_valid) MP_FAIL("target writer without a reliable footprint");
            if (ungpu_rect_intersects(r->region, R)) { p->in_set[j] = 1; p->scissored[j] = 1; }
        }
    }

    

    p->changed_pixels = ungpu_sat_add_u64(
            ungpu_rect_union_area(chrects, chrect_n, y->surface), choverflow);
    {
        const uint64_t surf = (uint64_t)ungpu_rect_area(y->surface);
        if (p->changed_pixels > surf) p->changed_pixels = surf;
    }

    
    why = producers_intact(y, p->in_set);
    if (why) MP_FAIL(why);
    if (!ungpu_rect_empty(R) &&
        (double)ungpu_rect_area(R) > (double)cfg->micro_pixel_max_area_fraction *
                                     (double)ungpu_rect_area(y->surface))
        MP_FAIL("affected region too large to benefit");

    if (!ungpu_rect_empty(R)) { p->regions[0] = R; p->region_count = 1; }
    p->ok = true;
done:
    free(affected);
    free(resflag);
    free(chrects);
#undef COLLECT_RECT
#undef MP_FAIL
}




static unGPUStatus build_plan(const GirDataset *y, const uint8_t *in_set, const uint8_t *scissored,
                              const unGPURect *regions, uint8_t region_count,
                              bool reproject, const unGPUReprojection *rp, unGPUZMode mode,
                              unGPUZPlan *plan)
{
    size_t n = 0;
    for (size_t i = 0; i < y->record_count; i++) {
        const unGPUOpKind k = y->records[i].kind;
        if (k == UNGPU_OP_RES_DESTROY) continue;             
        if (is_mandatory_kind(k) || (in_set && in_set[i])) n++;
    }
    unGPUReplayOp *ops = (unGPUReplayOp *)calloc(n ? n : 1, sizeof *ops);
    if (!ops) return UNGPU_ERR_NO_MEMORY;
    size_t w = 0;
    for (size_t i = 0; i < y->record_count; i++) {
        const unGPUOpKind k = y->records[i].kind;
        if (k == UNGPU_OP_RES_DESTROY) continue;
        const bool mandatory = is_mandatory_kind(k);
        if (!mandatory && !(in_set && in_set[i])) continue;
        ops[w].op_index = y->records[i].source_index;
        ops[w].scissored = !mandatory && scissored && scissored[i];
        w++;
    }
    memset(plan, 0, sizeof *plan);
    plan->mode = mode;
    plan->replay = ops;
    plan->replay_count = w;
    for (uint8_t i = 0; i < region_count && i < UNGPU_MAX_REGIONS; i++) plan->regions[i] = regions[i];
    plan->region_count = region_count;
    plan->reproject = reproject;
    if (reproject && rp) plan->reprojection = *rp;
    return UNGPU_OK;
}

static void set_ordinary(unGPUStreamlineResult *out, const char *reason)
{
    free(out->plan.replay);
    memset(&out->plan, 0, sizeof out->plan);
    out->plan.mode = UNGPU_Z_ORDINARY;
    out->action = UNGPU_STREAM_FALLBACK_ORDINARY;
    out->fallback_reason = reason;
    out->changed_pixels = 0;
    out->affected_pixels = 0;
}

void streamline_force_ordinary(unGPUStreamlineResult *r, const char *reason)
{
    if (r) set_ordinary(r, reason);
}

void streamline_result_release(unGPUStreamlineResult *r)
{
    if (!r) return;
    free(r->plan.replay);
    memset(r, 0, sizeof *r);
}

static uint64_t regions_area(const unGPURect *r, uint8_t n)
{
    uint64_t a = 0;
    for (uint8_t i = 0; i < n; i++) a = ungpu_sat_add_u64(a, (uint64_t)ungpu_rect_area(r[i]));
    return a;
}

unGPUStatus streamline_decide(const unGPUConfig *cfg, const unGPUBackendCaps *caps,
                              const GirDataset *x, const GirDataset *y, const GirDelta *d,
                              double dt_seconds, unGPUStreamlineResult *out)
{
    if (!cfg || !caps || !out) return UNGPU_ERR_INVALID_ARG;
    memset(out, 0, sizeof *out);
    out->micro_reason = out->camera_reason = "not evaluated";
    out->plan.mode = UNGPU_Z_ORDINARY;
    out->action = UNGPU_STREAM_FALLBACK_ORDINARY;

    if (!x || !y || !d || !x->valid || !y->valid) { out->fallback_reason = "representation invalid"; return UNGPU_OK; }
    out->record_changes_per_second = dt_seconds > 0.0 ? (double)d->change_count / dt_seconds : 0.0;

    if (x->opaque_count || y->opaque_count) { out->fallback_reason = "opaque operations present"; return UNGPU_OK; }
    if (!caps->supports_retained_results)  { out->fallback_reason = "backend cannot retain results"; return UNGPU_OK; }
    if (!x->has_present_target || !y->has_present_target ||
        !ungpu_res_equal(x->present_target, y->present_target)) {
        out->fallback_reason = "no stable present target";
        return UNGPU_OK;
    }

    unGPUStatus st;
    if (d->identical) {                                       
        out->micro_reason = out->camera_reason = "no changes";
        st = build_plan(y, NULL, NULL, NULL, 0, false, NULL, UNGPU_Z_NO_IMPACT, &out->plan);
        if (st != UNGPU_OK) { set_ordinary(out, "out of memory"); return st; }
        out->action = UNGPU_STREAM_FALLBACK_NO_IMPACT;
        out->fallback_reason = "Y equals X";
        return UNGPU_OK;
    }

    Partial m = { 0 }, c = { 0 };            
    if (!partial_init(&m, y->record_count) || !partial_init(&c, y->record_count)) {
        partial_free(&m);
        partial_free(&c);
        set_ordinary(out, "out of memory");
        return UNGPU_ERR_NO_MEMORY;
    }

    eval_camera(cfg, caps, x, y, d, &c);
    eval_micro(cfg, x, y, d, c.ok ? c.rp.shift_x : 0, c.ok ? c.rp.shift_y : 0, &m);
    out->micro_pixel = m.ok;
    out->camera = c.ok;
    out->micro_reason  = m.ok ? "ok" : m.reason;
    out->camera_reason = c.ok ? "ok" : c.reason;

    st = UNGPU_OK;
    if (d->camera_changed && !c.ok) {
        
        set_ordinary(out, "camera changed without a valid camera update");
    } else if (m.ok && c.ok) {
        

        bool compatible = true;
        uint8_t *in_set = (uint8_t *)calloc(y->record_count ? y->record_count : 1, 1);
        uint8_t *scis   = (uint8_t *)calloc(y->record_count ? y->record_count : 1, 1);
        if (!in_set || !scis) { free(in_set); free(scis); partial_free(&m); partial_free(&c);
                                set_ordinary(out, "out of memory"); return UNGPU_ERR_NO_MEMORY; }
        for (size_t i = 0; i < y->record_count; i++) {
            if (m.in_set[i] && !m.scissored[i]) compatible = false;   
            in_set[i] = (uint8_t)(m.in_set[i] || c.in_set[i]);
            scis[i]   = (uint8_t)(m.scissored[i] || c.scissored[i]);
        }
        unGPURect regs[UNGPU_MAX_REGIONS];
        uint8_t nreg = 0;
        for (uint8_t i = 0; i < c.region_count; i++) regs[nreg++] = c.regions[i];
        if (m.region_count) {
            unGPURect r = m.regions[0];
            bool hit = false;
            for (uint8_t i = 0; i < nreg; i++) if (ungpu_rect_intersects(regs[i], r)) hit = true;
            if (hit) {                                  
                for (uint8_t i = 0; i < nreg; i++) r = ungpu_rect_union(r, regs[i]);
                regs[0] = r; nreg = 1;
            } else if (nreg < UNGPU_MAX_REGIONS) {
                regs[nreg++] = r;
            } else {
                compatible = false;
            }
        }
        if (compatible) {
            st = build_plan(y, in_set, scis, regs, nreg, c.reproject, &c.rp, UNGPU_Z_INCREMENTAL, &out->plan);
            out->action = UNGPU_STREAM_BOTH;
            out->changed_pixels = m.changed_pixels;
            out->affected_pixels = regions_area(regs, nreg);
        } else {
            set_ordinary(out, "micro-pixel and camera updates are incompatible");
        }
        free(in_set); free(scis);
    } else if (m.ok) {
        st = build_plan(y, m.in_set, m.scissored, m.regions, m.region_count, false, NULL,
                        UNGPU_Z_INCREMENTAL, &out->plan);
        out->action = UNGPU_STREAM_MICRO_PIXEL;
        out->changed_pixels = m.changed_pixels;
        out->affected_pixels = regions_area(m.regions, m.region_count);
    } else if (c.ok && !d->non_camera_change) {
        st = build_plan(y, c.in_set, c.scissored, c.regions, c.region_count, c.reproject, &c.rp,
                        UNGPU_Z_INCREMENTAL, &out->plan);
        out->action = UNGPU_STREAM_CAMERA;
        out->changed_pixels = 0;          
        out->affected_pixels = regions_area(c.regions, c.region_count);
    } else if (c.ok) {
        set_ordinary(out, "camera plan cannot cover non-camera changes");
    } else {
        set_ordinary(out, "neither unit can apply the update safely");
    }

    if (st != UNGPU_OK) set_ordinary(out, "plan construction failed");
    partial_free(&m);
    partial_free(&c);
    return st;
}




























static unGPUStatus validate_dataset(const unGPURawDataset *y)
{
    if (!ungpu_dataset_is_submittable(y)) return UNGPU_ERR_VALIDATION;
    if (y->op_count > 0 && y->ops == NULL) return UNGPU_ERR_VALIDATION;
    if (y->op_count > UNGPU_MAX_DATASET_OPS) return UNGPU_ERR_VALIDATION;
    return UNGPU_OK;
}

static unGPUStatus validate_plan(const unGPUZPlan *plan, const unGPURawDataset *y,
                                 const unGPUBackendCaps *caps, const unGPUResourceId *scratch)
{
    if ((unsigned)plan->mode > (unsigned)UNGPU_Z_INCREMENTAL) return UNGPU_ERR_VALIDATION;
    if (plan->mode == UNGPU_Z_ORDINARY) return UNGPU_OK;

    if (!caps->supports_retained_results) return UNGPU_ERR_UNSUPPORTED;
    if (plan->replay_count > 0 && plan->replay == NULL) return UNGPU_ERR_VALIDATION;
    if (plan->replay_count > y->op_count) return UNGPU_ERR_VALIDATION;
    if (plan->region_count > UNGPU_MAX_REGIONS) return UNGPU_ERR_VALIDATION;

    
    for (size_t i = 0; i < y->op_count; i++)
        if (y->ops[i].kind == UNGPU_OP_OPAQUE) return UNGPU_ERR_VALIDATION;

    

    for (uint8_t i = 0; i < plan->region_count; i++) {
        if (ungpu_rect_empty(plan->regions[i])) return UNGPU_ERR_VALIDATION;
        for (uint8_t j = (uint8_t)(i + 1); j < plan->region_count; j++)
            if (ungpu_rect_intersects(plan->regions[i], plan->regions[j])) return UNGPU_ERR_VALIDATION;
    }
    if (plan->reproject) {
        if (!caps->supports_reproject) return UNGPU_ERR_UNSUPPORTED;
        if (!scratch) return UNGPU_ERR_VALIDATION;                 
    }

    const bool no_impact = (plan->mode == UNGPU_Z_NO_IMPACT);
    if (no_impact && (plan->region_count != 0 || plan->reproject)) return UNGPU_ERR_VALIDATION;

    bool presents = false, any_scissored = false;
    for (size_t i = 0; i < plan->replay_count; i++) {
        const unGPUReplayOp *r = &plan->replay[i];
        if (r->op_index >= y->op_count) return UNGPU_ERR_VALIDATION;
        if (i > 0 && r->op_index <= plan->replay[i - 1].op_index)
            return UNGPU_ERR_VALIDATION;                           
        const unGPUOpKind k = y->ops[r->op_index].kind;
        if (k == UNGPU_OP_RES_DESTROY || k == UNGPU_OP_OPAQUE)
            return UNGPU_ERR_VALIDATION;                           
        if (no_impact && (!ungpu_op_is_mandatory(k) || r->scissored))
            return UNGPU_ERR_VALIDATION;                           
        if (k == UNGPU_OP_PRESENT) presents = true;
        if (r->scissored) any_scissored = true;
    }
    if (!presents) return UNGPU_ERR_VALIDATION;                    
    if (any_scissored && (plan->region_count == 0 || !caps->supports_scissor_replay))
        return UNGPU_ERR_VALIDATION;

    
    size_t j = 0;
    for (size_t i = 0; i < y->op_count; i++) {
        while (j < plan->replay_count && plan->replay[j].op_index < i) j++;
        const bool present = j < plan->replay_count && plan->replay[j].op_index == i;
        if (ungpu_op_is_mandatory(y->ops[i].kind) && !present) return UNGPU_ERR_VALIDATION;
    }
    return UNGPU_OK;
}

unGPUStatus dataset_rebuilder_execute(const unGPUZPlan *plan, const unGPURawDataset *y,
                                      const unGPUBackend *be, const unGPUResourceId *scratch,
                                      unGPURebuildResult *out)
{
    if (!plan || !y || !be || !be->submit || !out) return UNGPU_ERR_INVALID_ARG;
    memset(out, 0, sizeof *out);
    out->ops_in_dataset = y->op_count;
    out->mode = UNGPU_Z_ORDINARY;                          

    unGPUStatus st = validate_dataset(y);
    if (st != UNGPU_OK) return st;
    st = validate_plan(plan, y, &be->caps, scratch);
    if (st != UNGPU_OK) return st;

    if (plan->mode == UNGPU_Z_ORDINARY) {                          
        st = be->submit(be->ctx, y, NULL, &out->fence);
        if (st == UNGPU_OK) {
            out->ops_submitted = y->op_count;
            out->mode = UNGPU_Z_ORDINARY;
        }
        return st;
    }

    unGPUUpdateWork work;
    memset(&work, 0, sizeof work);
    work.ops = plan->replay;
    work.op_count = plan->replay_count;
    work.region_count = plan->region_count;
    for (uint8_t i = 0; i < plan->region_count; i++) work.regions[i] = plan->regions[i];
    work.reproject = plan->reproject;
    work.reprojection = plan->reprojection;
    if (scratch) { work.has_scratch = true; work.scratch = *scratch; }

    st = be->submit(be->ctx, y, &work, &out->fence);
    if (st == UNGPU_OK) {
        out->ops_submitted = plan->replay_count;
        out->mode = plan->mode;
        out->incremental = (plan->mode == UNGPU_Z_INCREMENTAL);
    }
    return st;
}


















const char *ungpu_status_str(unGPUStatus s)
{
    switch (s) {
    case UNGPU_OK:                  return "ok";
    case UNGPU_NO_DATA:             return "no data";
    case UNGPU_ERR_INVALID_ARG:     return "invalid argument";
    case UNGPU_ERR_NO_MEMORY:       return "out of memory";
    case UNGPU_ERR_STATE:           return "invalid state";
    case UNGPU_ERR_UNSUPPORTED:     return "unsupported";
    case UNGPU_ERR_BACKEND:         return "graphics backend error";
    case UNGPU_ERR_LIFETIME:        return "resource lifetime violation";
    case UNGPU_ERR_VALIDATION:      return "validation failed";
    case UNGPU_ERR_SESSION_INVALID: return "graphics session invalid";
    }
    return "unknown status";
}

const char *ungpu_op_kind_str(unGPUOpKind k)
{
    static const char *names[] = {
        "draw", "dispatch", "res_create", "res_update", "res_copy",
        "res_destroy", "state_change", "set_camera", "sync", "present", "opaque"
    };
    return (unsigned)k <= (unsigned)UNGPU_OP_OPAQUE ? names[k] : "?";
}

uint64_t ungpu_hash_bytes(const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = 0xcbf29ce484222325ULL;               
    for (size_t i = 0; i < len; i++) { h ^= p[i]; h *= 0x100000001b3ULL; }
    return h;
}

void ungpu_dataset_init(unGPURawDataset *ds)
{
    if (ds) memset(ds, 0, sizeof *ds);
}

void ungpu_dataset_release(unGPURawDataset *ds)
{
    if (!ds) return;
    for (size_t i = 0; i < ds->op_count; i++) free(ds->ops[i].blob);
    free(ds->ops);
    memset(ds, 0, sizeof *ds);
}

bool ungpu_dataset_is_submittable(const unGPURawDataset *ds)
{
    return ds && ds->complete && !ds->capture_failed && !ds->already_forwarded;
}

void ungpu_dataset_mark_forwarded(unGPURawDataset *ds)
{
    if (ds) ds->already_forwarded = true;
}



static bool op_acceptable(const unGPURawOp *op)
{
    if ((unsigned)op->kind > (unsigned)UNGPU_OP_OPAQUE) return false;
    if (op->read_count > UNGPU_MAX_OP_RES || op->write_count > UNGPU_MAX_OP_RES) return false;
    if (op->blob_size > 0 && op->blob == NULL) return false;     
    for (uint8_t i = 0; i < op->read_count; i++)
        if (op->reads[i].id >= UNGPU_SCRATCH_ID_BASE) return false;   
    for (uint8_t i = 0; i < op->write_count; i++)
        if (op->writes[i].id >= UNGPU_SCRATCH_ID_BASE) return false;
    return true;
}

unGPUStatus ungpu_dataset_append(unGPURawDataset *ds, const unGPURawOp *op)
{
    if (!ds || !op) return UNGPU_ERR_INVALID_ARG;
    if (ds->complete) return UNGPU_ERR_STATE;          
    if (!op_acceptable(op)) return UNGPU_ERR_INVALID_ARG;
    


    if (ds->op_count >= UNGPU_MAX_DATASET_OPS) return UNGPU_ERR_NO_MEMORY;

    if (ds->op_count == ds->op_capacity) {
        size_t ncap = ds->op_capacity ? ds->op_capacity * 2 : 64;
        if (ncap > UNGPU_MAX_DATASET_OPS) ncap = UNGPU_MAX_DATASET_OPS;
        unGPURawOp *n = (unGPURawOp *)realloc(ds->ops, ncap * sizeof *n);
        if (!n) return UNGPU_ERR_NO_MEMORY;
        ds->ops = n;
        ds->op_capacity = ncap;
    }

    unGPURawOp *dst = &ds->ops[ds->op_count];
    *dst = *op;
    dst->blob = NULL;
    dst->blob_size = 0;
    if (op->blob && op->blob_size) {
        uint8_t *copy = (uint8_t *)malloc(op->blob_size);
        if (!copy) return UNGPU_ERR_NO_MEMORY;         
        memcpy(copy, op->blob, op->blob_size);
        dst->blob = copy;
        dst->blob_size = op->blob_size;
        if (dst->payload_hash == 0)                    
            dst->payload_hash = ungpu_hash_bytes(copy, dst->blob_size);
    }
    ds->op_count++;
    return UNGPU_OK;
}

void ungpu_capture_init(unGPUCapture *c)
{
    if (!c) return;
    memset(c, 0, sizeof *c);
    c->next_sequence = 1;
}

void ungpu_capture_shutdown(unGPUCapture *c)
{
    if (c) ungpu_dataset_release(&c->current);
}

unGPUStatus ungpu_capture_feed(unGPUCapture *c, const unGPURawOp *op,
                               unGPURawDataset *out, bool *ready)
{
    if (!c || !op || !out || !ready) return UNGPU_ERR_INVALID_ARG;
    *ready = false;
    if (out->ops || out->op_count || out->op_capacity)   
        return UNGPU_ERR_INVALID_ARG;

    unGPUStatus st = ungpu_dataset_append(&c->current, op);
    if (st != UNGPU_OK) c->current.capture_failed = true;  

    if (op->kind == UNGPU_OP_PRESENT) {                  
        c->current.complete     = true;
        c->current.sequence     = c->next_sequence++;
        c->current.timestamp_ns = ungpu_now_ns();
        *out = c->current;                               
        ungpu_dataset_init(&c->current);                 
        *ready = true;
    }
    return st;
}

void ungpu_capture_mark_forwarded(unGPUCapture *c)
{
    if (c) c->current.already_forwarded = true;
}






























static uint64_t float_bits(float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof u);
    return u;
}

static bool pose_is_sane(const unGPUCameraPose *c)
{
    const float v[] = { c->position[0], c->position[1], c->position[2],
                        c->yaw, c->pitch, c->roll, c->fov_x, c->fov_y };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++)
        if (!isfinite(v[i])) return false;
    if ((unsigned)c->projection > (unsigned)UNGPU_PROJ_PERSPECTIVE) return false;
    return c->fov_x > 0.0f && c->fov_y > 0.0f && c->surface_w > 0 && c->surface_h > 0;
}

static bool coord_ok(int32_t v) { return v >= -UNGPU_MAX_COORD && v <= UNGPU_MAX_COORD; }

static bool op_is_valid(const unGPURawOp *op)
{
    if ((unsigned)op->kind > (unsigned)UNGPU_OP_OPAQUE) return false;
    if (op->read_count > UNGPU_MAX_OP_RES || op->write_count > UNGPU_MAX_OP_RES) return false;
    for (uint8_t i = 0; i < op->read_count; i++)
        if (op->reads[i].id >= UNGPU_SCRATCH_ID_BASE) return false;     
    for (uint8_t i = 0; i < op->write_count; i++)
        if (op->writes[i].id >= UNGPU_SCRATCH_ID_BASE) return false;
    if (op->region_valid) {
        const unGPURect *r = &op->region;
        if (r->x1 < r->x0 || r->y1 < r->y0) return false;
        if (!coord_ok(r->x0) || !coord_ok(r->y0) || !coord_ok(r->x1) || !coord_ok(r->y1)) return false;
    }
    return true;
}





static uint64_t record_signature(const GirRecord *r, uint64_t payload_hash, uint64_t size_bytes)
{
    uint64_t h = ungpu_mix64((uint64_t)r->kind + 1u);
    h = ungpu_hash_combine(h, r->flags);
    for (uint8_t i = 0; i < r->read_count; i++)
        h = ungpu_hash_combine(h, ungpu_res_key(r->reads[i]));
    h = ungpu_hash_combine(h, 0x5eedULL);                        
    for (uint8_t i = 0; i < r->write_count; i++)
        h = ungpu_hash_combine(h, ungpu_res_key(r->writes[i]));
    h = ungpu_hash_combine(h, payload_hash);
    h = ungpu_hash_combine(h, size_bytes);
    if (r->kind == UNGPU_OP_SET_CAMERA) {
        h = ungpu_hash_combine(h, r->camera_valid ? 1u : 0u);
        if (r->camera_valid) {
            const unGPUCameraPose *c = &r->camera;
            h = ungpu_hash_combine(h, float_bits(c->position[0]));
            h = ungpu_hash_combine(h, float_bits(c->position[1]));
            h = ungpu_hash_combine(h, float_bits(c->position[2]));
            h = ungpu_hash_combine(h, float_bits(c->yaw));
            h = ungpu_hash_combine(h, float_bits(c->pitch));
            h = ungpu_hash_combine(h, float_bits(c->roll));
            h = ungpu_hash_combine(h, float_bits(c->fov_x));
            h = ungpu_hash_combine(h, float_bits(c->fov_y));
            h = ungpu_hash_combine(h, (uint64_t)(uint32_t)c->surface_w);
            h = ungpu_hash_combine(h, (uint64_t)(uint32_t)c->surface_h);
            h = ungpu_hash_combine(h, (uint64_t)c->projection);
        }
    }
    return h;
}

static GirResource *res_find_or_add(GirDataset *g, unGPUResourceId id)
{
    const uint64_t key = ungpu_res_key(id);
    size_t slot = (size_t)ungpu_mix64(key) & g->res_table_mask;
    for (;;) {
        uint32_t idx = g->res_table[slot];
        if (idx == UNGPU_NO_INDEX) {
            idx = (uint32_t)g->resource_count++;
            GirResource *r = &g->resources[idx];
            memset(r, 0, sizeof *r);
            r->id = id;
            r->first_writer = r->last_writer = UNGPU_NO_INDEX;
            g->res_table[slot] = idx;
            return r;
        }
        if (ungpu_res_key(g->resources[idx].id) == key) return &g->resources[idx];
        slot = (slot + 1) & g->res_table_mask;
    }
}

const GirResource *gir_find_resource(const GirDataset *g, unGPUResourceId id)
{
    if (!g || !g->res_table) return NULL;
    const uint64_t key = ungpu_res_key(id);
    size_t slot = (size_t)ungpu_mix64(key) & g->res_table_mask;
    for (;;) {
        uint32_t idx = g->res_table[slot];
        if (idx == UNGPU_NO_INDEX) return NULL;
        if (ungpu_res_key(g->resources[idx].id) == key) return &g->resources[idx];
        slot = (slot + 1) & g->res_table_mask;
    }
}

static void add_dep(GirDataset *g, GirDepKind kind, uint32_t from, uint32_t to, unGPUResourceId res)
{
    GirDep *d = &g->deps[g->dep_count++];     
    d->kind = kind; d->from = from; d->to = to; d->res = res;
}



static void gir_assign_roles(GirDataset *g)
{
    if (g->has_present_target) {
        GirResource *t = (GirResource *)gir_find_resource(g, g->present_target);
        if (t) t->role |= GIR_RES_TARGET;
    }
    for (size_t i = 0; i < g->record_count; i++) {
        GirRecord *r = &g->records[i];
        uint32_t role = 0;
        const unGPUOpKind k = r->kind;
        if (ungpu_op_is_mandatory(k)) role |= GIR_ROLE_MANDATORY;
        if (k == UNGPU_OP_PRESENT)    role |= GIR_ROLE_PRESENT;
        if (k == UNGPU_OP_SET_CAMERA) role |= GIR_ROLE_CAMERA;
        if (k == UNGPU_OP_RES_DESTROY) role |= GIR_ROLE_DESTROY;
        if (r->opaque)                role |= GIR_ROLE_OPAQUE;
        if (r->flags & UNGPU_OPF_CLEARS_TARGET) role |= GIR_ROLE_CLEARS_TARGET;
        if (k == UNGPU_OP_DRAW || k == UNGPU_OP_DISPATCH ||
            k == UNGPU_OP_RES_UPDATE || k == UNGPU_OP_RES_COPY)
            role |= GIR_ROLE_REPLAYABLE;

        for (uint8_t n = 0; n < r->read_count; n++) {
            if (g->has_present_target && ungpu_res_equal(r->reads[n], g->present_target))
                role |= GIR_ROLE_READS_TARGET;
        }
        for (uint8_t n = 0; n < r->write_count; n++) {
            GirResource *res = (GirResource *)gir_find_resource(g, r->writes[n]);
            if (g->has_present_target && ungpu_res_equal(r->writes[n], g->present_target))
                role |= GIR_ROLE_TARGET_WRITER;
            else
                role |= GIR_ROLE_INTER_WRITER;
            if (!res) continue;
            res->role |= GIR_RES_WRITTEN;
            if (k == UNGPU_OP_RES_CREATE)  res->role |= GIR_RES_CREATED;
            if (k == UNGPU_OP_RES_DESTROY) res->role |= GIR_RES_DESTROYED;
        }
        r->role = role;
    }
}

size_t gir_propagate_affected(const GirDataset *g, const uint8_t *seed, uint8_t *out)
{
    if (!g || !out) return 0;
    const size_t n = g->record_count;
    if (seed) { if (seed != out) memcpy(out, seed, n); }
    else memset(out, 0, n);

    size_t marked = 0;
    for (size_t i = 0; i < n; i++) if (out[i]) marked++;
    


    for (size_t k = 0; k < g->dep_count; k++) {
        const GirDep *e = &g->deps[k];
        if (g->has_present_target && ungpu_res_equal(e->res, g->present_target)) continue;
        if (out[e->from] && !out[e->to]) { out[e->to] = 1; marked++; }
    }
    return marked;
}

void gir_release(GirDataset *g)
{
    if (!g) return;
    free(g->records);
    free(g->deps);
    free(g->resources);
    free(g->res_table);
    memset(g, 0, sizeof *g);
}

unGPUStatus gir_build(GirDataset *g, const unGPURawDataset *raw)
{
    if (!g || !raw) return UNGPU_ERR_INVALID_ARG;
    memset(g, 0, sizeof *g);
    if (!ungpu_dataset_is_submittable(raw)) return UNGPU_ERR_VALIDATION;

    const size_t n = raw->op_count;
    if (n > UNGPU_MAX_DATASET_OPS || (n > 0 && raw->ops == NULL)) return UNGPU_ERR_VALIDATION;

    size_t refs = 0;
    for (size_t i = 0; i < n; i++) {                      
        const unGPURawOp *op = &raw->ops[i];
        if (!op_is_valid(op)) return UNGPU_ERR_VALIDATION;
        refs += (size_t)op->read_count + op->write_count;   
    }

    size_t tcap = 16;
    while (tcap < refs * 2 + 2) tcap <<= 1;               

    g->records   = (GirRecord *)calloc(n ? n : 1, sizeof *g->records);
    g->deps      = (GirDep *)calloc(refs ? refs : 1, sizeof *g->deps);    
    g->resources = (GirResource *)calloc(refs ? refs : 1, sizeof *g->resources);
    g->res_table = (uint32_t *)malloc(tcap * sizeof *g->res_table);
    if (!g->records || !g->deps || !g->resources || !g->res_table) {
        gir_release(g);
        return UNGPU_ERR_NO_MEMORY;
    }
    memset(g->res_table, 0xFF, tcap * sizeof *g->res_table);   
    g->res_table_mask = tcap - 1;
    g->record_count   = n;
    g->dataset_sequence = raw->sequence;
    g->camera_record  = UNGPU_NO_INDEX;

    for (size_t i = 0; i < n; i++) {
        const unGPURawOp *op = &raw->ops[i];
        GirRecord *r = &g->records[i];
        const uint32_t seq = (uint32_t)i;

        r->kind = op->kind;
        r->flags = op->flags;
        r->source_index = seq;
        r->read_count = op->read_count;
        r->write_count = op->write_count;
        memcpy(r->reads, op->reads, sizeof r->reads);
        memcpy(r->writes, op->writes, sizeof r->writes);
        r->region = op->region;
        r->region_valid = op->region_valid;
        r->opaque = (op->kind == UNGPU_OP_OPAQUE);
        if (r->opaque) g->opaque_count++;

        if (op->kind == UNGPU_OP_SET_CAMERA) {
            r->camera = op->camera;
            r->camera_valid = op->camera_valid && pose_is_sane(&op->camera);
            if (g->camera_count++ == 0) g->camera_record = seq;
        }
        r->sig = record_signature(r, op->payload_hash, op->size_bytes);

        for (uint8_t k = 0; k < r->read_count; k++) {
            GirResource *res = res_find_or_add(g, r->reads[k]);
            if (res->last_writer != UNGPU_NO_INDEX)
                add_dep(g, GIR_DEP_RAW, res->last_writer, seq, r->reads[k]);
        }
        for (uint8_t k = 0; k < r->write_count; k++) {
            GirResource *res = res_find_or_add(g, r->writes[k]);
            if (res->last_writer != UNGPU_NO_INDEX)
                add_dep(g, GIR_DEP_WAW, res->last_writer, seq, r->writes[k]);
            if (res->first_writer == UNGPU_NO_INDEX) res->first_writer = seq;
            res->last_writer = seq;
        }
    }

    
    g->has_camera = (g->camera_count == 1);

    
    for (size_t i = 0; i < n && !g->has_present_target; i++) {
        const GirRecord *r = &g->records[i];
        if (r->kind == UNGPU_OP_PRESENT && r->read_count > 0) {
            g->has_present_target = true;
            g->present_target = r->reads[0];
        }
    }
    if (g->has_present_target) {
        const GirResource *t = gir_find_resource(g, g->present_target);
        if (t) {
            


            if (t->first_writer != UNGPU_NO_INDEX) {
                const GirRecord *fw = &g->records[t->first_writer];
                bool ok = (fw->flags & UNGPU_OPF_CLEARS_TARGET) && fw->region_valid &&
                          !ungpu_rect_empty(fw->region) && fw->region.x0 == 0 && fw->region.y0 == 0;
                if (ok && g->has_camera && g->records[g->camera_record].camera_valid) {
                    const unGPUCameraPose *c = &g->records[g->camera_record].camera;
                    ok = fw->region.x1 == c->surface_w && fw->region.y1 == c->surface_h;
                }
                if (ok) { g->has_surface = true; g->surface = fw->region; }
            }
        }
    }
    gir_assign_roles(g);
    g->valid = true;
    return UNGPU_OK;
}

void gir_delta_release(GirDelta *d)
{
    if (!d) return;
    free(d->changes);
    memset(d, 0, sizeof *d);
}

static void delta_add(GirDelta *d, GirChangeKind kind, uint32_t xi, uint32_t yi)
{
    GirChange *c = &d->changes[d->change_count++];    
    c->kind = kind; c->x_index = xi; c->y_index = yi;
}

unGPUStatus gir_compare(const GirDataset *x, const GirDataset *y, GirDelta *d)
{
    if (!d) return UNGPU_ERR_INVALID_ARG;
    memset(d, 0, sizeof *d);
    if (!x || !y || !x->valid || !y->valid) return UNGPU_ERR_INVALID_ARG;

    const size_t nx = x->record_count, ny = y->record_count;
    const size_t minn = nx < ny ? nx : ny;

    size_t p = 0;
    while (p < minn && x->records[p].sig == y->records[p].sig) p++;
    size_t s = 0;
    while (s < minn - p && x->records[nx - 1 - s].sig == y->records[ny - 1 - s].sig) s++;

    d->prefix_len = p;
    d->suffix_len = s;
    d->structure_changed = (nx != ny);
    d->identical = (nx == ny && p == nx);
    if (d->identical) return UNGPU_OK;

    const size_t cap = nx > ny ? nx : ny;
    d->changes = (GirChange *)calloc(cap ? cap : 1, sizeof *d->changes);
    if (!d->changes) return UNGPU_ERR_NO_MEMORY;

    const size_t mx = nx - p - s, my = ny - p - s;
    const size_t common = mx < my ? mx : my;
    for (size_t i = 0; i < common; i++) {
        const size_t xi = p + i, yi = p + i;
        if (x->records[xi].sig != y->records[yi].sig)
            delta_add(d, GIR_CHG_MODIFIED, (uint32_t)xi, (uint32_t)yi);
    }
    for (size_t i = common; i < my; i++) delta_add(d, GIR_CHG_ADDED,   UNGPU_NO_INDEX, (uint32_t)(p + i));
    for (size_t i = common; i < mx; i++) delta_add(d, GIR_CHG_REMOVED, (uint32_t)(p + i), UNGPU_NO_INDEX);

    for (size_t i = 0; i < d->change_count; i++) {
        const GirChange *c = &d->changes[i];
        const GirRecord *rx = c->x_index != UNGPU_NO_INDEX ? &x->records[c->x_index] : NULL;
        const GirRecord *ry = c->y_index != UNGPU_NO_INDEX ? &y->records[c->y_index] : NULL;
        const bool cam = (rx && rx->kind == UNGPU_OP_SET_CAMERA) ||
                         (ry && ry->kind == UNGPU_OP_SET_CAMERA);
        const bool other = (rx && rx->kind != UNGPU_OP_SET_CAMERA) ||
                           (ry && ry->kind != UNGPU_OP_SET_CAMERA);
        if (cam)   d->camera_changed = true;
        if (other) d->non_camera_change = true;
    }
    return UNGPU_OK;
}






















#define SPIN_NS 200000ULL      

uint64_t ungpu_now_ns(void)
{
#ifdef _WIN32
    static LARGE_INTEGER freq;
    static int use_qpc = -1;
    if (use_qpc < 0) use_qpc = QueryPerformanceFrequency(&freq) && freq.QuadPart > 0;
    if (use_qpc) {
        LARGE_INTEGER c;
        if (QueryPerformanceCounter(&c))
            return (uint64_t)((double)c.QuadPart * 1e9 / (double)freq.QuadPart);
    }
    return (uint64_t)GetTickCount64() * 1000000ULL;      
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
#endif
}

void ungpu_sleep_ns(uint64_t ns)
{
#ifdef _WIN32
    Sleep((DWORD)(ns / 1000000ULL));
#else
    struct timespec req, rem;
    req.tv_sec = (time_t)(ns / 1000000000ULL);
    req.tv_nsec = (long)(ns % 1000000000ULL);
    while (nanosleep(&req, &rem) != 0) {
        if (errno != EINTR) return;                    
        req = rem;
    }
#endif
}

unGPUStatus gov_init(unGPUGovernor *g, double target_loops_per_second)
{
    if (!g) return UNGPU_ERR_INVALID_ARG;
    memset(g, 0, sizeof *g);
    g->start_ns = g->deadline_ns = g->last_ns = ungpu_now_ns();
    if (target_loops_per_second == 0.0) return UNGPU_OK;                   
    if (!isfinite(target_loops_per_second) || target_loops_per_second < 0.0 ||
        target_loops_per_second > UNGPU_GOV_MAX_HZ)
        return UNGPU_ERR_INVALID_ARG;                                      
    g->enabled = true;
    g->target_hz = target_loops_per_second;
    g->interval_ns = (uint64_t)(1e9 / target_loops_per_second);            
    if (g->interval_ns == 0) g->interval_ns = 1;
    return UNGPU_OK;
}

void gov_wait(unGPUGovernor *g)
{
    if (g->enabled) {
        const uint64_t now = ungpu_now_ns();
        g->deadline_ns += g->interval_ns;
        if (now < g->deadline_ns) {
            const uint64_t remain = g->deadline_ns - now;
            if (remain > SPIN_NS) ungpu_sleep_ns(remain - SPIN_NS);
            while (ungpu_now_ns() < g->deadline_ns) {  }
        } else if (now - g->deadline_ns > g->interval_ns) {
            g->deadline_ns = now;                      
        }
    }
    g->loops++;
    g->last_ns = ungpu_now_ns();
}

void gov_note_presented(unGPUGovernor *g, uint64_t presented_total)
{
    const uint64_t now = ungpu_now_ns();
    if (!g->present_seen) {
        g->present_seen = true;
        g->present_first = presented_total;
        g->present_first_ns = now;
    }
    g->present_last = presented_total;
    g->present_last_ns = now;
}

double gov_loop_rate(const unGPUGovernor *g)
{
    const uint64_t span = g->last_ns - g->start_ns;
    return (g->loops && span) ? (double)g->loops * 1e9 / (double)span : 0.0;
}

double gov_present_rate(const unGPUGovernor *g)
{
    if (!g->present_seen || g->present_last_ns <= g->present_first_ns) return 0.0;
    const double dt = (double)(g->present_last_ns - g->present_first_ns) * 1e-9;
    return (double)(g->present_last - g->present_first) / dt;
}

#endif 
#endif 
