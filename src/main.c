













#define UNGPU_LIB_DECLARATIONS_ONLY
#define UNGPU_UI_DECLARATIONS_ONLY
#include "lib.c"
#include "ui.c"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>



unGPUBackend *ungpu_sim_backend_create(uint32_t fence_latency);
unGPUStatus   ungpu_sim_demo_scenario(unGPUBackend *be, size_t frames);

static volatile sig_atomic_t g_stop = 0;

int ungpu_gui_main(int argc, char **argv);

static void on_signal(int sig)
{
    (void)sig;
    g_stop = 1;
}

typedef struct { const unGPURuntime *rt; bool quiet; } CycleUi;

static void on_cycle(const unGPUCycleInfo *info, void *user)
{
    const CycleUi *ui = (const CycleUi *)user;
    if (!ui->quiet) ui_show_cycle(stdout, ui->rt->cycle, info);
}


static unGPUBackend *create_backend(const unGPULauncherSettings *s, FILE *err)
{
    if (s->demo) {
        unGPUBackend *be = ungpu_sim_backend_create(2);        
        if (!be) { ui_show_error(err, "simulated backend", UNGPU_ERR_NO_MEMORY); return NULL; }
        unGPUStatus st = ungpu_sim_demo_scenario(be, s->demo_frames);
        if (st != UNGPU_OK) {
            ui_show_error(err, "demo scenario", st);
            ungpu_backend_destroy(be);
            return NULL;
        }
        return be;
    }
    fprintf(err,
            "error: cannot connect '%s': no native graphics backend is compiled into this build.\n"
            "       Implement the unGPUBackend interface for the target API (see lib.h, section\n"
            "       'Graphics API Execution Bridge') and register it in create_backend(),\n"
            "       or use --demo to run the simulated backend.\n", s->game_path);
    return NULL;
}

int main(int argc, char **argv)
{
    unGPULauncherSettings s;
    char err[200] = "";

    for (int i = 1; i < argc; i++) {
        if (argv[i] && !strcmp(argv[i], "--gui")) {
            for (int j = i; j < argc - 1; j++) argv[j] = argv[j + 1];
            return ungpu_gui_main(argc - 1, argv);
        }
        if (argv[i] && !strcmp(argv[i], "--version")) {
            printf("%s %s (%s)\n", UNGPU_CODE_NAME, UNGPU_VERSION, UNGPU_STEP_LABEL);
            return 0;
        }
    }

    if (ui_parse_args(&s, argc, argv, err, sizeof err) != UNGPU_OK) {
        fprintf(stderr, "error: %s\n", err);
        ui_print_usage(stderr, argc > 0 ? argv[0] : "ungpu");
        return 2;
    }
    if (s.help || (!s.demo && !s.selftest && !s.game_selected)) {
        ui_print_banner(stdout);
        ui_print_usage(s.help ? stdout : stderr, argc > 0 ? argv[0] : "ungpu");
        return s.help ? 0 : 2;
    }
    if (s.selftest) return ungpu_selftest(stdout) == 0 ? 0 : 1;

    if (!s.quiet) ui_print_banner(stdout);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    unGPUBackend *backend = create_backend(&s, stderr);
    if (!backend) return 3;

    int rc = 0;
    unGPURuntime rt;
    unGPUStatus st = ungpu_runtime_init(&rt, &s.config, backend);
    if (st != UNGPU_OK) {
        ui_show_error(stderr, "runtime init", st);
        ungpu_backend_destroy(backend);
        return 4;
    }

    st = ungpu_runtime_start(&rt);
    if (st != UNGPU_OK) {
        ui_show_error(stderr, "runtime start", st);
        rc = 4;
    } else {
        unGPURuntimeStatus status;
        ungpu_runtime_status(&rt, &status);
        if (!s.quiet) ui_show_status(stdout, &status);

        CycleUi ui = { &rt, s.quiet };
        st = ungpu_runtime_run(&rt, &g_stop, s.demo , on_cycle, &ui);
        if (st != UNGPU_OK) { ui_show_error(stderr, "runtime", st); rc = 5; }

        ungpu_runtime_status(&rt, &status);
        if (!s.quiet) ui_show_status(stdout, &status);
    }

    if (!s.quiet) printf("\n");
    ungpu_runtime_stop(&rt);                       
    ungpu_metrics_report(&rt.metrics, &rt.gov, stdout);
    if (s.demo) printf("  (backend: simulated; its GPU time is a cost model, not hardware measurement)\n");

    ungpu_backend_destroy(backend);
    return rc;
}
