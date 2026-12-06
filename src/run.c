










#define UNGPU_LIB_DECLARATIONS_ONLY
#define UNGPU_UI_DECLARATIONS_ONLY
#include "lib.c"
#include "ui.c"       

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>









#define SIM_W 64
#define SIM_H 36
#define SIM_TARGET_ID 1u
#define SIM_SHADOW_ID 2u
#define SIM_TEXTURE_ID 3u
#define SIM_MAX_OBJECTS 8

typedef struct { int32_t x, y, w, h; uint32_t color; } SimObject;   

typedef struct {
    bool      camera_enabled;
    int32_t   cam_yaw_px, cam_pitch_px;     
    float     cam_yaw_sub_px;               
    bool      cam_pose_override;            
    float     cam_yaw, cam_pitch;           
    float     cam_fov_x, cam_fov_y;         

    unGPUProjection projection;             
    SimObject objects[SIM_MAX_OBJECTS];     size_t object_count;
    bool      shadow_pass;  uint32_t shadow_param;
    bool      shadow_overwrite;             
    uint32_t  transient_id;                 
    bool      inject_opaque;
} SimScene;

typedef struct {                            
    uint32_t    skip;                       
    uint32_t    count;                      
    unGPUStatus status;                     
} SimSubmitFault;



#define SIM_LOG_MAX 1024
typedef struct {
    uint64_t sequence;        
    uint64_t fence;           
    bool     ordinary;        
    bool     accepted;
    size_t   ops_executed;    
    size_t   dataset_ops;     
} SimSubmission;



typedef struct {
    uint64_t submits_ordinary;              
    uint64_t submits_update;                
    uint64_t max_fence, completed_fence;
} unGPUSimStats;

size_t         ungpu_sim_submission_count(const unGPUBackend *be);
bool           ungpu_sim_submission(const unGPUBackend *be, size_t index, SimSubmission *out);
uint64_t       ungpu_sim_forwarded_ops(const unGPUBackend *be);


unGPUStatus    ungpu_sim_forward(void *sim_ctx, const unGPURawOp *op);


void           ungpu_sim_capture_begin(unGPUCapture *c, unGPUBackend *be);
void           ungpu_sim_capture_end(const unGPUCapture *c);

unGPUBackend  *ungpu_sim_backend_create(uint32_t fence_latency);
void           ungpu_sim_backend_destroy(unGPUBackend *be);
unGPUStatus    ungpu_sim_enqueue(unGPUBackend *be, unGPURawDataset *ds);   
void           ungpu_sim_set_session_valid(unGPUBackend *be, bool valid);
const uint32_t *ungpu_sim_display(const unGPUBackend *be);
uint64_t       ungpu_sim_destroyed_count(const unGPUBackend *be);
void           ungpu_sim_inject_submit_fault(unGPUBackend *be, SimSubmitFault f);
void           ungpu_sim_scene_defaults(SimScene *s);
unGPUStatus    ungpu_sim_build_dataset(const SimScene *s, unGPURawDataset *out);
unGPUStatus    ungpu_sim_render_reference(const unGPURawDataset *ds, uint32_t *fb_out);
unGPUStatus    ungpu_sim_demo_scenario(unGPUBackend *be, size_t frames);





























void ungpu_config_defaults(unGPUConfig *c)
{
    memset(c, 0, sizeof *c);
    c->target_loops_per_second = 0.0;
    c->enable_micro_pixel = true;
    c->enable_camera = false;                    
    c->camera_max_reuse_angle = 0.35f;
    c->camera_position_epsilon = 1e-4f;
    c->camera_roll_epsilon = 1e-4f;
    c->camera_shift_tolerance_px = 1e-3f;
    c->exposed_margin_px = 2;
    c->micro_pixel_max_area_fraction = 0.5f;
    c->baseline_sample_interval = 0;
    c->full_refresh_interval = 600;
}

unGPUStatus ungpu_config_validate(const unGPUConfig *c)
{
    if (!c) return UNGPU_ERR_INVALID_ARG;
    if (!isfinite(c->target_loops_per_second) || c->target_loops_per_second < 0.0 ||
        (c->target_loops_per_second > 0.0 && c->target_loops_per_second < UNGPU_GOV_MIN_HZ) ||
        c->target_loops_per_second > UNGPU_GOV_MAX_HZ) return UNGPU_ERR_INVALID_ARG;
    if (!isfinite(c->camera_max_reuse_angle) || c->camera_max_reuse_angle < 0.0f ||
        c->camera_max_reuse_angle > 1.5f) return UNGPU_ERR_INVALID_ARG;
    if (!isfinite(c->camera_position_epsilon) || c->camera_position_epsilon < 0.0f) return UNGPU_ERR_INVALID_ARG;
    if (!isfinite(c->camera_roll_epsilon) || c->camera_roll_epsilon < 0.0f) return UNGPU_ERR_INVALID_ARG;
    if (!isfinite(c->camera_shift_tolerance_px) || c->camera_shift_tolerance_px < 0.0f ||
        c->camera_shift_tolerance_px > 0.5f) return UNGPU_ERR_INVALID_ARG;
    if (c->exposed_margin_px < 0 || c->exposed_margin_px > 4096) return UNGPU_ERR_INVALID_ARG;
    if (!isfinite(c->micro_pixel_max_area_fraction) || c->micro_pixel_max_area_fraction < 0.0f ||
        c->micro_pixel_max_area_fraction > 1.0f) return UNGPU_ERR_INVALID_ARG;
    return UNGPU_OK;
}

unGPUStatus ungpu_backend_validate(const unGPUBackend *be)
{
    if (!be) return UNGPU_ERR_INVALID_ARG;
    if (!be->session_valid || !be->next_dataset || !be->submit ||
        !be->completed_fence || !be->wait_idle || !be->destroy_resource)
        return UNGPU_ERR_INVALID_ARG;                    
    if (be->caps.supports_gpu_timing && !be->gpu_time_ns) return UNGPU_ERR_INVALID_ARG;
    if (be->caps.supports_reproject && !be->create_scratch) return UNGPU_ERR_INVALID_ARG;
    return UNGPU_OK;
}

void ungpu_backend_destroy(unGPUBackend *be)
{
    if (be && be->destroy) be->destroy(be);
}

const char *ungpu_runtime_state_str(unGPURuntimeState s)
{
    switch (s) {
    case UNGPU_RT_IDLE:    return "idle";
    case UNGPU_RT_RUNNING: return "running";
    case UNGPU_RT_STOPPED: return "stopped";
    case UNGPU_RT_FAILED:  return "failed";
    }
    return "?";
}

unGPUStatus ungpu_runtime_init(unGPURuntime *rt, const unGPUConfig *cfg, unGPUBackend *backend)
{
    if (!rt) return UNGPU_ERR_INVALID_ARG;
    memset(rt, 0, sizeof *rt);
    unGPUStatus st = ungpu_config_validate(cfg);
    if (st != UNGPU_OK) return st;
    st = ungpu_backend_validate(backend);
    if (st != UNGPU_OK) return st;

    rt->config = *cfg;
    rt->backend = backend;
    ungpu_metrics_init(&rt->metrics);
    st = mem_init(&rt->mem, backend);
    if (st != UNGPU_OK) { memset(rt, 0, sizeof *rt); return st; }
    st = gov_init(&rt->gov, cfg->target_loops_per_second);
    if (st != UNGPU_OK) { mem_shutdown(&rt->mem); memset(rt, 0, sizeof *rt); return st; }
    return UNGPU_OK;
}

unGPUStatus ungpu_runtime_start(unGPURuntime *rt)
{
    if (!rt || rt->state != UNGPU_RT_IDLE || !rt->backend) return UNGPU_ERR_STATE;
    if (rt->backend->attach) {
        unGPUStatus st = rt->backend->attach(rt->backend->ctx);
        if (st != UNGPU_OK) { rt->state = UNGPU_RT_FAILED; return st; }   
    }
    rt->state = UNGPU_RT_RUNNING;
    gov_init(&rt->gov, rt->config.target_loops_per_second);
    return UNGPU_OK;
}

static void invalidate_baseline(unGPURuntime *rt)
{
    if (rt->have_baseline) rt->metrics.baseline_losses++;
    gir_release(&rt->gir_x);
    rt->have_baseline = false;
    mem_sync_owner_refs(&rt->mem, UNGPU_OWNER_X, NULL);       
    mem_sync_owner_refs(&rt->mem, UNGPU_OWNER_Y, NULL);
    mem_sync_owner_refs(&rt->mem, UNGPU_OWNER_Z, NULL);
}

void ungpu_runtime_stop(unGPURuntime *rt)
{
    if (!rt || !rt->backend || rt->state == UNGPU_RT_STOPPED) return;   
    const bool attached = (rt->state == UNGPU_RT_RUNNING);
    if (rt->backend->wait_idle) rt->backend->wait_idle(rt->backend->ctx);
    if (rt->backend->error_count) rt->metrics.lifetime_errors = rt->backend->error_count(rt->backend->ctx);
    invalidate_baseline(rt);
    mem_collect(&rt->mem);
    mem_shutdown(&rt->mem);                                   
    if (attached && rt->backend->detach) rt->backend->detach(rt->backend->ctx);
    rt->state = UNGPU_RT_STOPPED;
}

void ungpu_runtime_status(const unGPURuntime *rt, unGPURuntimeStatus *out)
{
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (!rt || !rt->backend) return;
    const unGPUBackend *be = rt->backend;
    out->state = rt->state;
    out->graphics_path_active = rt->state == UNGPU_RT_RUNNING;
    out->session_valid = be->session_valid(be->ctx);
    out->baseline_exists = rt->have_baseline;
    out->y_in_progress = rt->processing_y;
    out->z_constructed = rt->last_cycle_z_built;
    out->optimizing = rt->last_cycle_optimized;
    out->gpu_in_flight = be->completed_fence(be->ctx) < rt->last_fence;
}




static bool track_dataset(unGPURuntime *rt, const unGPURawDataset *raw)
{
    if (mem_track_raw(&rt->mem, raw) == UNGPU_OK) return true;
    rt->metrics.bookkeeping_errors++;
    return false;
}



static void request_destroys(unGPURuntime *rt, const unGPURawDataset *raw)
{
    for (size_t i = 0; i < raw->op_count; i++) {
        const unGPURawOp *op = &raw->ops[i];
        if (op->kind != UNGPU_OP_RES_DESTROY) continue;
        for (uint8_t k = 0; k < op->write_count; k++)
            if (mem_request_release(&rt->mem, op->writes[k]) != UNGPU_OK)
                rt->metrics.bookkeeping_errors++;
    }
}



static bool promote(unGPURuntime *rt, GirDataset *y)
{
    if (mem_sync_owner_refs(&rt->mem, UNGPU_OWNER_X, y) != UNGPU_OK) {
        rt->metrics.bookkeeping_errors++;
        invalidate_baseline(rt);
        gir_release(y);
        return false;
    }
    gir_release(&rt->gir_x);
    rt->gir_x = *y;
    memset(y, 0, sizeof *y);
    rt->have_baseline = true;
    mem_sync_owner_refs(&rt->mem, UNGPU_OWNER_Y, NULL);
    mem_sync_owner_refs(&rt->mem, UNGPU_OWNER_Z, NULL);
    return true;
}

static void sample_vram(unGPURuntime *rt)
{
    unGPUMemStats ms;
    mem_get_stats(&rt->mem, &ms);
    rt->metrics.vram_sum += ms.bytes_tracked;
    rt->metrics.vram_samples++;
    if (ms.bytes_tracked_peak > rt->metrics.vram_peak) rt->metrics.vram_peak = ms.bytes_tracked_peak;
}




static bool fence_advances(const unGPURuntime *rt, uint64_t fence)
{
    return fence != 0 && fence > rt->last_fence;
}

static void finish_cycle(unGPURuntime *rt, unGPUCycleInfo *info, uint64_t t0, uint64_t fence,
                         bool forced_baseline)
{
    const unGPUBackend *be = rt->backend;
    unGPUMetrics *m = &rt->metrics;
    info->cpu_ns = ungpu_now_ns() - t0;
    if (be->caps.supports_gpu_timing && be->gpu_time_ns) info->gpu_ns = be->gpu_time_ns(be->ctx, fence);

    m->cycles++;
    m->ops_total += info->ops_total;
    m->ops_submitted += info->ops_submitted;
    m->dirty_pixels_total = ungpu_sat_add_u64(m->dirty_pixels_total, info->dirty_pixels);
    m->cpu_ns_total += info->cpu_ns;
    if (info->cpu_ns > m->cpu_ns_max) m->cpu_ns_max = info->cpu_ns;
    if (info->gpu_ns) {
        if (info->submitted_mode == UNGPU_Z_INCREMENTAL || info->submitted_mode == UNGPU_Z_NO_IMPACT) {
            m->gpu_ns_incremental += info->gpu_ns; m->gpu_samples_incremental++;
        } else {
            m->gpu_ns_ordinary += info->gpu_ns; m->gpu_samples_ordinary++;
            if (forced_baseline) { m->gpu_ns_baseline += info->gpu_ns; m->gpu_samples_baseline++; }
        }
    }
    ungpu_metrics_note_cycle_time(m, ungpu_now_ns());
    if (be->presented_count) gov_note_presented(&rt->gov, be->presented_count(be->ctx));
    rt->last_fence = fence;
    mem_collect(&rt->mem);
    sample_vram(rt);
}




static unGPUStatus execute_plan(unGPURuntime *rt, const unGPUZPlan *plan, const unGPURawDataset *raw,
                                const unGPUResourceId *scratch, unGPURebuildResult *rr)
{
    unGPUStatus st = dataset_rebuilder_execute(plan, raw, rt->backend, scratch, rr);
    if (st != UNGPU_OK) return st;
    if (!fence_advances(rt, rr->fence)) {
        rt->backend->wait_idle(rt->backend->ctx);           
        return UNGPU_ERR_BACKEND;
    }
    return UNGPU_OK;
}




static unGPUStatus run_ordinary(unGPURuntime *rt, const unGPURawDataset *raw, unGPUCycleInfo *info,
                                uint64_t t0, const char *reason)
{
    unGPUZPlan plan;
    unGPURebuildResult rr;
    memset(&plan, 0, sizeof plan);                         
    if (rt->have_baseline) info->baseline_lost = true;
    invalidate_baseline(rt);
    track_dataset(rt, raw);                                
    info->reason = reason;
    info->decision = UNGPU_STREAM_FALLBACK_ORDINARY;

    unGPUStatus st = execute_plan(rt, &plan, raw, NULL, &rr);
    if (st != UNGPU_OK) return st;                         
    mem_note_raw_submission(&rt->mem, raw, rr.fence);      
    request_destroys(rt, raw);
    info->submitted = true;
    info->submitted_mode = UNGPU_Z_ORDINARY;
    info->ops_submitted = rr.ops_submitted;
    rt->metrics.fallback_cycles++;
    finish_cycle(rt, info, t0, rr.fence, false);
    return UNGPU_OK;
}


unGPUStatus ungpu_runtime_step(unGPURuntime *rt, unGPUCycleInfo *info)
{
    unGPUCycleInfo local;
    if (!info) info = &local;
    memset(info, 0, sizeof *info);
    if (!rt || rt->state != UNGPU_RT_RUNNING) return UNGPU_ERR_STATE;
    unGPUBackend *be = rt->backend;

    
    if (!be->session_valid(be->ctx)) {
        if (rt->have_baseline) info->baseline_lost = true;
        invalidate_baseline(rt);
        rt->last_sequence = 0;                             
        rt->last_fence = 0;
        mem_reset_fences(&rt->mem);
        info->session_invalid = true;
        return UNGPU_ERR_SESSION_INVALID;
    }

    unGPURawDataset raw;
    ungpu_dataset_init(&raw);
    unGPUStatus st = be->next_dataset(be->ctx, &raw);
    if (st != UNGPU_OK) { ungpu_dataset_release(&raw); return st; }

    const uint64_t t0 = ungpu_now_ns();
    info->had_dataset = true;
    info->ops_total = raw.op_count;
    rt->cycle++;
    rt->processing_y = true;
    rt->last_cycle_z_built = false;
    rt->last_cycle_optimized = false;

    

    if (raw.sequence == 0 || raw.sequence <= rt->last_sequence) {
        rt->metrics.refused_datasets++;
        info->reason = "refused: dataset sequence is not newer than the last one";
        rt->processing_y = false;
        ungpu_dataset_release(&raw);
        return UNGPU_ERR_VALIDATION;
    }
    rt->last_sequence = raw.sequence;

    


    if (raw.forwarded) {
        rt->metrics.forwarded_datasets++;
        if (rt->have_baseline) info->baseline_lost = true;
        invalidate_baseline(rt);
        info->forwarded = true;
        info->reason = "forwarded by the capture side: not submitted";
        rt->processing_y = false;
        ungpu_dataset_release(&raw);
        return UNGPU_OK;
    }

    


    if (raw.corrupt) {
        rt->metrics.corrupt_datasets++;
        if (rt->have_baseline) info->baseline_lost = true;
        invalidate_baseline(rt);
        info->reason = "refused: dataset was flagged corrupt";
        rt->processing_y = false;
        ungpu_dataset_release(&raw);
        return UNGPU_ERR_VALIDATION;
    }

    
    if (!raw.complete) {
        rt->metrics.refused_datasets++;
        if (rt->have_baseline) info->baseline_lost = true;
        invalidate_baseline(rt);
        info->reason = "refused: dataset is not complete";
        rt->processing_y = false;
        ungpu_dataset_release(&raw);
        return UNGPU_ERR_VALIDATION;
    }

    

    if (mem_creates_tracked_identity(&rt->mem, &raw)) {
        rt->metrics.refused_datasets++;
        if (rt->have_baseline) info->baseline_lost = true;
        invalidate_baseline(rt);
        info->reason = "refused: a resource identity was reused without a new generation";
        rt->processing_y = false;
        ungpu_dataset_release(&raw);
        return UNGPU_ERR_LIFETIME;
    }

    double dt = 0.0;                                       
    if (raw.timestamp_ns && rt->last_dataset_ts_ns && raw.timestamp_ns > rt->last_dataset_ts_ns)
        dt = (double)(raw.timestamp_ns - rt->last_dataset_ts_ns) * 1e-9;
    rt->last_dataset_ts_ns = raw.timestamp_ns;

    GirDataset y;
    GirDelta delta;
    unGPUStreamlineResult sr;
    unGPURebuildResult rr;
    unGPUResourceId scratch = { 0, 0 };
    bool has_scratch = false, forced_baseline = false;
    const char *bail = NULL;
    unGPUStatus result = UNGPU_OK;
    memset(&y, 0, sizeof y);
    memset(&delta, 0, sizeof delta);
    memset(&sr, 0, sizeof sr);
    memset(&rr, 0, sizeof rr);

    
    const bool tracked = track_dataset(rt, &raw);
    st = gir_build(&y, &raw);
    if (st != UNGPU_OK) { bail = "representation failed"; goto ordinary; }
    if (!tracked)       { bail = "bookkeeping failed";    goto ordinary; }

    
    if (!rt->have_baseline) {
        unGPUZPlan plan;
        memset(&plan, 0, sizeof plan);
        st = execute_plan(rt, &plan, &raw, NULL, &rr);
        if (st != UNGPU_OK) { result = st; goto done; }
        mem_note_raw_submission(&rt->mem, &raw, rr.fence);
        request_destroys(rt, &raw);
        const bool kept = promote(rt, &y);
        info->submitted = true;
        info->was_baseline = true;
        info->baseline_lost = !kept;
        info->decision = UNGPU_STREAM_FALLBACK_ORDINARY;
        info->submitted_mode = UNGPU_Z_ORDINARY;
        info->ops_submitted = rr.ops_submitted;
        info->reason = kept ? "initial baseline" : "baseline not retained: bookkeeping failed";
        rt->metrics.baseline_cycles++;
        finish_cycle(rt, info, t0, rr.fence, false);
        goto done;
    }

    
    if (mem_sync_owner_refs(&rt->mem, UNGPU_OWNER_Y, &y) != UNGPU_OK) {
        rt->metrics.bookkeeping_errors++;
        bail = "bookkeeping failed";
        goto ordinary;
    }
    st = gir_compare(&rt->gir_x, &y, &delta);
    if (st == UNGPU_OK) {
        st = streamline_decide(&rt->config, &be->caps, &rt->gir_x, &y, &delta, dt, &sr);
        if (st != UNGPU_OK) { streamline_result_release(&sr); memset(&sr, 0, sizeof sr);
                              streamline_force_ordinary(&sr, "decision failed"); }
    } else {
        gir_delta_release(&delta);
        memset(&sr, 0, sizeof sr);
        streamline_force_ordinary(&sr, "comparison failed");
    }
    info->decision = sr.action;
    info->micro_reason = sr.micro_reason;
    info->camera_reason = sr.camera_reason;
    info->changes = delta.change_count;
    info->record_changes_per_second = sr.record_changes_per_second;
    info->reason = sr.fallback_reason ? sr.fallback_reason
                                      : (sr.micro_pixel ? sr.micro_reason : sr.camera_reason);

    
    {
        const unGPUConfig *cfg = &rt->config;
        const char *force = NULL;
        if (cfg->baseline_sample_interval && rt->cycle % cfg->baseline_sample_interval == 0)
            { force = "baseline GPU sample"; forced_baseline = true; }
        else if (cfg->full_refresh_interval && rt->cycle % cfg->full_refresh_interval == 0)
            force = "periodic full refresh";
        if (force && sr.plan.mode != UNGPU_Z_ORDINARY) {
            streamline_force_ordinary(&sr, force);
            info->reason = force;
        } else {
            forced_baseline = false;
        }
    }
    if (mem_sync_owner_refs(&rt->mem, UNGPU_OWNER_Z, &y) != UNGPU_OK) {   
        rt->metrics.bookkeeping_errors++;
        bail = "bookkeeping failed";
        goto ordinary;
    }

    
    if (sr.plan.mode == UNGPU_Z_INCREMENTAL && sr.plan.reproject) {
        const uint64_t bytes = (uint64_t)sr.plan.reprojection.surface_w *
                               (uint64_t)sr.plan.reprojection.surface_h * 4u;
        if (mem_acquire_scratch(&rt->mem, bytes, &scratch) == UNGPU_OK) {
            has_scratch = true;
        } else {
            streamline_force_ordinary(&sr, "reprojection target unavailable");
            info->reason = "reprojection target unavailable";
        }
    }

    
    st = execute_plan(rt, &sr.plan, &raw, has_scratch ? &scratch : NULL, &rr);
    if (st != UNGPU_OK && sr.plan.mode != UNGPU_Z_ORDINARY) {
        rt->metrics.failed_rebuilds++;
        if (has_scratch) { mem_request_release(&rt->mem, scratch); has_scratch = false; }
        if (st == UNGPU_ERR_BACKEND) {                     
            info->baseline_lost = true;
            info->reason = "backend failed with unknown state";
            invalidate_baseline(rt);
            result = st;
            goto done;
        }
        info->fell_back_after_failure = true;              
        info->reason = "rebuild rejected; ordinary path used";
        streamline_force_ordinary(&sr, info->reason);
        st = execute_plan(rt, &sr.plan, &raw, NULL, &rr);
    }
    if (st != UNGPU_OK) {
        if (has_scratch) { mem_request_release(&rt->mem, scratch); has_scratch = false; }
        if (st == UNGPU_ERR_BACKEND) {                     
            info->baseline_lost = true;
            invalidate_baseline(rt);
        } else {                                           
            mem_sync_owner_refs(&rt->mem, UNGPU_OWNER_Y, NULL);
            mem_sync_owner_refs(&rt->mem, UNGPU_OWNER_Z, NULL);
        }
        result = st;
        goto done;
    }

    
    {
        const unGPUZMode mode = sr.plan.mode;
        info->submitted = true;
        info->submitted_mode = mode;
        info->ops_submitted = rr.ops_submitted;
        info->dirty_pixels = (mode == UNGPU_Z_INCREMENTAL) ? sr.dirty_pixels : 0;
        rt->last_cycle_optimized = (mode != UNGPU_Z_ORDINARY);
        rt->last_cycle_z_built = (mode != UNGPU_Z_ORDINARY);       
        switch (mode) {
        case UNGPU_Z_INCREMENTAL: rt->metrics.incremental_cycles++; break;
        case UNGPU_Z_NO_IMPACT:   rt->metrics.no_impact_cycles++;   break;
        case UNGPU_Z_ORDINARY:    rt->metrics.fallback_cycles++;    break;
        }
    }
    mem_note_raw_submission(&rt->mem, &raw, rr.fence);
    if (has_scratch) {
        mem_note_use(&rt->mem, scratch, rr.fence);
        mem_request_release(&rt->mem, scratch);            
        has_scratch = false;
    }
    request_destroys(rt, &raw);
    if (!promote(rt, &y)) info->baseline_lost = true;      
    finish_cycle(rt, info, t0, rr.fence, forced_baseline);
    goto done;

ordinary:
    if (has_scratch) { mem_request_release(&rt->mem, scratch); has_scratch = false; }
    result = run_ordinary(rt, &raw, info, t0, bail);

done:
    streamline_result_release(&sr);
    gir_delta_release(&delta);
    gir_release(&y);
    ungpu_dataset_release(&raw);
    rt->processing_y = false;
    return result;
}

unGPUStatus ungpu_runtime_run(unGPURuntime *rt, volatile sig_atomic_t *stop, bool stop_when_idle,
                              unGPUCycleCallback cb, void *user)
{
    if (!rt || rt->state != UNGPU_RT_RUNNING) return UNGPU_ERR_STATE;
    while (!stop || !*stop) {
        unGPUCycleInfo info;
        unGPUStatus st = ungpu_runtime_step(rt, &info);
        if (st == UNGPU_NO_DATA) {
            if (stop_when_idle) return UNGPU_OK;
            ungpu_sleep_ns(1000000ULL);                    
            continue;
        }
        if (st == UNGPU_ERR_SESSION_INVALID) { ungpu_sleep_ns(5000000ULL); continue; }
        if (st == UNGPU_ERR_VALIDATION || st == UNGPU_ERR_LIFETIME) continue;          
        if (st != UNGPU_OK) return st;
        if (cb) cb(&info, user);
        gov_wait(&rt->gov);                                
    }
    return UNGPU_OK;
}

































#define PIXELS (SIM_W * SIM_H)

typedef struct {
    uint32_t fb[PIXELS];
    uint32_t display[PIXELS];
    uint64_t shadow_value;
    uint64_t cost;
    uint64_t presented;
} SimGpu;

typedef struct { uint64_t key; bool alive; uint64_t last_use_fence; } SimRes;

typedef struct {
    unGPURawDataset *queue;
    size_t q_head, q_count, q_cap;
    SimGpu gpu;
    uint64_t submitted, completed;
    uint32_t latency;
    SimRes *res;
    size_t res_count, res_cap;
    uint64_t last_cost, last_cost_fence;
    bool session_valid, attached;
    uint64_t violations, destroyed;
    SimSubmitFault submit_fault;
    SimSubmission log[SIM_LOG_MAX];
    size_t log_count;
    uint64_t forwarded_ops;
} SimBackend;



typedef struct { unGPUBackend base; SimBackend sim; } SimHandle;
_Static_assert(offsetof(SimHandle, base) == 0, "unGPUBackend must be the first member of SimHandle");




static void sim_pixel_op(SimGpu *g, const unGPURawOp *op, const unGPURect *scissor)
{
    switch (op->kind) {
    case UNGPU_OP_DRAW:
    case UNGPU_OP_DISPATCH:
    case UNGPU_OP_RES_COPY: {
        bool writes_target = false, reads_shadow = false;
        for (uint8_t i = 0; i < op->write_count; i++) {
            if (op->writes[i].id == SIM_TARGET_ID) writes_target = true;
            if (op->writes[i].id == SIM_SHADOW_ID) g->shadow_value = op->payload_hash;
        }
        for (uint8_t i = 0; i < op->read_count; i++)
            if (op->reads[i].id == SIM_SHADOW_ID) reads_shadow = true;
        g->cost += 400;
        if (!writes_target) break;

        const bool clears = (op->flags & UNGPU_OPF_CLEARS_TARGET) != 0;
        unGPURect r = clears ? ungpu_rect_make(0, 0, SIM_W, SIM_H) : op->region;
        r = ungpu_rect_intersect(r, ungpu_rect_make(0, 0, SIM_W, SIM_H));
        if (scissor) r = ungpu_rect_intersect(r, *scissor);
        uint32_t color = (uint32_t)(op->payload_hash >> 16) | 0xFF000000u;
        if (reads_shadow) color ^= (uint32_t)g->shadow_value;
        for (int32_t y = r.y0; y < r.y1; y++) {
            for (int32_t x = r.x0; x < r.x1; x++) {
                uint32_t *px = &g->fb[y * SIM_W + x];
                *px = clears ? color : (*px * 1664525u + color + 1013904223u);   
            }
        }
        g->cost += (uint64_t)ungpu_rect_area(r) * 8u;
        break;
    }
    case UNGPU_OP_PRESENT:
        memcpy(g->display, g->fb, sizeof g->display);
        g->presented++;
        g->cost += 200;
        break;
    default:
        g->cost += 50;
        break;
    }
}

static void sim_reproject(SimGpu *g, int32_t sx, int32_t sy)
{
    uint32_t tmp[PIXELS];
    memcpy(tmp, g->fb, sizeof tmp);
    for (int32_t y = 0; y < SIM_H; y++) {
        for (int32_t x = 0; x < SIM_W; x++) {
            const int32_t ox = x - sx, oy = y - sy;
            if (ox >= 0 && ox < SIM_W && oy >= 0 && oy < SIM_H) g->fb[y * SIM_W + x] = tmp[oy * SIM_W + ox];
        }
    }
    g->cost += (uint64_t)PIXELS * 2u;
}

unGPUStatus ungpu_sim_render_reference(const unGPURawDataset *ds, uint32_t *fb_out)
{
    if (!ds || !fb_out) return UNGPU_ERR_INVALID_ARG;
    SimGpu *g = (SimGpu *)calloc(1, sizeof *g);
    if (!g) return UNGPU_ERR_NO_MEMORY;
    for (size_t i = 0; i < ds->op_count; i++) sim_pixel_op(g, &ds->ops[i], NULL);
    memcpy(fb_out, g->display, sizeof g->display);
    free(g);
    return UNGPU_OK;
}




static SimRes *sim_res_find(SimBackend *s, unGPUResourceId id)
{
    const uint64_t key = ungpu_res_key(id);
    for (size_t i = 0; i < s->res_count; i++) if (s->res[i].key == key) return &s->res[i];
    return NULL;
}

static SimRes *sim_res_add(SimBackend *s, unGPUResourceId id)
{
    if (s->res_count == s->res_cap) {
        size_t nc = s->res_cap ? s->res_cap * 2 : 32;
        SimRes *n = (SimRes *)realloc(s->res, nc * sizeof *n);
        if (!n) return NULL;
        s->res = n; s->res_cap = nc;
    }
    SimRes *r = &s->res[s->res_count++];
    r->key = ungpu_res_key(id); r->alive = true; r->last_use_fence = 0;
    return r;
}

static void sim_import(SimBackend *s, uint32_t id)            
{
    unGPUResourceId rid = { id, 1 };
    if (!sim_res_find(s, rid)) sim_res_add(s, rid);
}

static void sim_touch(SimBackend *s, unGPUResourceId id, uint64_t fence)
{
    SimRes *r = sim_res_find(s, id);
    if (!r) {                                  
        s->violations++;
        r = sim_res_add(s, id);                
        if (!r) return;
    }
    if (!r->alive) s->violations++;            
    r->last_use_fence = fence;
}

static void sim_exec_op(SimBackend *s, const unGPURawOp *op, const unGPURect *scissor, uint64_t fence)
{
    if (op->kind == UNGPU_OP_RES_DESTROY) return;                 
    if (op->kind == UNGPU_OP_RES_CREATE) {
        for (uint8_t i = 0; i < op->write_count; i++) {
            SimRes *r = sim_res_find(s, op->writes[i]);
            if (r && r->alive) s->violations++;                   
            if (!r) r = sim_res_add(s, op->writes[i]);
            if (r) { r->alive = true; r->last_use_fence = fence; }
        }
    } else {
        for (uint8_t i = 0; i < op->read_count; i++)  sim_touch(s, op->reads[i], fence);
        for (uint8_t i = 0; i < op->write_count; i++) sim_touch(s, op->writes[i], fence);
    }
    sim_pixel_op(&s->gpu, op, scissor);
}




static unGPUStatus sim_attach(void *ctx) { ((SimBackend *)ctx)->attached = true; return UNGPU_OK; }
static void sim_detach(void *ctx)        { ((SimBackend *)ctx)->attached = false; }
static bool sim_session_valid(void *ctx) { return ((SimBackend *)ctx)->session_valid; }

static unGPUStatus sim_next_dataset(void *ctx, unGPURawDataset *out)
{
    SimBackend *s = (SimBackend *)ctx;
    if (s->q_count == 0) return UNGPU_NO_DATA;
    *out = s->queue[s->q_head];
    memset(&s->queue[s->q_head], 0, sizeof s->queue[0]);
    s->q_head = (s->q_head + 1) % s->q_cap;
    s->q_count--;
    return UNGPU_OK;
}

static unGPUStatus sim_prevalidate(const unGPURawDataset *ds, const unGPUUpdateWork *w)
{
    if (!ds || !ds->complete || ds->forwarded || ds->corrupt) return UNGPU_ERR_VALIDATION;
    if (!w) return UNGPU_OK;
    if (w->region_count > UNGPU_MAX_REGIONS) return UNGPU_ERR_VALIDATION;
    if (w->op_count > 0 && !w->ops) return UNGPU_ERR_VALIDATION;
    for (size_t i = 0; i < w->op_count; i++) {
        if (w->ops[i].op_index >= ds->op_count) return UNGPU_ERR_VALIDATION;
        if (w->ops[i].scissored && w->region_count == 0) return UNGPU_ERR_VALIDATION;
    }
    return UNGPU_OK;
}

static void sim_run(SimBackend *s, const unGPURawDataset *ds, const unGPUUpdateWork *w,
                    uint64_t fence, size_t limit_ops)
{
    if (!w) {                                                     
        for (size_t i = 0; i < ds->op_count && i < limit_ops; i++) sim_exec_op(s, &ds->ops[i], NULL, fence);
        return;
    }
    if (w->has_scratch) sim_touch(s, w->scratch, fence);
    if (w->reproject) sim_reproject(&s->gpu, w->reprojection.shift_x, w->reprojection.shift_y);
    for (size_t i = 0; i < w->op_count && i < limit_ops; i++) {
        const unGPUReplayOp *r = &w->ops[i];
        const unGPURawOp *op = &ds->ops[r->op_index];
        if (r->scissored) {
            for (uint8_t k = 0; k < w->region_count; k++) sim_exec_op(s, op, &w->regions[k], fence);
        } else {
            sim_exec_op(s, op, NULL, fence);
        }
    }
}

static void sim_log(SimBackend *s, const unGPURawDataset *ds, const unGPUUpdateWork *w, uint64_t fence, bool accepted)
{
    if (s->log_count >= SIM_LOG_MAX) return;
    SimSubmission *e = &s->log[s->log_count++];
    e->sequence = ds ? ds->sequence : 0;
    e->fence = accepted ? fence : 0;
    e->ordinary = (w == NULL);
    e->accepted = accepted;
    e->ops_executed = w ? w->op_count : (ds ? ds->op_count : 0);
    e->dataset_ops = ds ? ds->op_count : 0;
}

static unGPUStatus sim_submit(void *ctx, const unGPURawDataset *ds, const unGPUUpdateWork *w,
                              uint64_t *fence_out)
{
    SimBackend *s = (SimBackend *)ctx;
    if (!s->session_valid) return UNGPU_ERR_SESSION_INVALID;
    unGPUStatus st = sim_prevalidate(ds, w);                      
    if (st != UNGPU_OK) { sim_log(s, ds, w, 0, false); return st; }

    if (s->submit_fault.skip > 0) {
        s->submit_fault.skip--;
    } else if (s->submit_fault.count > 0) {
        s->submit_fault.count--;
        if (s->submit_fault.status == UNGPU_ERR_BACKEND) {        
            const uint64_t fence = ++s->submitted;
            s->gpu.cost = 0;
            sim_run(s, ds, w, fence, (w ? w->op_count : ds->op_count) / 2);
            sim_log(s, ds, w, fence, false);
            return UNGPU_ERR_BACKEND;
        }
        sim_log(s, ds, w, 0, false);
        return s->submit_fault.status;                            
    }

    const uint64_t fence = ++s->submitted;
    s->gpu.cost = 0;
    sim_run(s, ds, w, fence, SIZE_MAX);
    sim_log(s, ds, w, fence, true);
    s->last_cost = s->gpu.cost;
    s->last_cost_fence = fence;
    const uint64_t done = s->submitted > s->latency ? s->submitted - s->latency : 0;
    if (done > s->completed) s->completed = done;
    if (fence_out) *fence_out = fence;
    return UNGPU_OK;
}

static uint64_t sim_completed_fence(void *ctx) { return ((SimBackend *)ctx)->completed; }
static void sim_wait_idle(void *ctx) { SimBackend *s = (SimBackend *)ctx; s->completed = s->submitted; }

static unGPUStatus sim_create_scratch(void *ctx, unGPUResourceId id, uint64_t bytes)
{
    (void)bytes;
    SimBackend *s = (SimBackend *)ctx;
    if (sim_res_find(s, id)) return UNGPU_ERR_BACKEND;            
    return sim_res_add(s, id) ? UNGPU_OK : UNGPU_ERR_NO_MEMORY;
}

static unGPUStatus sim_destroy_resource(void *ctx, unGPUResourceId id)
{
    SimBackend *s = (SimBackend *)ctx;
    SimRes *r = sim_res_find(s, id);
    if (!r) return UNGPU_ERR_BACKEND;
    if (!r->alive) { s->violations++; return UNGPU_ERR_BACKEND; }                  
    if (r->last_use_fence > s->completed) s->violations++;        
    r->alive = false;
    s->destroyed++;
    return UNGPU_OK;
}

static uint64_t sim_gpu_time(void *ctx, uint64_t fence)
{
    SimBackend *s = (SimBackend *)ctx;
    return fence == s->last_cost_fence ? s->last_cost : 0;
}
static uint64_t sim_presented(void *ctx)  { return ((SimBackend *)ctx)->gpu.presented; }
static uint64_t sim_errors(void *ctx)     { return ((SimBackend *)ctx)->violations; }

unGPUBackend *ungpu_sim_backend_create(uint32_t fence_latency)
{
    SimHandle *h = (SimHandle *)calloc(1, sizeof *h);
    if (!h) return NULL;
    h->sim.latency = fence_latency;
    h->sim.session_valid = true;
    h->sim.q_cap = 256;
    h->sim.queue = (unGPURawDataset *)calloc(h->sim.q_cap, sizeof *h->sim.queue);
    if (!h->sim.queue) { free(h); return NULL; }
    sim_import(&h->sim, SIM_TARGET_ID);                           
    sim_import(&h->sim, SIM_SHADOW_ID);                           
    sim_import(&h->sim, SIM_TEXTURE_ID);

    unGPUBackend *b = &h->base;
    b->name = "simulated";
    b->ctx = &h->sim;
    b->caps.supports_retained_results = true;
    b->caps.supports_scissor_replay   = true;
    b->caps.supports_reproject        = true;
    b->caps.supports_gpu_timing       = true;
    b->attach = sim_attach;
    b->detach = sim_detach;
    b->session_valid = sim_session_valid;
    b->next_dataset = sim_next_dataset;
    b->submit = sim_submit;
    b->completed_fence = sim_completed_fence;
    b->wait_idle = sim_wait_idle;
    b->create_scratch = sim_create_scratch;
    b->destroy_resource = sim_destroy_resource;
    b->gpu_time_ns = sim_gpu_time;
    b->presented_count = sim_presented;
    b->error_count = sim_errors;
    b->destroy = ungpu_sim_backend_destroy;
    return (unGPUBackend *)h;                    
}

void ungpu_sim_backend_destroy(unGPUBackend *be)
{
    if (!be) return;
    SimHandle *h = (SimHandle *)be;
    for (size_t i = 0; i < h->sim.q_cap; i++) ungpu_dataset_release(&h->sim.queue[i]);
    free(h->sim.queue);
    free(h->sim.res);
    free(h);
}

unGPUStatus ungpu_sim_enqueue(unGPUBackend *be, unGPURawDataset *ds)
{
    if (!be || !ds) return UNGPU_ERR_INVALID_ARG;
    SimBackend *s = &((SimHandle *)be)->sim;
    if (s->q_count == s->q_cap) return UNGPU_ERR_NO_MEMORY;
    s->queue[(s->q_head + s->q_count) % s->q_cap] = *ds;           
    s->q_count++;
    memset(ds, 0, sizeof *ds);
    return UNGPU_OK;
}

void ungpu_sim_set_session_valid(unGPUBackend *be, bool valid)
{
    ((SimHandle *)be)->sim.session_valid = valid;
}

const uint32_t *ungpu_sim_display(const unGPUBackend *be)
{
    return ((const SimHandle *)be)->sim.gpu.display;
}

size_t ungpu_sim_submission_count(const unGPUBackend *be)
{
    return ((const SimHandle *)be)->sim.log_count;
}

bool ungpu_sim_submission(const unGPUBackend *be, size_t index, SimSubmission *out)
{
    const SimBackend *s = &((const SimHandle *)be)->sim;
    if (!out || index >= s->log_count) return false;
    *out = s->log[index];
    return true;
}




void ungpu_sim_stats(const unGPUBackend *be, unGPUSimStats *out)
{
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (!be) return;
    const SimBackend *s = &((const SimHandle *)be)->sim;
    for (size_t i = 0; i < s->log_count; i++) {
        const SimSubmission *e = &s->log[i];
        if (!e->accepted && e->fence == 0) continue;        
        if (e->ordinary) out->submits_ordinary++;
        else             out->submits_update++;
    }
    out->max_fence       = s->submitted;
    out->completed_fence = s->completed;
}

uint64_t ungpu_sim_forwarded_ops(const unGPUBackend *be)
{
    return ((const SimHandle *)be)->sim.forwarded_ops;
}



unGPUStatus ungpu_sim_forward(void *sim_ctx, const unGPURawOp *op)
{
    SimBackend *s = (SimBackend *)sim_ctx;
    if (!s || !op || !s->session_valid) return UNGPU_ERR_BACKEND;
    sim_exec_op(s, op, NULL, s->submitted);
    s->forwarded_ops++;
    return UNGPU_OK;
}

uint64_t ungpu_sim_destroyed_count(const unGPUBackend *be)
{
    return ((const SimHandle *)be)->sim.destroyed;
}

void ungpu_sim_inject_submit_fault(unGPUBackend *be, SimSubmitFault f)
{
    ((SimHandle *)be)->sim.submit_fault = f;
}




static unGPURawOp sim_op_new(unGPUOpKind k)
{
    unGPURawOp o;
    memset(&o, 0, sizeof o);
    o.kind = k;
    return o;
}

static unGPUResourceId sim_rid(uint32_t id) { unGPUResourceId r = { id, 1 }; return r; }

void ungpu_sim_scene_defaults(SimScene *s)
{
    memset(s, 0, sizeof *s);
    s->camera_enabled = true;
    s->projection = UNGPU_PROJ_PAN_2D;
    s->object_count = 3;
    s->objects[0] = (SimObject){  6,  5, 14, 10, 0xAA };
    s->objects[1] = (SimObject){ 16, 10, 14, 10, 0xBB };   
    s->objects[2] = (SimObject){ 46,  6, 10, 12, 0xCC };
}

static uint64_t g_sim_next_sequence = 1;           

void ungpu_sim_capture_begin(unGPUCapture *c, unGPUBackend *be)
{
    ungpu_capture_init_forward(c, ungpu_sim_forward, be->ctx);
    c->next_sequence = g_sim_next_sequence;
}

void ungpu_sim_capture_end(const unGPUCapture *c)
{
    g_sim_next_sequence = c->next_sequence;
}

unGPUStatus ungpu_sim_build_dataset(const SimScene *s, unGPURawDataset *out)
{
    if (!s || !out) return UNGPU_ERR_INVALID_ARG;
    ungpu_dataset_init(out);
    if (s->object_count > SIM_MAX_OBJECTS) return UNGPU_ERR_INVALID_ARG;

    unGPUCapture cap;
    unGPUStatus st = UNGPU_OK;
    bool ready = false;
    ungpu_capture_init(&cap);          
    cap.next_sequence = g_sim_next_sequence;        

#define FEED(opv) do { st = ungpu_capture_feed(&cap, &(opv), out, &ready); if (st != UNGPU_OK) goto fail; } while (0)

    if (s->camera_enabled) {
        unGPURawOp o = sim_op_new(UNGPU_OP_SET_CAMERA);
        o.camera_valid = true;
        o.camera.projection = s->projection;
        o.camera.fov_x = s->cam_pose_override ? s->cam_fov_x : 1.0f;
        o.camera.fov_y = s->cam_pose_override ? s->cam_fov_y : (float)SIM_H / (float)SIM_W;
        o.camera.surface_w = SIM_W;
        o.camera.surface_h = SIM_H;
        o.camera.yaw   = s->cam_pose_override ? s->cam_yaw
                         : ((float)s->cam_yaw_px + s->cam_yaw_sub_px) * o.camera.fov_x / (float)SIM_W;
        o.camera.pitch = s->cam_pose_override ? s->cam_pitch
                         : (float)s->cam_pitch_px * o.camera.fov_y / (float)SIM_H;
        FEED(o);
    }
    if (s->transient_id) {
        unGPURawOp o = sim_op_new(UNGPU_OP_RES_CREATE);
        o.writes[0] = sim_rid(s->transient_id); o.write_count = 1;
        o.size_bytes = 4096;
        o.payload_hash = ungpu_hash_combine(0x7EA5, s->transient_id);
        FEED(o);
    }
    if (s->shadow_pass) {
        unGPURawOp o = sim_op_new(UNGPU_OP_DRAW);
        o.flags = UNGPU_OPF_CLEARS_TARGET;                         
        o.writes[0] = sim_rid(SIM_SHADOW_ID); o.write_count = 1;
        o.payload_hash = ungpu_hash_combine(0x5AD0, s->shadow_param);
        FEED(o);
    }
    {
        unGPURawOp o = sim_op_new(UNGPU_OP_DRAW);                      
        o.flags = UNGPU_OPF_CLEARS_TARGET;
        o.writes[0] = sim_rid(SIM_TARGET_ID); o.write_count = 1;
        o.payload_hash = 0xC1EA;
        o.region = ungpu_rect_make(0, 0, SIM_W, SIM_H); o.region_valid = true;
        FEED(o);
    }
    for (size_t i = 0; i < s->object_count; i++) {
        const SimObject *ob = &s->objects[i];
        unGPURawOp o = sim_op_new(UNGPU_OP_DRAW);
        o.reads[o.read_count++] = sim_rid(SIM_TEXTURE_ID);
        if (s->shadow_pass) o.reads[o.read_count++] = sim_rid(SIM_SHADOW_ID);
        if (s->transient_id && i == 0) o.reads[o.read_count++] = sim_rid(s->transient_id);
        o.writes[0] = sim_rid(SIM_TARGET_ID); o.write_count = 1;
        uint64_t h = ungpu_hash_combine(0x0B7EC7, (uint64_t)(uint32_t)ob->x);          
        h = ungpu_hash_combine(h, (uint64_t)(uint32_t)ob->y);
        h = ungpu_hash_combine(h, (uint64_t)(uint32_t)ob->w);
        h = ungpu_hash_combine(h, (uint64_t)(uint32_t)ob->h);
        h = ungpu_hash_combine(h, ob->color);
        o.payload_hash = h;
        o.region = ungpu_rect_make(ob->x - s->cam_yaw_px, ob->y + s->cam_pitch_px,
                                   ob->x - s->cam_yaw_px + ob->w, ob->y + s->cam_pitch_px + ob->h);
        o.region_valid = true;
        FEED(o);
        if (s->shadow_pass && s->shadow_overwrite && i == 0) {      
            unGPURawOp w = sim_op_new(UNGPU_OP_DRAW);
            w.flags = UNGPU_OPF_CLEARS_TARGET;
            w.writes[0] = sim_rid(SIM_SHADOW_ID); w.write_count = 1;
            w.payload_hash = ungpu_hash_combine(0x5AD1, s->shadow_param);
            FEED(w);
        }
    }
    if (s->inject_opaque) {
        static const uint8_t blob[] = { 0xDE, 0xAD, 0xBE, 0xEF, 0x01 };
        unGPURawOp o = sim_op_new(UNGPU_OP_OPAQUE);
        o.blob = (uint8_t *)blob; o.blob_size = sizeof blob;
        FEED(o);
    }
    if (s->transient_id) {
        unGPURawOp o = sim_op_new(UNGPU_OP_RES_DESTROY);
        o.writes[0] = sim_rid(s->transient_id); o.write_count = 1;
        FEED(o);
    }
    {
        unGPURawOp o = sim_op_new(UNGPU_OP_PRESENT);
        o.reads[0] = sim_rid(SIM_TARGET_ID); o.read_count = 1;
        FEED(o);
    }
#undef FEED
    ungpu_capture_shutdown(&cap);
    if (ready) g_sim_next_sequence = out->sequence + 1;
    return ready ? UNGPU_OK : UNGPU_ERR_VALIDATION;
fail:
    ungpu_capture_shutdown(&cap);
    ungpu_dataset_release(out);
    return st;
}



unGPUStatus ungpu_sim_demo_scenario(unGPUBackend *be, size_t frames)
{
    for (size_t f = 0; f < frames; f++) {
        SimScene sc;
        ungpu_sim_scene_defaults(&sc);
        sc.cam_yaw_px = (int32_t)((f / 6) % 24);
        sc.objects[0].x = 6 + (int32_t)((f / 3) % 12);
        if (f % 50 >= 45) {                                        
            sc.objects[sc.object_count++] = (SimObject){ 20, 28, 8, 6, 0xDD };
        }
        unGPURawDataset ds;
        unGPUStatus st = ungpu_sim_build_dataset(&sc, &ds);
        if (st != UNGPU_OK) return st;
        st = ungpu_sim_enqueue(be, &ds);
        if (st != UNGPU_OK) { ungpu_dataset_release(&ds); return st; }
    }
    return UNGPU_OK;
}


























void ungpu_metrics_init(unGPUMetrics *m) { memset(m, 0, sizeof *m); }

void ungpu_metrics_note_cycle_time(unGPUMetrics *m, uint64_t now_ns)
{
    if (m->last_cycle_ns) {                                  
        const double dt = (double)(now_ns - m->last_cycle_ns);
        m->interval_count++;
        const double delta = dt - m->interval_mean_ns;
        m->interval_mean_ns += delta / (double)m->interval_count;
        m->interval_m2 += delta * (dt - m->interval_mean_ns);
    }
    m->last_cycle_ns = now_ns;
}

static double avg(uint64_t total, uint64_t n) { return n ? (double)total / (double)n : 0.0; }

void ungpu_metrics_report(const unGPUMetrics *m, const unGPUGovernor *gov, FILE *out)
{
    fprintf(out, "UNGPU measurements\n");
    

    fprintf(out, "  cycles                : %llu  (baseline %llu, incremental %llu, no-impact %llu, ordinary %llu)\n",
            (unsigned long long)m->cycles, (unsigned long long)m->baseline_cycles,
            (unsigned long long)m->incremental_cycles, (unsigned long long)m->no_impact_cycles,
            (unsigned long long)m->fallback_cycles);
    const double fb = m->cycles ? 100.0 * (double)m->fallback_cycles / (double)m->cycles : 0.0;
    fprintf(out, "  fallback frequency    : %.1f%% of cycles; failed rebuilds: %llu\n",
            fb, (unsigned long long)m->failed_rebuilds);
    fprintf(out, "  operations submitted  : %llu of %llu  (an operation COUNT, not GPU time)\n",
            (unsigned long long)m->ops_submitted, (unsigned long long)m->ops_total);
    fprintf(out, "  dirty pixels (bound)  : %llu pixels covered by scissor regions (upper bound of re-rendered area)\n",
            (unsigned long long)m->dirty_pixels_total);
    fprintf(out, "  CPU time per cycle    : avg %.1f us, max %.1f us (interception, GIR, compare, decide, rebuild, submit)\n",
            avg(m->cpu_ns_total, m->cycles) / 1e3, (double)m->cpu_ns_max / 1e3);

    const double inc = avg(m->gpu_ns_incremental, m->gpu_samples_incremental);
    const double ord = avg(m->gpu_ns_ordinary, m->gpu_samples_ordinary);
    const double base = avg(m->gpu_ns_baseline, m->gpu_samples_baseline);
    fprintf(out, "  GPU time per cycle    : Z updates %.0f ns (%llu samples), original datasets %.0f ns (%llu samples)\n",
            inc, (unsigned long long)m->gpu_samples_incremental, ord, (unsigned long long)m->gpu_samples_ordinary);
    if (m->gpu_samples_baseline >= 4 && m->gpu_samples_incremental > 0 && base > 0.0) {
        fprintf(out, "  GPU saving            : %.1f%% (Z updates vs %llu forced original-dataset samples; indicative, frames differ)\n",
                100.0 * (base - inc) / base, (unsigned long long)m->gpu_samples_baseline);
    } else if (m->gpu_samples_incremental == 0 && m->gpu_samples_ordinary == 0) {
        fprintf(out, "  GPU saving            : NOT MEASURED (backend reports no GPU timing)\n");
    } else {
        fprintf(out, "  GPU saving            : NOT DEMONSTRATED (needs forced-ordinary baseline samples)\n");
    }

    fprintf(out, "  VRAM tracked peak/avg : %llu / %.0f bytes\n",
            (unsigned long long)m->vram_peak, avg(m->vram_sum, m->vram_samples));
    if (gov) {
        fprintf(out, "  loop rate             : %.1f Hz (target %s%.1f)\n", gov_loop_rate(gov),
                gov->enabled ? "" : "unlimited ", gov->enabled ? gov->target_hz : 0.0);
        fprintf(out, "  presented rate        : %.1f Hz (measured separately from loop rate)\n", gov_present_rate(gov));
    }
    const double var = m->interval_count > 1 ? m->interval_m2 / (double)(m->interval_count - 1) : 0.0;
    fprintf(out, "  frame-time variance   : mean %.1f us, std-dev %.1f us\n",
            m->interval_mean_ns / 1e3, sqrt(var) / 1e3);
    fprintf(out, "  resource-lifetime err : %llu\n", (unsigned long long)m->lifetime_errors);
    if (m->forwarded_datasets || m->refused_datasets || m->corrupt_datasets ||
        m->bookkeeping_errors || m->baseline_losses)
        fprintf(out, "  degradations          : forwarded datasets %llu, refused datasets %llu, corrupt datasets %llu, bookkeeping errors %llu, baselines lost %llu\n",
                (unsigned long long)m->forwarded_datasets, (unsigned long long)m->refused_datasets,
                (unsigned long long)m->corrupt_datasets,
                (unsigned long long)m->bookkeeping_errors,
                (unsigned long long)m->baseline_losses);
    fprintf(out, "  output correctness    : verified offline by `--selftest`, not at runtime\n");
}




typedef struct {
    unGPUBackend *be;
    unGPURuntime  rt;
    FILE         *out;
    int           failures, checks;
    bool          open;
} H;

#define CHECK(h, cond, ...) \
    do { (h)->checks++; if (!(cond)) { (h)->failures++; \
         fprintf((h)->out, "    FAIL (validation.c:%d): ", __LINE__); \
         fprintf((h)->out, __VA_ARGS__); fputc('\n', (h)->out); } } while (0)

typedef struct { int *failures, *checks; } Totals;

static void h_fold(H *h, int *failures, int *checks)
{
    *failures += h->failures; *checks += h->checks;
    h->failures = h->checks = 0;
}



static bool h_open(H *h, FILE *out, uint32_t latency, const unGPUConfig *cfg)
{
    memset(h, 0, sizeof *h);
    h->out = out;
    h->be = ungpu_sim_backend_create(latency);
    if (!h->be) { h->failures++; fprintf(out, "    FAIL: cannot create simulated backend\n"); return false; }
    unGPUStatus st = ungpu_runtime_init(&h->rt, cfg, h->be);
    if (st != UNGPU_OK) {
        h->failures++;
        fprintf(out, "    FAIL: runtime init: %s\n", ungpu_status_str(st));
        ungpu_backend_destroy(h->be);
        h->be = NULL;
        return false;
    }
    st = ungpu_runtime_start(&h->rt);
    if (st != UNGPU_OK) {
        h->failures++;
        fprintf(out, "    FAIL: runtime start: %s\n", ungpu_status_str(st));
        ungpu_runtime_stop(&h->rt);                  
        ungpu_backend_destroy(h->be);
        h->be = NULL;
        return false;
    }
    h->open = true;
    return true;
}

static void h_close(H *h)
{
    if (!h->open) return;
    ungpu_runtime_stop(&h->rt);
    h->checks++;
    if (h->be->error_count(h->be->ctx) != 0) {
        h->failures++;
        fprintf(h->out, "    FAIL: %llu resource-lifetime violation(s)\n",
                (unsigned long long)h->be->error_count(h->be->ctx));
    }
    ungpu_backend_destroy(h->be);
    h->be = NULL;
    h->open = false;
}



static bool h_frame(H *h, const SimScene *sc, unGPUCycleInfo *ci, bool *match)
{
    unGPURawDataset ds;
    uint32_t ref[SIM_W * SIM_H];
    *match = false;
    unGPUStatus st = ungpu_sim_build_dataset(sc, &ds);
    if (st != UNGPU_OK) { CHECK(h, false, "build dataset: %s", ungpu_status_str(st)); return false; }
    st = ungpu_sim_render_reference(&ds, ref);
    if (st != UNGPU_OK) {
        CHECK(h, false, "reference render: %s", ungpu_status_str(st));
        ungpu_dataset_release(&ds);
        return false;
    }
    st = ungpu_sim_enqueue(h->be, &ds);
    if (st != UNGPU_OK) {
        CHECK(h, false, "enqueue: %s", ungpu_status_str(st));
        ungpu_dataset_release(&ds);                  
        return false;
    }
    st = ungpu_runtime_step(&h->rt, ci);
    if (st != UNGPU_OK) { CHECK(h, false, "step: %s", ungpu_status_str(st)); return false; }
    *match = memcmp(ref, ungpu_sim_display(h->be), sizeof ref) == 0;
    return true;
}

static const char *mode_str(unGPUZMode m)
{
    return m == UNGPU_Z_INCREMENTAL ? "incremental" : (m == UNGPU_Z_NO_IMPACT ? "no-impact" : "ordinary");
}

#define EXPECT_FRAME(h, name, scene, want_decision, want_mode)                                   \
    do {                                                                                          \
        unGPUCycleInfo ci_; bool match_ = false;                                                  \
        memset(&ci_, 0, sizeof ci_);                                                              \
        const bool ok_ = h_frame((h), (scene), &ci_, &match_);                                    \
        last_info = ci_;                                                                          \
        if (ok_) {                                                                                \
            fprintf((h)->out, "  %-36s %-20s %-12s ops %3zu/%-3zu %s\n", (name),                 \
                    ungpu_stream_action_str(ci_.decision), mode_str(ci_.submitted_mode),         \
                    ci_.ops_submitted, ci_.ops_total, match_ ? "image OK" : "IMAGE MISMATCH");   \
            CHECK((h), match_, "%s: output differs from the reference renderer", (name));         \
            CHECK((h), ci_.decision == (want_decision), "%s: decision was %s", (name),           \
                  ungpu_stream_action_str(ci_.decision));                                         \
            CHECK((h), ci_.submitted_mode == (want_mode), "%s: submitted mode was %s", (name),   \
                  mode_str(ci_.submitted_mode));                                                  \
        } else {                                                                                  \
            fprintf((h)->out, "  %-36s FRAME FAILED (see above)\n", (name));                      \
        }                                                                                         \
    } while (0)

static unGPUConfig test_config(void)
{
    unGPUConfig c;
    ungpu_config_defaults(&c);
    c.micro_pixel_max_area_fraction = 0.9f;
    c.enable_camera = true;                      
    return c;
}


static void test_pipeline(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[pipeline] X/Y/Z cycle, every Streamline outcome vs reference image\n");
    unGPUConfig cfg = test_config();
    H h;
    unGPUCycleInfo last_info;
    memset(&last_info, 0, sizeof last_info);
    if (!h_open(&h, out, 0, &cfg)) { h_fold(&h, failures, checks); return; }

    SimScene s;
    ungpu_sim_scene_defaults(&s);

    EXPECT_FRAME(&h, "initial baseline (X)", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
    CHECK(&h, last_info.was_baseline, "first dataset must be the baseline");

    EXPECT_FRAME(&h, "identical frame", &s, UNGPU_STREAM_FALLBACK_NO_IMPACT, UNGPU_Z_NO_IMPACT);
    CHECK(&h, last_info.ops_submitted < last_info.ops_total, "no-impact frame should submit fewer operations");

    s.objects[0].x += 5; s.objects[0].y += 2;
    EXPECT_FRAME(&h, "object moved (micro-pixel)", &s, UNGPU_STREAM_MICRO_PIXEL, UNGPU_Z_INCREMENTAL);
    CHECK(&h, last_info.ops_submitted < last_info.ops_total, "micro-pixel frame should replay fewer operations");
    CHECK(&h, last_info.dirty_pixels > 0, "micro-pixel frame should report its dirty-pixel bound");

    s.cam_yaw_px = 3;
    EXPECT_FRAME(&h, "camera pan right 3px (camera)", &s, UNGPU_STREAM_CAMERA, UNGPU_Z_INCREMENTAL);

    s.cam_yaw_px = 5; s.objects[1].x += 4;
    EXPECT_FRAME(&h, "pan + object moved (both)", &s, UNGPU_STREAM_BOTH, UNGPU_Z_INCREMENTAL);

    s.shadow_pass = true; s.shadow_param = 1;
    EXPECT_FRAME(&h, "shadow pass added (structure)", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);

    s.shadow_param = 7;
    EXPECT_FRAME(&h, "shadow changed (intermediate pass)", &s, UNGPU_STREAM_MICRO_PIXEL, UNGPU_Z_INCREMENTAL);

    s.cam_yaw_px = 35;
    EXPECT_FRAME(&h, "pan beyond reuse limit", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);

    s.shadow_pass = false;
    s.objects[s.object_count++] = (SimObject){ 20, 28, 8, 6, 0xDD };
    EXPECT_FRAME(&h, "object added (structure)", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);

    s.inject_opaque = true;
    EXPECT_FRAME(&h, "opaque operation present", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
    s.inject_opaque = false;
    EXPECT_FRAME(&h, "opaque removed (structure)", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);

    s.cam_yaw_px = 33; s.cam_pitch_px = 2;
    EXPECT_FRAME(&h, "pan left + look up (two strips)", &s, UNGPU_STREAM_CAMERA, UNGPU_Z_INCREMENTAL);

    s.objects[2].color = 0x77;
    EXPECT_FRAME(&h, "object recoloured (micro-pixel)", &s, UNGPU_STREAM_MICRO_PIXEL, UNGPU_Z_INCREMENTAL);

    for (int i = 0; i < 20; i++) {                        
        s.objects[0].x += (i % 2) ? -1 : 2;
        s.cam_yaw_px += (i % 3 == 0) ? 1 : 0;
        unGPUCycleInfo ci; bool match;
        if (h_frame(&h, &s, &ci, &match)) CHECK(&h, match, "chained frame %d drifted from the reference", i);
    }
    fprintf(out, "  20 chained frames with mixed pan/object motion: no drift checked\n");
    CHECK(&h, h.rt.last_cycle_z_built || !h.rt.last_cycle_optimized, "z_constructed must imply an accepted Z");

    h_fold(&h, failures, checks);
    h_close(&h);
    h_fold(&h, failures, checks);
}


static void test_camera_model(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[camera] exact reprojection only: whole-pixel PAN_2D shifts, nothing else\n");
    unGPUConfig cfg = test_config();
    H h;
    unGPUCycleInfo last_info;
    memset(&last_info, 0, sizeof last_info);
    if (!h_open(&h, out, 0, &cfg)) { h_fold(&h, failures, checks); return; }
    SimScene s;
    ungpu_sim_scene_defaults(&s);

    EXPECT_FRAME(&h, "baseline", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
    s.cam_yaw_px = 3;
    EXPECT_FRAME(&h, "exact 3px pan", &s, UNGPU_STREAM_CAMERA, UNGPU_Z_INCREMENTAL);

    s.cam_yaw_sub_px = 0.5f;                         
    EXPECT_FRAME(&h, "half-pixel pan", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
    CHECK(&h, last_info.camera_reason && strstr(last_info.camera_reason, "whole-pixel"),
          "sub-pixel rotation must be refused, reason was '%s'", last_info.camera_reason ? last_info.camera_reason : "");

    s.cam_yaw_sub_px = 0.0f;                         
    EXPECT_FRAME(&h, "back to a whole pixel", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);

    s.cam_yaw_px = 4;
    EXPECT_FRAME(&h, "exact 1px pan after recovery", &s, UNGPU_STREAM_CAMERA, UNGPU_Z_INCREMENTAL);

    s.projection = UNGPU_PROJ_PERSPECTIVE; s.cam_yaw_px = 5;
    EXPECT_FRAME(&h, "perspective camera", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
    CHECK(&h, last_info.camera_reason && strstr(last_info.camera_reason, "perspective"),
          "perspective reprojection must be refused, reason was '%s'", last_info.camera_reason ? last_info.camera_reason : "");

    s.projection = UNGPU_PROJ_PAN_2D; s.cam_yaw_px = 6;
    EXPECT_FRAME(&h, "pan after perspective baseline", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
    s.cam_yaw_px = 7;
    EXPECT_FRAME(&h, "pan, pan model restored", &s, UNGPU_STREAM_CAMERA, UNGPU_Z_INCREMENTAL);

    s.projection = UNGPU_PROJ_UNKNOWN; s.cam_yaw_px = 8;
    EXPECT_FRAME(&h, "projection model undeclared", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
    CHECK(&h, last_info.camera_reason && strstr(last_info.camera_reason, "not declared"),
          "undeclared projection must disable the camera unit, reason was '%s'",
          last_info.camera_reason ? last_info.camera_reason : "");

    {
        SimScene t;
        ungpu_sim_scene_defaults(&t);
        t.cam_pose_override = true;
        t.cam_fov_x = 1e-30f;
        t.cam_fov_y = 1e-30f;
        EXPECT_FRAME(&h, "tiny FOV baseline", &t, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
        t.cam_yaw = 0.1f;
        EXPECT_FRAME(&h, "tiny FOV, huge shift", &t, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
        CHECK(&h, last_info.camera_reason && strstr(last_info.camera_reason, "out of range"),
              "an overflowing reprojection shift must be refused, reason was '%s'",
              last_info.camera_reason ? last_info.camera_reason : "");
    }

    h_fold(&h, failures, checks);
    h_close(&h);
    h_fold(&h, failures, checks);
}


static void test_dependency_integrity(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[dependencies] skipping a producer is only legal while its output is still the retained one (Contract E)\n");
    unGPUConfig cfg = test_config();
    H h;
    unGPUCycleInfo last_info;
    memset(&last_info, 0, sizeof last_info);
    if (!h_open(&h, out, 0, &cfg)) { h_fold(&h, failures, checks); return; }

    SimScene s;
    ungpu_sim_scene_defaults(&s);
    s.shadow_pass = true; s.shadow_overwrite = true; s.shadow_param = 3;
    EXPECT_FRAME(&h, "baseline with rewritten shadow map", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);

    s.objects[0].x += 4;      
    EXPECT_FRAME(&h, "move consumer of stale producer", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);

    s.objects[2].x += 3;      
    EXPECT_FRAME(&h, "move consumer of final producer", &s, UNGPU_STREAM_MICRO_PIXEL, UNGPU_Z_INCREMENTAL);

    s.shadow_param = 9;       
    EXPECT_FRAME(&h, "change both shadow producers", &s, UNGPU_STREAM_MICRO_PIXEL, UNGPU_Z_INCREMENTAL);

    h_fold(&h, failures, checks);
    h_close(&h);
    h_fold(&h, failures, checks);
}


static void test_lifetime(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[lifetime] deferred reclamation, bookkeeping on every path (Contract G)\n");
    unGPUConfig cfg = test_config();
    H h;
    unGPUCycleInfo ci;
    bool match;
    SimScene s;
    ungpu_sim_scene_defaults(&s);

    
    if (!h_open(&h, out, 2, &cfg)) { h_fold(&h, failures, checks); return; }
    h_frame(&h, &s, &ci, &match);
    s.transient_id = 10;
    h_frame(&h, &s, &ci, &match);                         
    CHECK(&h, match, "transient frame image");
    CHECK(&h, ungpu_sim_destroyed_count(h.be) == 0, "game destroy must not hit the driver yet");
    s.transient_id = 0;
    h_frame(&h, &s, &ci, &match);
    CHECK(&h, ungpu_sim_destroyed_count(h.be) == 0, "GPU work may still use the resource");
    h_frame(&h, &s, &ci, &match);
    h_frame(&h, &s, &ci, &match);
    CHECK(&h, ungpu_sim_destroyed_count(h.be) == 1, "resource must be reclaimed once the fence completed");
    fprintf(out, "  destroy deferred until references dropped and fence completed: ok=%d\n",
            ungpu_sim_destroyed_count(h.be) == 1);
    h_fold(&h, failures, checks);
    h_close(&h);
    h_fold(&h, failures, checks);

    
    ungpu_sim_scene_defaults(&s);
    if (!h_open(&h, out, 3, &cfg)) { h_fold(&h, failures, checks); return; }
    h_frame(&h, &s, &ci, &match);                         
    s.transient_id = 10;
    unGPURawDataset bad;
    if (ungpu_sim_build_dataset(&s, &bad) == UNGPU_OK) {
        bad.ops[0].region_valid = true;                   
        bad.ops[0].region = ungpu_rect_make(10, 10, 5, 5);
        if (ungpu_sim_enqueue(h.be, &bad) != UNGPU_OK) ungpu_dataset_release(&bad);
    }
    memset(&ci, 0, sizeof ci);
    unGPUStatus st = ungpu_runtime_step(&h.rt, &ci);      
    CHECK(&h, st == UNGPU_OK, "unrepresentable dataset must still be submitted: %s", ungpu_status_str(st));
    CHECK(&h, ci.reason && strstr(ci.reason, "representation"), "reason should say GIR failed");
    CHECK(&h, !h.rt.have_baseline, "baseline must be voided when GIR cannot represent Y");
    CHECK(&h, ungpu_sim_destroyed_count(h.be) == 0, "destroy must wait for the fence of the ORDINARY submission");
    s.transient_id = 0;
    for (int i = 0; i < 3; i++) {                         
        h_frame(&h, &s, &ci, &match);
        if (i < 2) CHECK(&h, ungpu_sim_destroyed_count(h.be) == 0, "still in flight after %d more frames", i + 1);
    }
    CHECK(&h, ungpu_sim_destroyed_count(h.be) == 1, "reclaimed only after its fence completed");
    h_fold(&h, failures, checks);
    h_close(&h);                                          
    h_fold(&h, failures, checks);

}


static void test_backend_failures(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[backend] failed submissions: rejection vs unknown state (Contract F)\n");
    unGPUConfig cfg = test_config();
    H h;
    unGPUCycleInfo ci;
    bool match;
    SimScene s;

    
    ungpu_sim_scene_defaults(&s);
    if (!h_open(&h, out, 0, &cfg)) { h_fold(&h, failures, checks); return; }
    h_frame(&h, &s, &ci, &match);
    s.objects[0].x += 4;
    ungpu_sim_inject_submit_fault(h.be, (SimSubmitFault){ 0, 1, UNGPU_ERR_NO_MEMORY });
    memset(&ci, 0, sizeof ci);
    if (h_frame(&h, &s, &ci, &match)) {
        CHECK(&h, match, "image after fallback must still match");
        CHECK(&h, ci.fell_back_after_failure && ci.submitted_mode == UNGPU_Z_ORDINARY,
              "a rejected rebuild must fall back to the ordinary path");
        CHECK(&h, h.rt.have_baseline, "a clean rejection leaves the retained state, and the baseline, intact");
        const size_t n = ungpu_sim_submission_count(h.be);
        SimSubmission rejected, retry;
        memset(&rejected, 0, sizeof rejected);
        memset(&retry, 0, sizeof retry);
        CHECK(&h, n >= 3 && ungpu_sim_submission(h.be, n - 2, &rejected) && ungpu_sim_submission(h.be, n - 1, &retry),
              "the backend logged the rejected Z and the retry");
        CHECK(&h, !rejected.ordinary && !rejected.accepted && retry.ordinary && retry.accepted && rejected.sequence == retry.sequence,
              "the rejected Z executed nothing, and only then was the original Y submitted - one execution in total");
    }
    s.objects[0].x += 1;
    if (h_frame(&h, &s, &ci, &match)) {
        CHECK(&h, match && ci.submitted_mode == UNGPU_Z_INCREMENTAL, "optimisation resumes afterwards");
    }
    fprintf(out, "  rejected rebuild -> ordinary retry, baseline kept, optimisation resumes\n");
    h_fold(&h, failures, checks);
    h_close(&h);
    h_fold(&h, failures, checks);

    
    ungpu_sim_scene_defaults(&s);
    if (!h_open(&h, out, 0, &cfg)) { h_fold(&h, failures, checks); return; }
    h_frame(&h, &s, &ci, &match);
    s.objects[0].x += 4;
    ungpu_sim_inject_submit_fault(h.be, (SimSubmitFault){ 0, 1, UNGPU_ERR_BACKEND });
    {
        unGPURawDataset ds;
        if (ungpu_sim_build_dataset(&s, &ds) == UNGPU_OK && ungpu_sim_enqueue(h.be, &ds) != UNGPU_OK)
            ungpu_dataset_release(&ds);
        memset(&ci, 0, sizeof ci);
        unGPUStatus st = ungpu_runtime_step(&h.rt, &ci);
        CHECK(&h, st == UNGPU_ERR_BACKEND, "unknown-state failure must be reported (got %s)", ungpu_status_str(st));
        CHECK(&h, !h.rt.have_baseline && ci.baseline_lost, "baseline must be voided after an unknown-state failure");
        const size_t n = ungpu_sim_submission_count(h.be);
        SimSubmission failed;
        memset(&failed, 0, sizeof failed);
        CHECK(&h, n == 2 && ungpu_sim_submission(h.be, 1, &failed) && !failed.accepted,
              "an unknown-effect failure is NOT retried: that dataset appears once, unaccepted");
    }
    s.objects[1].x += 2;
    if (h_frame(&h, &s, &ci, &match))
        CHECK(&h, ci.was_baseline && match, "next dataset must start a fresh baseline and be correct");
    fprintf(out, "  unknown-state failure -> no retry, baseline voided, fresh baseline restores correctness\n");
    h_fold(&h, failures, checks);
    h_close(&h);
    h_fold(&h, failures, checks);

}



static void contract_frame(unGPURawOp ops[4])
{
    for (int i = 0; i < 4; i++) ops[i] = sim_op_new(UNGPU_OP_DRAW);
    ops[0].flags = UNGPU_OPF_CLEARS_TARGET;
    ops[0].writes[0] = sim_rid(SIM_TARGET_ID); ops[0].write_count = 1;
    ops[0].payload_hash = 0xC1EA;
    ops[0].region = ungpu_rect_make(0, 0, SIM_W, SIM_H); ops[0].region_valid = true;
    for (int i = 1; i <= 2; i++) {
        ops[i].reads[0] = sim_rid(SIM_TEXTURE_ID); ops[i].read_count = 1;
        ops[i].writes[0] = sim_rid(SIM_TARGET_ID); ops[i].write_count = 1;
        ops[i].payload_hash = 0x1100u * (uint64_t)i;
        ops[i].region = i == 1 ? ungpu_rect_make(6, 5, 26, 20) : ungpu_rect_make(12, 10, 32, 24);
        ops[i].region_valid = true;
    }
    ops[3] = sim_op_new(UNGPU_OP_PRESENT);
    ops[3].reads[0] = sim_rid(SIM_TARGET_ID); ops[3].read_count = 1;
}


static bool contract_reference(uint32_t *fb)
{
    unGPURawOp ops[4];
    contract_frame(ops);
    unGPUCapture c;
    unGPURawDataset ds;
    bool ready = false, ok = true;
    ungpu_capture_init(&c);
    ungpu_dataset_init(&ds);
    for (int i = 0; i < 4; i++) ok = ok && ungpu_capture_feed(&c, &ops[i], &ds, &ready) == UNGPU_OK;
    ok = ok && ready && ungpu_sim_render_reference(&ds, fb) == UNGPU_OK;
    ungpu_dataset_release(&ds);
    ungpu_capture_shutdown(&c);
    return ok;
}

static void test_dataset_contract(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[dataset] closure, order, sequence, ownership, opaque vs uncapturable, pass-through\n");
    H h;
    memset(&h, 0, sizeof h);
    h.out = out;
    unGPUCapture cap;
    unGPURawDataset ds;
    unGPURawOp ops[4];
    bool ready;
    unGPUStatus st;
    contract_frame(ops);

    
    ungpu_capture_init(&cap);
    ungpu_dataset_init(&ds);
    CHECK(&h, ungpu_capture_feed(&cap, &ops[0], &ds, &ready) == UNGPU_OK && !ready, "an operation does not close a dataset");
    CHECK(&h, ungpu_capture_feed(&cap, &ops[1], &ds, &ready) == UNGPU_OK && !ready, "...nor does a draw");
    CHECK(&h, ungpu_capture_feed(&cap, &ops[2], &ds, &ready) == UNGPU_OK && !ready, "...nor the next one");
    CHECK(&h, ungpu_capture_feed(&cap, &ops[3], &ds, &ready) == UNGPU_OK && ready, "PRESENT closes the dataset");
    CHECK(&h, ds.complete && !ds.forwarded && ds.op_count == 4, "a closed dataset is complete and holds every operation");
    CHECK(&h, ds.ops[0].payload_hash == 0xC1EA && ds.ops[1].payload_hash == 0x1100u && ds.ops[2].payload_hash == 0x2200u,
          "operations are stored in their original execution order");
    CHECK(&h, ds.ops[3].kind == UNGPU_OP_PRESENT, "PRESENT is the last operation");
    CHECK(&h, ds.sequence == 1, "the first dataset of a session is number 1");
    const uint64_t ts1 = ds.timestamp_ns;
    CHECK(&h, ts1 != 0, "the timestamp is the monotonic capture time in nanoseconds");
    CHECK(&h, ungpu_dataset_append(&ds, &ops[0]) == UNGPU_ERR_STATE, "a complete dataset accepts no more operations");
    ungpu_dataset_release(&ds);

    ungpu_dataset_init(&ds);
    st = UNGPU_OK;
    for (int i = 0; i < 4 && st == UNGPU_OK; i++) st = ungpu_capture_feed(&cap, &ops[i], &ds, &ready);
    CHECK(&h, st == UNGPU_OK && ready && ds.sequence == 2 && ds.op_count == 4, "the next dataset starts fresh and is number 2");
    CHECK(&h, ds.timestamp_ns >= ts1, "the capture clock never goes backwards");
    {   
        unGPURawDataset again = ds;
        unGPURawOp extra = ops[0];
        CHECK(&h, ungpu_capture_feed(&cap, &extra, &again, &ready) == UNGPU_ERR_INVALID_ARG, "an output that still owns operations is refused");
    }
    ungpu_dataset_release(&ds);

    
    {
        unGPURawOp many = sim_op_new(UNGPU_OP_DRAW);
        unGPURawDataset tmp;
        ungpu_dataset_init(&tmp);
        many.write_count = UNGPU_MAX_OP_RES + 1;
        CHECK(&h, ungpu_dataset_append(&tmp, &many) == UNGPU_ERR_INVALID_ARG, "an operation with too many references is refused, never truncated");
        unGPURawOp reserved = sim_op_new(UNGPU_OP_DRAW);
        reserved.writes[0] = (unGPUResourceId){ UNGPU_SCRATCH_ID_BASE + 5, 1 }; reserved.write_count = 1;
        CHECK(&h, ungpu_dataset_append(&tmp, &reserved) == UNGPU_ERR_INVALID_ARG, "ids in the scratch range are refused");
        ungpu_dataset_release(&tmp);
    }
    ungpu_capture_shutdown(&cap);

    
    {
        uint8_t src[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
        unGPURawOp o = sim_op_new(UNGPU_OP_OPAQUE);
        o.blob = src; o.blob_size = sizeof src;
        const uint64_t expected_hash = ungpu_hash_bytes(src, sizeof src);
        ungpu_capture_init(&cap);
        ungpu_dataset_init(&ds);
        CHECK(&h, ungpu_capture_feed(&cap, &o, &ds, &ready) == UNGPU_OK && !ready, "an opaque operation is captured");
        CHECK(&h, ungpu_capture_feed(&cap, &ops[3], &ds, &ready) == UNGPU_OK && ready, "and its dataset closes");
        memset(src, 0xEE, sizeof src);                            
        CHECK(&h, ds.complete && !ds.forwarded && ds.ops[0].kind == UNGPU_OP_OPAQUE,
              "an opaque operation keeps its dataset COMPLETE (it was preserved); it is not a capture failure");
        CHECK(&h, ds.ops[0].blob != src && ds.ops[0].blob_size == sizeof src, "the dataset owns a copy, not the caller's pointer");
        CHECK(&h, ds.ops[0].blob[0] == 1 && ds.ops[0].blob[7] == 8, "the copy is unaffected by later changes to the source");
        CHECK(&h, ds.ops[0].payload_hash == expected_hash, "an opaque operation is identified by the hash of its ORIGINAL bytes");
        ungpu_dataset_release(&ds);
        CHECK(&h, ds.ops == NULL && ds.op_count == 0, "releasing leaves an empty dataset");
        ungpu_capture_shutdown(&cap);
    }
    {   
        unGPUBackend *be = ungpu_sim_backend_create(0);
        SimScene s;
        ungpu_sim_scene_defaults(&s);
        unGPURawDataset d, got, none;
        if (be && ungpu_sim_build_dataset(&s, &d) == UNGPU_OK) {
            CHECK(&h, ungpu_sim_enqueue(be, &d) == UNGPU_OK && d.ops == NULL && d.op_count == 0, "enqueue moves ownership out of the caller");
            ungpu_dataset_init(&got);
            ungpu_dataset_init(&none);
            CHECK(&h, be->next_dataset(be->ctx, &got) == UNGPU_OK && got.ops && got.complete, "next_dataset hands ownership to the caller");
            CHECK(&h, be->next_dataset(be->ctx, &none) == UNGPU_NO_DATA, "the backend keeps no copy");
            ungpu_dataset_release(&got);
        } else {
            CHECK(&h, false, "setup of the ownership test failed");
        }
        ungpu_backend_destroy(be);
    }

    
    {
        unGPUConfig cfg = test_config();
        unGPUCycleInfo ci;
        bool match = false;
        SimScene s;
        H ph;
        uint32_t ref[SIM_W * SIM_H];
        ungpu_sim_scene_defaults(&s);
        if (!contract_reference(ref)) CHECK(&h, false, "could not render the reference frame");
        if (h_open(&ph, out, 0, &cfg)) {
            h_frame(&ph, &s, &ci, &match);                        
            const size_t logged = ungpu_sim_submission_count(ph.be);

            unGPUCapture pc;
            ungpu_sim_capture_begin(&pc, ph.be);
            ungpu_dataset_init(&ds);
            CHECK(&ph, ungpu_capture_feed(&pc, &ops[0], &ds, &ready) == UNGPU_OK && !ready, "operation 1 stored");
            CHECK(&ph, ungpu_capture_feed(&pc, &ops[1], &ds, &ready) == UNGPU_OK && !ready, "operation 2 stored");
            CHECK(&ph, ungpu_sim_forwarded_ops(ph.be) == 0, "while capture succeeds nothing is passed through");
            unGPURawOp bad = ops[2];
            bad.blob = NULL; bad.blob_size = 16;                  
            st = ungpu_capture_feed(&pc, &bad, &ds, &ready);
            CHECK(&ph, st != UNGPU_OK && !ready, "an operation that cannot be preserved is reported explicitly (got %s)", ungpu_status_str(st));
            CHECK(&ph, ungpu_sim_forwarded_ops(ph.be) == 3, "the stored operations were flushed in order, then the failing one passed through");
            CHECK(&ph, ungpu_capture_feed(&pc, &ops[3], &ds, &ready) == UNGPU_OK && ready, "the rest of the dataset passes through and PRESENT closes it");
            CHECK(&ph, ds.forwarded && !ds.complete && ds.op_count == 0 && ds.ops == NULL,
                  "the result is forwarded, NOT complete, and carries no operations");
            CHECK(&ph, ungpu_sim_forwarded_ops(ph.be) == 4, "every original operation was passed through exactly once");
            CHECK(&ph, memcmp(ref, ungpu_sim_display(ph.be), sizeof ref) == 0,
                  "passed through unchanged and in order: the output is exactly the intended frame");
            ungpu_sim_capture_end(&pc);

            if (ungpu_sim_enqueue(ph.be, &ds) != UNGPU_OK) ungpu_dataset_release(&ds);
            memset(&ci, 0, sizeof ci);
            st = ungpu_runtime_step(&ph.rt, &ci);
            CHECK(&ph, st == UNGPU_OK && ci.forwarded && !ci.submitted, "the runtime sees a forwarded dataset and does not submit it (got %s)", ungpu_status_str(st));
            CHECK(&ph, ungpu_sim_submission_count(ph.be) == logged, "UNGPU submitted nothing for it");
            CHECK(&ph, !ph.rt.have_baseline && ci.baseline_lost && ph.rt.metrics.forwarded_datasets == 1, "X is voided");
            if (h_frame(&ph, &s, &ci, &match)) CHECK(&ph, ci.was_baseline && match, "the next complete dataset establishes a fresh baseline");

            
            ungpu_sim_capture_begin(&pc, ph.be);
            ungpu_dataset_init(&ds);
            CHECK(&ph, ungpu_capture_feed(&pc, &ops[0], &ds, &ready) == UNGPU_OK && ungpu_capture_feed(&pc, &ops[1], &ds, &ready) == UNGPU_OK, "two operations stored");
            const uint64_t before = ungpu_sim_forwarded_ops(ph.be);
            CHECK(&ph, ungpu_capture_report_uncapturable(&pc) == UNGPU_OK && ungpu_sim_forwarded_ops(ph.be) == before + 2, "reporting flushes what was stored, in order");
            CHECK(&ph, ungpu_sim_forward(ph.be->ctx, &ops[2]) == UNGPU_OK, "the layer passes through the operation it could not build");
            CHECK(&ph, ungpu_capture_feed(&pc, &ops[3], &ds, &ready) == UNGPU_OK && ready && ds.forwarded && !ds.complete, "and the dataset still closes as forwarded");
            CHECK(&ph, memcmp(ref, ungpu_sim_display(ph.be), sizeof ref) == 0, "order preserved across the report: same output");
            ungpu_sim_capture_end(&pc);
            ungpu_dataset_release(&ds);

            
            s.inject_opaque = true;
            memset(&ci, 0, sizeof ci);
            if (h_frame(&ph, &s, &ci, &match)) {
                CHECK(&ph, ci.submitted && !ci.forwarded && ci.submitted_mode == UNGPU_Z_ORDINARY && match,
                      "an opaque operation forces ordinary execution of its (complete) dataset");
            }
            fprintf(out, "  capture failure: flushed in order, passed through, never submitted, fresh baseline next\n");
            h_fold(&ph, &h.failures, &h.checks);
            h_close(&ph);
            h_fold(&ph, &h.failures, &h.checks);
        } else {
            h.failures += ph.failures;
        }
    }

    
    {
        unGPURawOp bad = ops[2];
        bad.blob = NULL; bad.blob_size = 16;
        ungpu_capture_init(&cap);
        ungpu_dataset_init(&ds);
        CHECK(&h, ungpu_capture_feed(&cap, &ops[0], &ds, &ready) == UNGPU_OK && !ready, "stored");
        st = ungpu_capture_feed(&cap, &bad, &ds, &ready);
        CHECK(&h, st != UNGPU_OK && !ready, "failure reported even when nothing can be passed through");
        CHECK(&h, ungpu_capture_feed(&cap, &ops[3], &ds, &ready) != UNGPU_OK && ready && ds.forwarded && !ds.complete,
              "the dataset is emitted forwarded and incomplete, never complete");
        ungpu_dataset_release(&ds);
        ungpu_capture_shutdown(&cap);
    }
    h_fold(&h, failures, checks);
}


static void test_submission_route(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[route] one route per dataset: ordinary Y OR rebuilt Z, never both; fences and completion\n");
    unGPUConfig cfg = test_config();
    H h;
    unGPUCycleInfo last_info;
    unGPUZMode modes[8];
    size_t frames = 0;
    memset(&last_info, 0, sizeof last_info);
    if (!h_open(&h, out, 2, &cfg)) { h_fold(&h, failures, checks); return; }
    SimScene s;
    ungpu_sim_scene_defaults(&s);

    EXPECT_FRAME(&h, "initial dataset (X)", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
    modes[frames++] = last_info.submitted_mode;
    CHECK(&h, last_info.submitted && !last_info.forwarded, "the first dataset is submitted, once");
    EXPECT_FRAME(&h, "identical Y -> Z (no impact)", &s, UNGPU_STREAM_FALLBACK_NO_IMPACT, UNGPU_Z_NO_IMPACT);
    modes[frames++] = last_info.submitted_mode;
    s.objects[0].x += 5; s.objects[0].y += 2;
    EXPECT_FRAME(&h, "moved object -> Z (micro-pixel)", &s, UNGPU_STREAM_MICRO_PIXEL, UNGPU_Z_INCREMENTAL);
    modes[frames++] = last_info.submitted_mode;
    s.objects[s.object_count++] = (SimObject){ 20, 28, 8, 6, 0xDD };
    EXPECT_FRAME(&h, "structure change -> ordinary Y", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
    modes[frames++] = last_info.submitted_mode;
    s.cam_yaw_px = 3;
    EXPECT_FRAME(&h, "camera pan -> Z (camera)", &s, UNGPU_STREAM_CAMERA, UNGPU_Z_INCREMENTAL);
    modes[frames++] = last_info.submitted_mode;

    const size_t n = ungpu_sim_submission_count(h.be);
    CHECK(&h, n == frames, "exactly one submission per dataset (%zu submissions, %zu datasets)", n, frames);
    uint64_t prev_seq = 0, prev_fence = 0;
    for (size_t i = 0; i < n && i < frames; i++) {
        SimSubmission e;
        if (!ungpu_sim_submission(h.be, i, &e)) { CHECK(&h, false, "log entry %zu missing", i); continue; }
        CHECK(&h, e.accepted && e.fence != 0, "submission %zu was accepted with a valid fence", i);
        CHECK(&h, e.ordinary == (modes[i] == UNGPU_Z_ORDINARY), "dataset %zu went through the %s route, as decided", i, e.ordinary ? "ordinary" : "Z");
        CHECK(&h, e.sequence > prev_seq, "datasets reach execution in sequence order and none twice");
        CHECK(&h, e.fence > prev_fence, "fences strictly increase");
        if (!e.ordinary) CHECK(&h, e.ops_executed <= e.dataset_ops, "Z executes a SUBSET of Y's operations, never a replacement frame");
        if (modes[i] == UNGPU_Z_NO_IMPACT) CHECK(&h, e.ops_executed < e.dataset_ops, "no-impact executes only the mandatory operations");
        prev_seq = e.sequence; prev_fence = e.fence;
    }
    
    {
        const uint64_t done = h.be->completed_fence(h.be->ctx);
        CHECK(&h, done <= prev_fence && done + 2 == prev_fence, "completed_fence lags the latest fence by the backend's latency, never ahead (%llu vs %llu)",
              (unsigned long long)done, (unsigned long long)prev_fence);
        h.be->wait_idle(h.be->ctx);
        CHECK(&h, h.be->completed_fence(h.be->ctx) == prev_fence, "wait_idle completes everything previously accepted");
    }
    
    CHECK(&h, h.be->presented_count(h.be->ctx) == frames, "each dataset presented the retained output once (%llu presents, %zu datasets)",
          (unsigned long long)h.be->presented_count(h.be->ctx), frames);
    h_fold(&h, failures, checks);
    h_close(&h);
    h_fold(&h, failures, checks);
}


static unGPUStatus (*g_real_submit)(void *, const unGPURawDataset *, const unGPUUpdateWork *, uint64_t *);
static int g_fence_tamper;                    
static uint64_t g_last_good_fence;

static unGPUStatus tamper_submit(void *ctx, const unGPURawDataset *ds, const unGPUUpdateWork *w, uint64_t *fence)
{
    unGPUStatus st = g_real_submit(ctx, ds, w, fence);
    if (st != UNGPU_OK) return st;
    if (g_fence_tamper == 1)      { *fence = 0;                 g_fence_tamper = 0; }
    else if (g_fence_tamper == 2) { *fence = g_last_good_fence; g_fence_tamper = 0; }
    else g_last_good_fence = *fence;
    return st;
}

static void test_fence_contract(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[fence] a successful submission must return a valid, increasing fence\n");
    unGPUConfig cfg = test_config();
    H h;
    unGPUCycleInfo ci;
    bool match;
    SimScene s;
    ungpu_sim_scene_defaults(&s);
    if (!h_open(&h, out, 0, &cfg)) { h_fold(&h, failures, checks); return; }
    g_real_submit = h.be->submit;
    g_fence_tamper = 0;
    g_last_good_fence = 0;
    h.be->submit = tamper_submit;
    h_frame(&h, &s, &ci, &match);

    for (int mode = 1; mode <= 2; mode++) {
        s.objects[0].x += 3;
        unGPURawDataset ds;
        if (ungpu_sim_build_dataset(&s, &ds) == UNGPU_OK && ungpu_sim_enqueue(h.be, &ds) != UNGPU_OK) ungpu_dataset_release(&ds);
        g_fence_tamper = mode;
        memset(&ci, 0, sizeof ci);
        const unGPUStatus st = ungpu_runtime_step(&h.rt, &ci);
        CHECK(&h, st == UNGPU_ERR_BACKEND, "%s fence must be treated as a failure of unknown effect (got %s)",
              mode == 1 ? "a zero" : "a repeated", ungpu_status_str(st));
        CHECK(&h, !h.rt.have_baseline && ci.baseline_lost, "X is voided, and the dataset is not retried");
        CHECK(&h, h.be->completed_fence(h.be->ctx) >= g_last_good_fence, "the runtime waited for the untracked work to finish");
        s.objects[0].x += 1;
        if (h_frame(&h, &s, &ci, &match)) CHECK(&h, ci.was_baseline && match, "a fresh baseline follows");
    }
    h_fold(&h, failures, checks);
    h_close(&h);
    h_fold(&h, failures, checks);
}


static void test_runtime_intake(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[intake] stale, duplicate and identity-reusing datasets are refused, never submitted\n");
    unGPUConfig cfg = test_config();
    H h;
    unGPUCycleInfo ci;
    bool match;
    SimScene s;
    ungpu_sim_scene_defaults(&s);

    
    if (!h_open(&h, out, 0, &cfg)) { h_fold(&h, failures, checks); return; }
    h_frame(&h, &s, &ci, &match);
    SimSubmission first;
    memset(&first, 0, sizeof first);
    CHECK(&h, ungpu_sim_submission(h.be, 0, &first), "the first submission is logged");
    const size_t logged = ungpu_sim_submission_count(h.be);
    for (int variant = 0; variant < 3; variant++) {
        unGPURawDataset ds;
        if (ungpu_sim_build_dataset(&s, &ds) != UNGPU_OK) { CHECK(&h, false, "build"); continue; }
        ds.sequence = variant == 0 ? first.sequence : (variant == 1 ? 0 : (first.sequence > 1 ? first.sequence - 1 : 0));
        if (ungpu_sim_enqueue(h.be, &ds) != UNGPU_OK) ungpu_dataset_release(&ds);
        memset(&ci, 0, sizeof ci);
        const unGPUStatus st = ungpu_runtime_step(&h.rt, &ci);
        CHECK(&h, st == UNGPU_ERR_VALIDATION && !ci.submitted, "%s sequence is refused (got %s)",
              variant == 0 ? "a duplicate" : (variant == 1 ? "an unassigned" : "a stale"), ungpu_status_str(st));
    }
    CHECK(&h, ungpu_sim_submission_count(h.be) == logged, "none of them reached execution");
    CHECK(&h, h.rt.metrics.refused_datasets == 3 && h.rt.have_baseline, "they were counted, and nothing was executed so X stays valid");
    if (h_frame(&h, &s, &ci, &match)) CHECK(&h, ci.submitted && match, "the next genuine dataset proceeds normally");
    h_fold(&h, failures, checks);
    h_close(&h);
    h_fold(&h, failures, checks);

    
    ungpu_sim_scene_defaults(&s);
    if (!h_open(&h, out, 2, &cfg)) { h_fold(&h, failures, checks); return; }
    h_frame(&h, &s, &ci, &match);
    s.transient_id = 10;
    h_frame(&h, &s, &ci, &match);                                 
    const size_t before = ungpu_sim_submission_count(h.be);
    {
        unGPURawDataset ds;
        if (ungpu_sim_build_dataset(&s, &ds) == UNGPU_OK && ungpu_sim_enqueue(h.be, &ds) != UNGPU_OK) ungpu_dataset_release(&ds);
        memset(&ci, 0, sizeof ci);
        const unGPUStatus st = ungpu_runtime_step(&h.rt, &ci);
        CHECK(&h, st == UNGPU_ERR_LIFETIME && !ci.submitted, "re-creating a still-tracked identity is refused (got %s)", ungpu_status_str(st));
        CHECK(&h, ungpu_sim_submission_count(h.be) == before, "it was not submitted");
        CHECK(&h, !h.rt.have_baseline && ci.baseline_lost && h.rt.metrics.refused_datasets == 1, "X is voided and the refusal counted");
    }
    s.transient_id = 0;
    if (h_frame(&h, &s, &ci, &match)) CHECK(&h, ci.was_baseline && match, "a fresh baseline follows");
    h_fold(&h, failures, checks);
    h_close(&h);
    h_fold(&h, failures, checks);
}


static void test_defaults_and_version(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[defaults] camera and governor off, micro-pixel on; one version string\n");
    H h;
    memset(&h, 0, sizeof h);
    h.out = out;
    unGPUConfig c;
    ungpu_config_defaults(&c);
    CHECK(&h, !c.enable_camera, "the Camera Update Unit is OFF by default");
    CHECK(&h, c.enable_micro_pixel, "Micro-Pixel Update is on");
    CHECK(&h, !(c.target_loops_per_second > 0.0), "the Passive FPS Governor is off by default");

    unGPUCycleInfo last_info;
    memset(&last_info, 0, sizeof last_info);
    SimScene s;
    ungpu_sim_scene_defaults(&s);
    H ph;
    if (h_open(&ph, out, 0, &c)) {
        EXPECT_FRAME(&ph, "baseline (default configuration)", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
        s.cam_yaw_px = 3;
        EXPECT_FRAME(&ph, "pan 3px: camera unit is off -> ordinary", &s, UNGPU_STREAM_FALLBACK_ORDINARY, UNGPU_Z_ORDINARY);
        CHECK(&ph, last_info.camera_reason && strstr(last_info.camera_reason, "disabled"), "the reason says the camera unit is disabled");
        s.objects[0].x += 5; s.objects[0].y += 2;
        EXPECT_FRAME(&ph, "moved object: micro-pixel works by default", &s, UNGPU_STREAM_MICRO_PIXEL, UNGPU_Z_INCREMENTAL);
        h_fold(&ph, &h.failures, &h.checks);
        h_close(&ph);
        h_fold(&ph, &h.failures, &h.checks);
    } else {
        h.failures += ph.failures;
    }

    FILE *f = tmpfile();
    if (f) {
        char buf[256];
        ui_print_banner(f);
        rewind(f);
        const size_t got = fread(buf, 1, sizeof buf - 1, f);
        buf[got] = '\0';
        CHECK(&h, strstr(buf, UNGPU_CODE_NAME) != NULL &&
                  strstr(buf, UNGPU_VERSION) != NULL && strstr(buf, UNGPU_STEP_LABEL) != NULL,
              "the launcher banner shows the code name and version (%s %s %s)",
              UNGPU_CODE_NAME, UNGPU_VERSION, UNGPU_STEP_LABEL);
        fclose(f);
    }
    h_fold(&h, failures, checks);
}


static void test_rebuilder_validation(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[rebuilder] the last validation boundary refuses every unsafe plan\n");
    H h;
    memset(&h, 0, sizeof h);
    h.out = out;
    unGPUBackend *be = ungpu_sim_backend_create(0);
    if (!be) { h.failures++; h_fold(&h, failures, checks); return; }

    SimScene s;
    ungpu_sim_scene_defaults(&s);                            
    unGPURawDataset ds;
    if (ungpu_sim_build_dataset(&s, &ds) != UNGPU_OK) { h.failures++; ungpu_backend_destroy(be); h_fold(&h, failures, checks); return; }
    unGPURebuildResult rr;
    unGPUZPlan p;
    const unGPUResourceId scratch = { SIM_TEXTURE_ID, 1 };
    size_t accepted_calls = 0;                               

#define PLAN(m_, arr_, n_) do { memset(&p, 0, sizeof p); p.mode = (m_); p.replay = (arr_); p.replay_count = (n_); } while (0)

    unGPUReplayOp good[] = { { 0, false }, { 5, false } };
    PLAN(UNGPU_Z_NO_IMPACT, good, 2);
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_OK && rr.ops_submitted == 2,
          "a correct no-impact plan is accepted"); accepted_calls++;

    unGPUReplayOp no_camera[] = { { 5, false } };
    PLAN(UNGPU_Z_NO_IMPACT, no_camera, 1);
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION, "dropping the camera operation is refused");

    unGPUReplayOp with_draw[] = { { 0, false }, { 1, false }, { 5, false } };
    PLAN(UNGPU_Z_NO_IMPACT, with_draw, 3);
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION, "no-impact plan containing a draw is refused");

    PLAN(UNGPU_Z_NO_IMPACT, NULL, 2);
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION, "NULL replay with a count is refused");

    unGPUReplayOp no_present[] = { { 0, false } };
    PLAN(UNGPU_Z_NO_IMPACT, no_present, 1);
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION, "a plan that never presents is refused");

    PLAN((unGPUZMode)99, good, 2);
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION, "an unknown plan mode is refused");

    unGPUReplayOp unordered[] = { { 5, false }, { 0, false } };
    PLAN(UNGPU_Z_NO_IMPACT, unordered, 2);
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION, "out-of-order replay is refused");

    unGPUReplayOp all[] = { { 0, false }, { 1, true }, { 2, true }, { 3, true }, { 4, true }, { 5, false } };
    PLAN(UNGPU_Z_INCREMENTAL, all, 6);
    p.reproject = true;
    p.regions[0] = ungpu_rect_make(0, 0, 8, 8); p.region_count = 1;
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION, "reprojection without a scratch destination is refused");
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, &scratch, &rr) == UNGPU_OK, "reprojection with a scratch destination is accepted"); accepted_calls++;

    PLAN(UNGPU_Z_INCREMENTAL, all, 6);
    p.regions[0] = ungpu_rect_make(0, 0, 8, 8); p.regions[1] = ungpu_rect_make(4, 4, 12, 12); p.region_count = 2;
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION, "overlapping regions are refused");

    PLAN(UNGPU_Z_INCREMENTAL, all, 6);                       
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION, "scissored work without a region is refused");

    ds.forwarded = true;
    PLAN(UNGPU_Z_ORDINARY, NULL, 0);
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION, "a forwarded dataset is never submitted");
    ds.forwarded = false;
    ds.complete = false;
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION, "an incomplete dataset is never submitted");
    ds.complete = true;
    CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_OK, "the ordinary path accepts a valid dataset"); accepted_calls++;
    ungpu_dataset_release(&ds);

    s.transient_id = 10;                                     
    if (ungpu_sim_build_dataset(&s, &ds) == UNGPU_OK) {
        size_t destroy_idx = 0, create_idx = 0, present_idx = ds.op_count - 1;
        for (size_t i = 0; i < ds.op_count; i++) {
            if (ds.ops[i].kind == UNGPU_OP_RES_DESTROY) destroy_idx = i;
            if (ds.ops[i].kind == UNGPU_OP_RES_CREATE) create_idx = i;
        }
        unGPUReplayOp with_destroy[] = { { 0, false }, { (uint32_t)create_idx, false },
                                         { (uint32_t)destroy_idx, false }, { (uint32_t)present_idx, false } };
        PLAN(UNGPU_Z_NO_IMPACT, with_destroy, 4);
        CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION, "destroy operations are never replayed");
        ungpu_dataset_release(&ds);
    }

    s.transient_id = 0; s.inject_opaque = true;
    if (ungpu_sim_build_dataset(&s, &ds) == UNGPU_OK) {
        unGPUReplayOp mand[] = { { 0, false }, { (uint32_t)(ds.op_count - 1), false } };
        PLAN(UNGPU_Z_NO_IMPACT, mand, 2);
        CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_ERR_VALIDATION,
              "a non-ordinary plan over a dataset with an opaque operation is refused");
        PLAN(UNGPU_Z_ORDINARY, NULL, 0);
        CHECK(&h, dataset_rebuilder_execute(&p, &ds, be, NULL, &rr) == UNGPU_OK, "...but the ordinary path still forwards it unchanged"); accepted_calls++;
        ungpu_dataset_release(&ds);
    }
#undef PLAN
    CHECK(&h, be->error_count(be->ctx) == 0, "validation tests must not cause lifetime violations");
    CHECK(&h, ungpu_sim_submission_count(be) == accepted_calls,
          "every invalid plan was rejected BEFORE submission: the backend received only the %zu valid ones (it received %zu)",
          accepted_calls, ungpu_sim_submission_count(be));
    ungpu_backend_destroy(be);
    h_fold(&h, failures, checks);
}


static void test_memory_manager(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[gc] resource ownership and fence-based lifetime\n");
    H h;
    memset(&h, 0, sizeof h);
    h.out = out;
    unGPUBackend *be = ungpu_sim_backend_create(0);
    if (!be) { h.failures++; h_fold(&h, failures, checks); return; }

    
    unGPUBackend bad = *be;
    unGPUMemoryManager m;
    bad.completed_fence = NULL;
    CHECK(&h, mem_init(&m, &bad) == UNGPU_ERR_INVALID_ARG, "a backend without completed_fence must be refused");
    bad = *be; bad.wait_idle = NULL;
    CHECK(&h, mem_init(&m, &bad) == UNGPU_ERR_INVALID_ARG, "a backend without wait_idle must be refused");
    bad = *be; bad.destroy_resource = NULL;
    CHECK(&h, mem_init(&m, &bad) == UNGPU_ERR_INVALID_ARG, "a backend without destroy_resource must be refused");
    {
        unGPUConfig cfg = test_config();
        unGPURuntime rt;
        bad = *be; bad.completed_fence = NULL;
        CHECK(&h, ungpu_runtime_init(&rt, &cfg, &bad) == UNGPU_ERR_INVALID_ARG, "the runtime refuses such a backend too");
    }

    
    SimScene s;
    ungpu_sim_scene_defaults(&s);
    unGPURawDataset ra, rb;
    GirDataset ga, gb;
    s.transient_id = 10;
    unGPUStatus st = ungpu_sim_build_dataset(&s, &ra);
    s.transient_id = 11;
    unGPUStatus st2 = ungpu_sim_build_dataset(&s, &rb);
    if (st != UNGPU_OK || st2 != UNGPU_OK || gir_build(&ga, &ra) != UNGPU_OK || gir_build(&gb, &rb) != UNGPU_OK ||
        mem_init(&m, be) != UNGPU_OK) {
        CHECK(&h, false, "setup of the ownership test failed");
        ungpu_backend_destroy(be);
        h_fold(&h, failures, checks);
        return;
    }
    uint64_t fence = 0;
    CHECK(&h, be->submit(be->ctx, &ra, NULL, &fence) == UNGPU_OK, "submit dataset A");
    CHECK(&h, mem_track_raw(&m, &ra) == UNGPU_OK, "track A");
    mem_note_raw_submission(&m, &ra, fence);
    CHECK(&h, mem_sync_owner_refs(&m, UNGPU_OWNER_X, &ga) == UNGPU_OK, "X := A");
    CHECK(&h, mem_request_release(&m, (unGPUResourceId){ 10, 1 }) == UNGPU_OK, "the game destroys resource 10");
    mem_collect(&m);
    CHECK(&h, ungpu_sim_destroyed_count(be) == 0, "a referenced resource is not reclaimed");
    CHECK(&h, mem_sync_owner_refs(&m, UNGPU_OWNER_X, &gb) == UNGPU_OK, "X := B (A is no longer referenced)");
    mem_collect(&m);
    CHECK(&h, ungpu_sim_destroyed_count(be) == 1, "once unreferenced and the fence has completed, it is reclaimed");

    
    CHECK(&h, mem_track(&m, (unGPUResourceId){ UNGPU_SCRATCH_ID_BASE + 9, 1 }, 1, false) == UNGPU_ERR_INVALID_ARG,
          "a game resource cannot be tracked inside the scratch namespace");

    
    unGPUResourceId scratch;
    CHECK(&h, mem_acquire_scratch(&m, 600, &scratch) == UNGPU_OK && scratch.id >= UNGPU_SCRATCH_ID_BASE, "acquire scratch");
    CHECK(&h, mem_request_release(&m, scratch) == UNGPU_OK, "release scratch");
    mem_collect(&m);
    CHECK(&h, ungpu_sim_destroyed_count(be) == 2, "scratch is destroyed once released and idle");
    mem_shutdown(&m);

    gir_release(&ga); gir_release(&gb);
    ungpu_dataset_release(&ra); ungpu_dataset_release(&rb);
    CHECK(&h, be->error_count(be->ctx) == 0, "no lifetime violations");
    ungpu_backend_destroy(be);
    h_fold(&h, failures, checks);
}


static void test_session(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[session] invalidation, and forced-ordinary baseline sampling\n");
    unGPUConfig cfg = test_config();
    H h;
    unGPUCycleInfo ci;
    bool match;
    SimScene s;
    ungpu_sim_scene_defaults(&s);

    if (!h_open(&h, out, 0, &cfg)) { h_fold(&h, failures, checks); return; }
    h_frame(&h, &s, &ci, &match);
    h_frame(&h, &s, &ci, &match);
    ungpu_sim_set_session_valid(h.be, false);
    unGPUStatus st = ungpu_runtime_step(&h.rt, &ci);
    CHECK(&h, st == UNGPU_ERR_SESSION_INVALID, "invalid session must be reported");
    CHECK(&h, !h.rt.have_baseline, "baseline must be voided with the session");
    ungpu_sim_set_session_valid(h.be, true);
    if (h_frame(&h, &s, &ci, &match))
        CHECK(&h, ci.was_baseline && match, "a new baseline must be established before optimizing again");
    h_fold(&h, failures, checks);
    h_close(&h);
    h_fold(&h, failures, checks);

    fprintf(out, "[honesty] forced-ordinary baseline sampling (Contract H)\n");
    cfg = test_config();
    cfg.baseline_sample_interval = 3;
    if (!h_open(&h, out, 0, &cfg)) { h_fold(&h, failures, checks); return; }
    for (int i = 0; i < 14; i++) h_frame(&h, &s, &ci, &match);
    CHECK(&h, h.rt.metrics.gpu_samples_baseline >= 4, "baseline samples should have been collected");
    ungpu_metrics_report(&h.rt.metrics, &h.rt.gov, out);
    h_fold(&h, failures, checks);
    h_close(&h);
    h_fold(&h, failures, checks);
}


static void test_units(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[units] GIR, numerics, launcher input, governor\n");
    H h;
    memset(&h, 0, sizeof h);
    h.out = out;

    
    SimScene s;
    ungpu_sim_scene_defaults(&s);
    unGPURawDataset a, b, c;
    GirDataset ga, gb, gc;
    GirDelta d;
    CHECK(&h, ungpu_sim_build_dataset(&s, &a) == UNGPU_OK, "build a");
    s.objects[1].x += 3;
    CHECK(&h, ungpu_sim_build_dataset(&s, &b) == UNGPU_OK, "build b");
    s.object_count--;
    CHECK(&h, ungpu_sim_build_dataset(&s, &c) == UNGPU_OK, "build c");
    CHECK(&h, gir_build(&ga, &a) == UNGPU_OK && gir_build(&gb, &b) == UNGPU_OK &&
              gir_build(&gc, &c) == UNGPU_OK, "gir_build");
    CHECK(&h, ga.has_present_target && ga.has_surface && ga.has_camera && ga.camera_count == 1,
          "GIR facts: target, surface, exactly one camera");
    CHECK(&h, ga.dep_count > 0 && gir_find_resource(&ga, (unGPUResourceId){ SIM_TARGET_ID, 1 }) != NULL,
          "GIR dependencies and resource table");
    CHECK(&h, gir_compare(&ga, &ga, &d) == UNGPU_OK && d.identical, "identical datasets compare equal");
    gir_delta_release(&d);
    CHECK(&h, gir_compare(&ga, &gb, &d) == UNGPU_OK && !d.identical && d.change_count == 1 &&
              d.changes[0].kind == GIR_CHG_MODIFIED && d.non_camera_change && !d.camera_changed,
          "one modified draw is reported as exactly one change");
    gir_delta_release(&d);
    CHECK(&h, gir_compare(&gb, &gc, &d) == UNGPU_OK && d.structure_changed && d.change_count >= 1,
          "removed draw is a structural change");
    gir_delta_release(&d);
    gir_release(&ga); gir_release(&gb); gir_release(&gc);

    
    {
        GirDataset g;
        b.ops[1].reads[0] = (unGPUResourceId){ UNGPU_SCRATCH_ID_BASE, 1 }; b.ops[1].read_count = 1;
        CHECK(&h, gir_build(&g, &b) == UNGPU_ERR_VALIDATION, "GIR rejects the reserved id range");
        b.ops[1].read_count = 0;
        b.ops[1].region_valid = true; b.ops[1].region = ungpu_rect_make(0, 0, INT32_MAX, 4);
        CHECK(&h, gir_build(&g, &b) == UNGPU_ERR_VALIDATION, "GIR rejects out-of-range footprints");
        b.ops[1].region = ungpu_rect_make(0, 0, SIM_W, SIM_H);
        b.forwarded = true;
        CHECK(&h, gir_build(&g, &b) == UNGPU_ERR_VALIDATION, "GIR rejects forwarded datasets");
        b.forwarded = false;
        b.ops[1].region.x0 = 1;                             
        CHECK(&h, gir_build(&g, &b) == UNGPU_OK && !g.has_surface, "surface stays unknown unless the clear is a full-target clear");
        gir_release(&g);
    }
    ungpu_dataset_release(&a); ungpu_dataset_release(&b); ungpu_dataset_release(&c);

    
    {
        SimScene w;
        ungpu_sim_scene_defaults(&w);
        w.shadow_pass = true; w.shadow_overwrite = true;
        unGPURawDataset r;
        GirDataset g;
        bool waw = false, raw_dep = false;
        if (ungpu_sim_build_dataset(&w, &r) == UNGPU_OK && gir_build(&g, &r) == UNGPU_OK) {
            for (size_t i = 0; i < g.dep_count; i++) {
                if (g.deps[i].kind == GIR_DEP_WAW) waw = true;
                if (g.deps[i].kind == GIR_DEP_RAW) raw_dep = true;
                if (i && g.deps[i].to < g.deps[i - 1].to) CHECK(&h, false, "dependencies must stay sorted by consumer");
            }
            CHECK(&h, waw && raw_dep, "GIR records RAW and WAW dependency edges");
            gir_release(&g);
            ungpu_dataset_release(&r);
        } else {
            CHECK(&h, false, "could not build the dependency scene");
        }

        unGPUCapture cap;
        ungpu_capture_init(&cap);
        ungpu_dataset_init(&r);
        bool ready = false;
        unGPURawOp cam;
        memset(&cam, 0, sizeof cam);
        cam.kind = UNGPU_OP_SET_CAMERA; cam.camera_valid = true;
        cam.camera.projection = UNGPU_PROJ_PAN_2D; cam.camera.fov_x = 1; cam.camera.fov_y = 0.5f;
        cam.camera.surface_w = SIM_W; cam.camera.surface_h = SIM_H;
        unGPURawOp pr;
        memset(&pr, 0, sizeof pr);
        pr.kind = UNGPU_OP_PRESENT; pr.reads[0] = (unGPUResourceId){ SIM_TARGET_ID, 1 }; pr.read_count = 1;
        ungpu_capture_feed(&cap, &cam, &r, &ready);
        ungpu_capture_feed(&cap, &cam, &r, &ready);
        ungpu_capture_feed(&cap, &pr, &r, &ready);
        CHECK(&h, ready && gir_build(&g, &r) == UNGPU_OK && g.camera_count == 2 && !g.has_camera,
              "two camera records mean no authoritative pose: the camera unit is off");
        gir_release(&g);
        ungpu_dataset_release(&r);
        ungpu_capture_shutdown(&cap);

        
        unGPURawDataset c1, c2;
        GirDataset g1, g2;
        bool built = true;
        unGPURawOp mk;
        memset(&mk, 0, sizeof mk);
        mk.kind = UNGPU_OP_RES_CREATE; mk.writes[0] = (unGPUResourceId){ 50, 1 }; mk.write_count = 1;
        mk.size_bytes = 100; mk.payload_hash = 7;
        for (int k = 0; k < 2; k++) {
            unGPURawDataset *dst = k ? &c2 : &c1;
            ungpu_capture_init(&cap);
            ungpu_dataset_init(dst);
            mk.size_bytes = k ? 200 : 100;
            built = built && ungpu_capture_feed(&cap, &mk, dst, &ready) == UNGPU_OK;
            built = built && ungpu_capture_feed(&cap, &pr, dst, &ready) == UNGPU_OK && ready;
            ungpu_capture_shutdown(&cap);
        }
        CHECK(&h, built && gir_build(&g1, &c1) == UNGPU_OK && gir_build(&g2, &c2) == UNGPU_OK &&
                  g1.records[0].sig != g2.records[0].sig, "allocation size must change the operation signature");
        gir_release(&g1); gir_release(&g2);
        ungpu_dataset_release(&c1); ungpu_dataset_release(&c2);
    }

    
    {
        const unGPURect big = { INT32_MIN, INT32_MIN, INT32_MAX, INT32_MAX };
        CHECK(&h, ungpu_rect_area(big) == INT64_MAX, "area of the largest rectangle saturates instead of wrapping");
        const unGPURect edge = { INT32_MAX - 1, 0, INT32_MAX, 1 };
        CHECK(&h, ungpu_rect_translate(edge, 100, 0).x1 == INT32_MAX, "translate saturates");
        const unGPURect low = { INT32_MIN, 0, INT32_MIN + 1, 1 };
        CHECK(&h, ungpu_rect_inflate(low, 1000).x0 == INT32_MIN, "inflate saturates");
        CHECK(&h, ungpu_sat_add_u64(UINT64_MAX, 5) == UINT64_MAX, "saturating add");
    }

    
    {
        unGPUConfig cfg = test_config();
        CHECK(&h, ungpu_config_validate(&cfg) == UNGPU_OK, "default configuration is valid");
        cfg.micro_pixel_max_area_fraction = NAN;
        CHECK(&h, ungpu_config_validate(&cfg) == UNGPU_ERR_INVALID_ARG, "NaN in the configuration is rejected");
        cfg = test_config(); cfg.target_loops_per_second = 1e-10;
        CHECK(&h, ungpu_config_validate(&cfg) == UNGPU_ERR_INVALID_ARG,
              "a loop rate below the governor minimum is rejected");
        cfg = test_config(); cfg.target_loops_per_second = UNGPU_GOV_MIN_HZ;
        CHECK(&h, ungpu_config_validate(&cfg) == UNGPU_OK,
              "the governor minimum is accepted");
        cfg = test_config(); cfg.target_loops_per_second = -1.0;
        CHECK(&h, ungpu_config_validate(&cfg) == UNGPU_ERR_INVALID_ARG,
              "a negative loop rate is rejected");
        cfg = test_config(); cfg.target_loops_per_second = INFINITY;
        unGPUBackend *be = ungpu_sim_backend_create(0);
        unGPURuntime rt;
        CHECK(&h, be && ungpu_runtime_init(&rt, &cfg, be) == UNGPU_ERR_INVALID_ARG, "runtime refuses a non-finite loop rate");
        ungpu_backend_destroy(be);

        unGPUGovernor g;
        CHECK(&h, gov_init(&g, NAN) == UNGPU_ERR_INVALID_ARG && !g.enabled, "governor rejects NaN");
        CHECK(&h, gov_init(&g, -5.0) == UNGPU_ERR_INVALID_ARG && !g.enabled, "governor rejects negative rates");
        CHECK(&h, gov_init(&g, 1e-10) == UNGPU_ERR_INVALID_ARG && !g.enabled,
              "governor rejects rates below the minimum");
        CHECK(&h, gov_init(&g, 5e-324) == UNGPU_ERR_INVALID_ARG && !g.enabled,
              "governor rejects denormal rates that would overflow the interval");
        CHECK(&h, gov_init(&g, UNGPU_GOV_MIN_HZ) == UNGPU_OK && g.enabled && g.interval_ns > 0,
              "the governor minimum is accepted");
        CHECK(&h, gov_init(&g, 1e12) == UNGPU_ERR_INVALID_ARG && !g.enabled, "governor rejects absurd rates");
        CHECK(&h, gov_init(&g, 0.0) == UNGPU_OK && !g.enabled, "0 disables pacing");
        CHECK(&h, gov_init(&g, 60.0) == UNGPU_OK && g.enabled && g.interval_ns > 0, "60 Hz is accepted");

        

        gov_init(&g, 300.0);
        const uint64_t t0 = ungpu_now_ns();
        for (int i = 0; i < 30; i++) gov_wait(&g);
        const double ms_elapsed = (double)(ungpu_now_ns() - t0) / 1e6;
        CHECK(&h, ms_elapsed >= 90.0 && ms_elapsed < 400.0, "governor: 30 loops at 300 Hz took %.1f ms", ms_elapsed);
        fprintf(out, "  governor: 30 loops at 300 Hz took %.1f ms (expected ~100)\n", ms_elapsed);
    }

    
    {
        unGPULauncherSettings st;
        char err[200];
        char *nan_args[]   = { "ungpu", "--fps", "nan" };
        char *inf_args[]   = { "ungpu", "--fps", "inf" };
        char *tiny_args[]  = { "ungpu", "--fps", "1e-10" };
        char *denorm_args[] = { "ungpu", "--fps", "5e-324" };
        char *miss_args[]  = { "ungpu", "--game", "--demo" };
        char *nothing[]    = { "ungpu", "--fps" };
        char *unknown[]    = { "ungpu", "--bogus" };
        char *good[]       = { "ungpu", "--fps", "60", "--frames", "10", "--demo", "--quiet" };
        char longpath[700];
        memset(longpath, 'a', sizeof longpath - 1);
        longpath[sizeof longpath - 1] = '\0';
        char *long_args[]  = { "ungpu", "--game", longpath };
        CHECK(&h, ui_parse_args(&st, 3, nan_args, err, sizeof err) == UNGPU_ERR_INVALID_ARG, "--fps nan is rejected");
        CHECK(&h, ui_parse_args(&st, 3, inf_args, err, sizeof err) == UNGPU_ERR_INVALID_ARG, "--fps inf is rejected");
        CHECK(&h, ui_parse_args(&st, 3, tiny_args, err, sizeof err) == UNGPU_ERR_INVALID_ARG,
              "--fps below the minimum is rejected");
        CHECK(&h, ui_parse_args(&st, 3, denorm_args, err, sizeof err) == UNGPU_ERR_INVALID_ARG,
              "--fps denormal is rejected");
        CHECK(&h, ui_parse_args(&st, 3, miss_args, err, sizeof err) == UNGPU_ERR_INVALID_ARG && !st.demo,
              "an option is not accepted as another option's value");
        CHECK(&h, ui_parse_args(&st, 2, nothing, err, sizeof err) == UNGPU_ERR_INVALID_ARG, "a missing value is reported");
        CHECK(&h, ui_parse_args(&st, 2, unknown, err, sizeof err) == UNGPU_ERR_INVALID_ARG, "unknown options are reported");
        CHECK(&h, ui_parse_args(&st, 3, long_args, err, sizeof err) == UNGPU_ERR_INVALID_ARG && !st.game_selected,
              "a game path that does not fit is rejected, not truncated");
        CHECK(&h, ui_parse_args(NULL, 1, good, err, sizeof err) == UNGPU_ERR_INVALID_ARG, "NULL settings are rejected");
        CHECK(&h, ui_parse_args(&st, 7, good, err, sizeof err) == UNGPU_OK && st.demo && st.quiet &&
                  st.demo_frames == 10 && st.config.target_loops_per_second == 60.0, "a valid command line parses");
    }
    h_fold(&h, failures, checks);
}

static void test_capture(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[capture] corrupt/forwarded datasets are never trusted; input is validated, not truncated\n");
    H h;
    memset(&h, 0, sizeof h);
    h.out = out;
    unGPUCapture cap;
    unGPURawDataset ds;
    bool ready;
    unGPURawOp op;

    
    ungpu_capture_init(&cap);
    ungpu_dataset_init(&ds);
    memset(&op, 0, sizeof op);
    op.kind = UNGPU_OP_OPAQUE; op.blob = NULL; op.blob_size = 16;
    CHECK(&h, ungpu_capture_feed(&cap, &op, &ds, &ready) != UNGPU_OK && !ready,
          "blob_size > 0 with a NULL blob must be rejected");
    memset(&op, 0, sizeof op);
    op.kind = UNGPU_OP_PRESENT; op.reads[0] = (unGPUResourceId){ 1, 1 }; op.read_count = 1;
    CHECK(&h, ungpu_capture_feed(&cap, &op, &ds, &ready) == UNGPU_ERR_UNSUPPORTED && ready,
          "with no pass-through sink the boundary is still found and the sink error reported");
    CHECK(&h, !ds.complete && ds.forwarded && ds.corrupt && ds.op_count == 0 && ds.ops == NULL,
          "a dataset that lost an operation is emitted forwarded/corrupt, never complete");
    ungpu_dataset_release(&ds);

    
    ungpu_dataset_init(&ds);
    CHECK(&h, ungpu_capture_feed(&cap, &op, &ds, &ready) == UNGPU_OK && ready && ds.complete &&
              !ds.forwarded && !ds.corrupt,
          "the dataset after a forwarded one starts clean");
    
    unGPURawDataset again = ds;
    CHECK(&h, ungpu_capture_feed(&cap, &op, &again, &ready) == UNGPU_ERR_INVALID_ARG,
          "an output dataset that still owns operations must be refused");
    ungpu_dataset_release(&ds);

    
    ungpu_dataset_init(&ds);
    memset(&op, 0, sizeof op);
    op.kind = UNGPU_OP_DRAW; op.writes[0] = (unGPUResourceId){ UNGPU_SCRATCH_ID_BASE + 5, 1 }; op.write_count = 1;
    CHECK(&h, ungpu_dataset_append(&ds, &op) == UNGPU_ERR_INVALID_ARG, "ids in the scratch range must be rejected");
    memset(&op, 0, sizeof op);
    op.kind = UNGPU_OP_DRAW; op.write_count = 9;
    CHECK(&h, ungpu_dataset_append(&ds, &op) == UNGPU_ERR_INVALID_ARG, "reference lists are never truncated");
    ungpu_dataset_release(&ds);
    ungpu_capture_shutdown(&cap);

    
    unGPUConfig cfg = test_config();
    unGPUCycleInfo ci;
    bool match;
    SimScene s;
    ungpu_sim_scene_defaults(&s);
    H rh;
    if (h_open(&rh, out, 0, &cfg)) {
        h_frame(&rh, &s, &ci, &match);
        unGPURawDataset c;
        if (ungpu_sim_build_dataset(&s, &c) == UNGPU_OK) {
            c.corrupt = true;
            if (ungpu_sim_enqueue(rh.be, &c) != UNGPU_OK) ungpu_dataset_release(&c);
        }
        memset(&ci, 0, sizeof ci);
        const unGPUStatus st = ungpu_runtime_step(&rh.rt, &ci);
        CHECK(&rh, st == UNGPU_ERR_VALIDATION && rh.rt.metrics.corrupt_datasets == 1 && !rh.rt.have_baseline,
              "corrupt dataset: refused, counted, baseline voided (got %s)", ungpu_status_str(st));
        if (h_frame(&rh, &s, &ci, &match)) CHECK(&rh, ci.was_baseline && match, "recovers with a fresh baseline");
        fprintf(out, "  corrupt dataset refused and counted; next dataset is a clean baseline\n");
        h_fold(&rh, &h.failures, &h.checks);
        h_close(&rh);
        h_fold(&rh, &h.failures, &h.checks);
    } else {
        h.failures += rh.failures;
    }
    h_fold(&h, failures, checks);
}

static void test_contracts(FILE *out, int *failures, int *checks)
{
    fprintf(out, "[contract] Step 2: finalised dataset, submission, backend, Z and GC rules\n");
    H h;
    memset(&h, 0, sizeof h);
    h.out = out;

    
    {
        unGPUCapture cap;
        unGPURawDataset ds;
        unGPURawOp op;
        bool ready = false;
        uint64_t first_ts = 0, first_seq = 0;
        ungpu_capture_init(&cap);

        ungpu_dataset_init(&ds);
        memset(&op, 0, sizeof op);
        op.kind = UNGPU_OP_DRAW;
        op.writes[0] = (unGPUResourceId){ SIM_TARGET_ID, 1 }; op.write_count = 1;
        CHECK(&h, ungpu_capture_feed(&cap, &op, &ds, &ready) == UNGPU_OK && !ready &&
                  ds.op_count == 0 && !ds.complete,
              "operations accumulate in the capture; PRESENT alone closes and emits the dataset");
        memset(&op, 0, sizeof op);
        op.kind = UNGPU_OP_PRESENT;
        op.reads[0] = (unGPUResourceId){ SIM_TARGET_ID, 1 }; op.read_count = 1;
        CHECK(&h, ungpu_capture_feed(&cap, &op, &ds, &ready) == UNGPU_OK && ready &&
                  ds.complete && ds.op_count == 2 &&
                  ds.ops[0].kind == UNGPU_OP_DRAW && ds.ops[1].kind == UNGPU_OP_PRESENT,
              "PRESENT closes the dataset without reordering its operations");
        CHECK(&h, ds.sequence == 1 && ds.timestamp_ns > 0,
              "the closing PRESENT stamps a monotonic-ns sequence and timestamp");
        first_ts = ds.timestamp_ns; first_seq = ds.sequence;
        CHECK(&h, ungpu_dataset_append(&ds, &op) == UNGPU_ERR_STATE,
              "a dataset closed at PRESENT cannot be appended to");
        ungpu_dataset_release(&ds);

        ungpu_dataset_init(&ds); ready = false;
        CHECK(&h, ungpu_capture_feed(&cap, &op, &ds, &ready) == UNGPU_OK && ready &&
                  ds.sequence == first_seq + 1 && ds.timestamp_ns >= first_ts,
              "sequence numbers stay monotonic within a capture session");
        ungpu_dataset_release(&ds);
        ungpu_capture_shutdown(&cap);
    }

    
    {
        uint8_t src[3] = { 1, 2, 3 };
        unGPURawOp op;
        unGPURawDataset ds;
        ungpu_dataset_init(&ds);
        memset(&op, 0, sizeof op);
        op.kind = UNGPU_OP_OPAQUE; op.blob = src; op.blob_size = sizeof src;
        CHECK(&h, ungpu_dataset_append(&ds, &op) == UNGPU_OK && ds.ops[0].blob != NULL &&
                  ds.ops[0].blob != src,
              "append deep-copies original bytes instead of retaining caller memory");
        src[0] = 0xEE;
        CHECK(&h, ds.ops[0].blob[0] == 1 && ds.ops[0].blob_size == sizeof src,
              "the dataset owns its copy; later caller writes cannot alias it");
        CHECK(&h, ds.ops[0].payload_hash != 0, "unhashed original bytes are hashed once on append");
        ungpu_dataset_release(&ds);
        CHECK(&h, ds.ops == NULL && ds.op_count == 0 && ds.op_capacity == 0,
              "release frees the operation array and returns the dataset to empty");
    }

    
    {
        unGPUConfig cfg = test_config();
        H oh;
        SimScene s;
        unGPUCycleInfo ci;
        bool match;
        ungpu_sim_scene_defaults(&s);
        s.inject_opaque = true;
        if (h_open(&oh, out, 0, &cfg)) {
            if (h_frame(&oh, &s, &ci, &match))
                CHECK(&oh, ci.was_baseline && match, "baseline containing opaque data");
            if (h_frame(&oh, &s, &ci, &match)) {
                CHECK(&oh, ci.decision == UNGPU_STREAM_FALLBACK_ORDINARY,
                      "opaque data disables the optimised path (decision was %s)",
                      ungpu_stream_action_str(ci.decision));
                CHECK(&oh, ci.submitted_mode == UNGPU_Z_ORDINARY && ci.ops_submitted == ci.ops_total,
                      "the ordinary path forwards the complete dataset unchanged");
                CHECK(&oh, match, "opaque data still renders correctly");
            }
            h_fold(&oh, failures, checks);
            h_close(&oh);
            h_fold(&oh, failures, checks);
        } else h.failures++;
    }

    
    {
        unGPUCapture cap;
        unGPURawDataset ds;
        unGPURawOp op;
        bool ready = false;
        ungpu_capture_init(&cap);
        ungpu_dataset_init(&ds);
        memset(&op, 0, sizeof op);
        op.kind = UNGPU_OP_DRAW; op.write_count = UNGPU_MAX_OP_RES + 1;   
        CHECK(&h, ungpu_capture_feed(&cap, &op, &ds, &ready) != UNGPU_OK && !ready,
              "an operation that cannot be preserved is reported, not truncated");
        memset(&op, 0, sizeof op);
        op.kind = UNGPU_OP_PRESENT;
        CHECK(&h, ungpu_capture_feed(&cap, &op, &ds, &ready) != UNGPU_OK && ready &&
                  !ds.complete && ds.forwarded && ds.corrupt,
              "the boundary is still found and the dataset is marked already-forwarded/corrupt");
        ungpu_capture_shutdown(&cap);
        ungpu_dataset_release(&ds);

        unGPUConfig cfg = test_config();
        SimScene s;
        unGPUCycleInfo ci;
        bool match;
        ungpu_sim_scene_defaults(&s);
        H ch;
        if (h_open(&ch, out, 0, &cfg)) {
            h_frame(&ch, &s, &ci, &match);
            unGPUSimStats before, after;
            ungpu_sim_stats(ch.be, &before);
            unGPURawDataset c;
            if (ungpu_sim_build_dataset(&s, &c) == UNGPU_OK) {
                c.corrupt = true;                                  
                if (ungpu_sim_enqueue(ch.be, &c) != UNGPU_OK) ungpu_dataset_release(&c);
            }
            memset(&ci, 0, sizeof ci);
            const unGPUStatus st = ungpu_runtime_step(&ch.rt, &ci);
            ungpu_sim_stats(ch.be, &after);
            CHECK(&ch, st == UNGPU_ERR_VALIDATION && !ch.rt.have_baseline,
                  "a corrupt/already-forwarded dataset is refused and X is voided");
            CHECK(&ch, before.submits_ordinary == after.submits_ordinary &&
                      before.submits_update == after.submits_update,
                  "UNGPU never re-submits a dataset the interposer already forwarded");
            if (h_frame(&ch, &s, &ci, &match))
                CHECK(&ch, ci.was_baseline && match, "the next complete dataset becomes a fresh baseline");
            h_fold(&ch, failures, checks);
            h_close(&ch);
            h_fold(&ch, failures, checks);
        } else h.failures++;
    }

    
    {
        unGPUConfig cfg = test_config();
        SimScene s;
        unGPUCycleInfo ci;
        bool match;
        ungpu_sim_scene_defaults(&s);
        H rh;
        if (h_open(&rh, out, 0, &cfg)) {
            unGPUSimStats s0, s1, s2;
            if (h_frame(&rh, &s, &ci, &match))
                CHECK(&rh, ci.was_baseline && ci.submitted_mode == UNGPU_Z_ORDINARY,
                      "initial X goes through the ordinary path and is retained");
            ungpu_sim_stats(rh.be, &s0);

            s.objects[0].x += 4;                              
            if (h_frame(&rh, &s, &ci, &match)) {
                ungpu_sim_stats(rh.be, &s1);
                CHECK(&rh, ci.decision == UNGPU_STREAM_MICRO_PIXEL &&
                          ci.submitted_mode == UNGPU_Z_INCREMENTAL && match,
                      "a micro-pixel decision submits Z, and the image matches Y");
                CHECK(&rh, s1.submits_update == s0.submits_update + 1 &&
                          s1.submits_ordinary == s0.submits_ordinary,
                      "the incremental cycle uses exactly one route: Z, not full Y");
                CHECK(&rh, ci.ops_submitted < ci.ops_total,
                      "the full Y dataset was not submitted before the Z decision");
            }

            s.shadow_pass = true;                             
            if (h_frame(&rh, &s, &ci, &match)) {
                ungpu_sim_stats(rh.be, &s2);
                CHECK(&rh, ci.submitted_mode == UNGPU_Z_ORDINARY &&
                          ci.ops_submitted == ci.ops_total && match,
                      "a fallback cycle forwards the original Y dataset unchanged");
                CHECK(&rh, s2.submits_ordinary == s1.submits_ordinary + 1 &&
                          s2.submits_update == s1.submits_update,
                      "the fallback cycle also uses exactly one route: ordinary Y");
            }

            s.objects[1].x += 3;
            if (h_frame(&rh, &s, &ci, &match))
                CHECK(&rh, ci.submitted_mode == UNGPU_Z_INCREMENTAL && match && rh.rt.have_baseline &&
                          !ci.baseline_lost,
                      "retained X survives a consecutive incremental submission");
            s.objects[1].x += 1;
            if (h_frame(&rh, &s, &ci, &match))
                CHECK(&rh, ci.submitted_mode == UNGPU_Z_INCREMENTAL && match && rh.rt.have_baseline &&
                          !ci.baseline_lost,
                      "retained X survives a second consecutive incremental submission");
            h_fold(&rh, failures, checks);
            h_close(&rh);
            h_fold(&rh, failures, checks);
        } else h.failures++;
    }

    
    {
        unGPUConfig cfg = test_config();
        SimScene s;
        unGPUCycleInfo ci;
        bool match;
        ungpu_sim_scene_defaults(&s);
        H fh;
        if (h_open(&fh, out, 2, &cfg)) {
            uint64_t prev_completed = fh.be->completed_fence(fh.be->ctx);
            for (int i = 0; i < 3; i++) {
                h_frame(&fh, &s, &ci, &match);
                const uint64_t now = fh.be->completed_fence(fh.be->ctx);
                CHECK(&fh, now >= prev_completed, "completed_fence never moves backwards");
                prev_completed = now;
            }
            unGPUSimStats fs;
            ungpu_sim_stats(fh.be, &fs);
            CHECK(&fh, fs.max_fence > 0 && fh.rt.last_fence == fs.max_fence,
                  "successful submissions return strictly advancing fences");
            CHECK(&fh, fs.completed_fence <= fs.max_fence,
                  "completed_fence reports only work that has actually finished");

            s.transient_id = 10;
            h_frame(&fh, &s, &ci, &match);                     
            CHECK(&fh, match && ungpu_sim_destroyed_count(fh.be) == 0,
                  "a released resource is not destroyed while its submission is in flight");
            s.transient_id = 0;
            h_frame(&fh, &s, &ci, &match);
            h_frame(&fh, &s, &ci, &match);
            h_frame(&fh, &s, &ci, &match);
            CHECK(&fh, ungpu_sim_destroyed_count(fh.be) == 1,
                  "destruction happens only after release and fence completion");

            fh.be->wait_idle(fh.be->ctx);
            ungpu_sim_stats(fh.be, &fs);
            CHECK(&fh, fs.completed_fence == fs.max_fence,
                  "wait_idle completes every accepted submission");
            h_fold(&fh, failures, checks);
            h_close(&fh);
            h_fold(&fh, failures, checks);
        } else h.failures++;
    }

    
    {
        unGPUConfig cfg = test_config();
        SimScene s;
        unGPUCycleInfo ci;
        bool match;
        ungpu_sim_scene_defaults(&s);
        H bh;
        if (h_open(&bh, out, 0, &cfg)) {
            h_frame(&bh, &s, &ci, &match);
            s.objects[0].x += 4;
            ungpu_sim_inject_submit_fault(bh.be, (SimSubmitFault){ 0, 1, UNGPU_ERR_NO_MEMORY });
            memset(&ci, 0, sizeof ci);
            if (h_frame(&bh, &s, &ci, &match)) {
                CHECK(&bh, ci.fell_back_after_failure && ci.submitted_mode == UNGPU_Z_ORDINARY && match,
                      "a clean rejection leaves X valid and retries the ordinary path");
                CHECK(&bh, bh.rt.have_baseline, "a clean rejection never voids the baseline");
            }
            s.objects[0].x += 1;
            ungpu_sim_inject_submit_fault(bh.be, (SimSubmitFault){ 0, 1, UNGPU_ERR_BACKEND });
            {
                unGPURawDataset ds;
                if (ungpu_sim_build_dataset(&s, &ds) == UNGPU_OK &&
                    ungpu_sim_enqueue(bh.be, &ds) != UNGPU_OK)
                    ungpu_dataset_release(&ds);
            }
            memset(&ci, 0, sizeof ci);
            const unGPUStatus st = ungpu_runtime_step(&bh.rt, &ci);
            CHECK(&bh, st == UNGPU_ERR_BACKEND && !bh.rt.have_baseline && ci.baseline_lost,
                  "an unknown-effect failure voids X and is not retried");
            if (h_frame(&bh, &s, &ci, &match))
                CHECK(&bh, ci.was_baseline && match, "recovery starts from a fresh baseline");
            h_fold(&bh, failures, checks);
            h_close(&bh);
            h_fold(&bh, failures, checks);
        } else h.failures++;
    }

    
    {
        unGPUBackend *be = ungpu_sim_backend_create(0);
        SimScene s;
        ungpu_sim_scene_defaults(&s);
        unGPURawDataset ds;
        unGPUZPlan p;
        unGPURebuildResult rr;
        unGPUSimStats b0, b1;
        if (!be || ungpu_sim_build_dataset(&s, &ds) != UNGPU_OK) {
            CHECK(&h, false, "could not assemble the invalid-plan fixture");
        } else {
            memset(&p, 0, sizeof p);
            p.mode = UNGPU_Z_NO_IMPACT;
            unGPUReplayOp missing_present[] = { { 0, false } };   
            p.replay = missing_present;
            p.replay_count = 1;
            ungpu_sim_stats(be, &b0);
            const unGPUStatus st = dataset_rebuilder_execute(&p, &ds, be, NULL, &rr);
            ungpu_sim_stats(be, &b1);
            CHECK(&h, st == UNGPU_ERR_VALIDATION,
                  "a Z plan that drops a mandatory operation is refused");
            CHECK(&h, b0.submits_ordinary == b1.submits_ordinary &&
                      b0.submits_update == b1.submits_update,
                  "an invalid Z is rejected before the backend is called");
            ungpu_dataset_release(&ds);
        }
        if (be) ungpu_backend_destroy(be);
    }

    h_fold(&h, failures, checks);
}

int ungpu_selftest(FILE *out)
{
    int failures = 0, checks = 0;
    fprintf(out, "%s %s (%s) self-test (simulated backend; GPU time is a cost model)\n\n",
            UNGPU_CODE_NAME, UNGPU_VERSION, UNGPU_STEP_LABEL);
    test_pipeline(out, &failures, &checks);
    test_camera_model(out, &failures, &checks);
    test_dependency_integrity(out, &failures, &checks);
    test_lifetime(out, &failures, &checks);
    test_backend_failures(out, &failures, &checks);
    test_capture(out, &failures, &checks);
    test_dataset_contract(out, &failures, &checks);
    test_submission_route(out, &failures, &checks);
    test_fence_contract(out, &failures, &checks);
    test_runtime_intake(out, &failures, &checks);
    test_defaults_and_version(out, &failures, &checks);
    test_rebuilder_validation(out, &failures, &checks);
    test_memory_manager(out, &failures, &checks);
    test_session(out, &failures, &checks);
    test_contracts(out, &failures, &checks);
    test_units(out, &failures, &checks);
    fprintf(out, "\n%d checks, %d failed\n", checks, failures);
    return failures;
}

