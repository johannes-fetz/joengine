/*
** Jo Sega Saturn Engine - regression test ROM
**
** Run by tests/run_tests.py (see tests/README.md): the checks of the engine (stage 0), the measures (stage 1), then the
** scenes compared with the golden images
*/

#include "jt.h"
#include "tests.h"
#ifdef T_SELECT_STEPS
/* (written by the harness: run_tests.py --step) */
# include "t_steps.h"
#endif

/* (in the low work RAM, see JT_LOW_RAM_STEPS) */
static jt_step * const  steps = JT_LOW_RAM_STEPS;

static void             unit_tests(void)
{
    // (t_state() first: its values are the state of the engine after jo_core_init(), not after the other checks)
    t_logic();
    t_state();
    t_more();
    t_bugs();
    t_stress();
}

static void             memory_metrics(void)
{
    jt_metric("ram.heap_percent", JT_MEMORY_USAGE());
    jt_metric("ram.heap_fragments", JT_MEMORY_FRAGMENTS());
    jt_metric("ram.sprite_percent", jo_sprite_usage_percent());
    jt_metric("ram.sprite_count", jo_sprite_count());
}

#ifdef T_SELECT_STEPS
static bool             is_part_of(const char * const part, const char *name)
{
    int                 i;

    for (; *name != '\0'; ++name)
    {
        for (i = 0; part[i] != '\0' && part[i] == name[i]; ++i)
            ;
        if (part[i] == '\0')
            return (true);
    }
    return (false);
}

static bool             is_selected(const jt_step * const step)
{
    static const char * const selected[] = {T_SELECTED_STEPS};
    int                 i;

    // (the reports are the end of each stage for the harness)
    if (step->kind == JT_STEP_REPORT)
        return (true);
    for (i = 0; i < JT_COUNT(selected); ++i)
        if (is_part_of(selected[i], step->name))
            return (true);
    return (false);
}

static int              select_steps(const int count)
{
    int                 kept;
    int                 i;

    for (kept = 0, i = 0; i < count; ++i)
        if (is_selected(&steps[i]))
            steps[kept++] = steps[i];
    return (kept);
}
#endif

void                    jo_main(void)
{
    int                 count;
    int                 i;

    jo_core_init(JO_COLOR_Black);
    t_scenes_init();
    count = 0;
    steps[count++] = (jt_step){JT_STEP_RUN, "unit", unit_tests, JO_NULL, JO_NULL, JO_NULL, 0};
    for (i = 0; i < t_leak_step_count; ++i)
        steps[count++] = t_leak_steps[i];
    steps[count++] = (jt_step){JT_STEP_BENCH, "vdp2_frames", t_vdp2_frames_setup, t_vdp2_frames_draw, t_vdp2_frames_measure,
                               t_vdp2_frames_cleanup, 64};
    // (the memory measured before the fuzz: it leaves the heap in other blocks)
    steps[count++] = (jt_step){JT_STEP_RUN, "memory", memory_metrics, JO_NULL, JO_NULL, JO_NULL, 0};
    // (after the leak checks: the fuzz uses the files of cd/FUZZ, made by rom/gen_fuzz.py)
    steps[count++] = (jt_step){JT_STEP_RUN, "fuzz", t_fuzz, JO_NULL, JO_NULL, JO_NULL, 0};
    // (the quick anti-glitch views: before the report, the quick run stops after it)
    count += t_glitch_steps(true, steps + count, JT_LOW_RAM_STEP_COUNT - count - 1);
    steps[count++] = (jt_step){JT_STEP_REPORT, "unit", JO_NULL, JO_NULL, JO_NULL, JO_NULL, 0};
    for (i = 0; i < t_scene_step_count && count < JT_LOW_RAM_STEP_COUNT; ++i)
        steps[count++] = t_scene_steps[i];
    // The other anti-glitch views, then their report (stage 2: the errors of the engine during the views)
    i = t_glitch_steps(false, steps + count, JT_LOW_RAM_STEP_COUNT - count - 1);
    if (i > 0)
    {
        count += i;
        steps[count++] = (jt_step){JT_STEP_REPORT, "glitch", JO_NULL, JO_NULL, JO_NULL, JO_NULL, 0};
    }
#ifdef T_SELECT_STEPS
    count = select_steps(count);
#endif
    jt_run(steps, count);
}
