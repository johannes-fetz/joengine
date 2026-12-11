/*
** Jo Sega Saturn Engine - regression test ROM: the test modules
*/

#ifndef __TESTS_H__
# define __TESTS_H__

/** @brief Pure logic: math, strings, lists, memory (t_logic.c) */
void    t_logic(void);

/** @brief State of the engine and of the hardware after the API calls (t_state.c) */
void    t_state(void);

/** @brief The VDP2 applied with the image of its frame: a step of a few frames (t_state.c) */
void    t_vdp2_frames_setup(void);
void    t_vdp2_frames_draw(void);
void    t_vdp2_frames_measure(void);
void    t_vdp2_frames_cleanup(void);

/** @brief More math and lists, the vertex animations of the models (t_more.c) */
void    t_more(void);

/** @brief A tile map (.JTM) of 16 colors in memory: 40 x 28 tiles of 8 x 8 pixels, 4 tiles in 4 palettes, the first row
 *  empty (t_more.c)
 *  @param data The file
 *  @return Its size
 */
unsigned int    t_map_16_colors(unsigned char ** const data);

/** @brief The bugs found by the review of the engine (t_bugs.c) */
void    t_bugs(void);

/** @brief Random sequences of allocations, lists and sprites (t_stress.c) */
void    t_stress(void);

/** @brief Leaks: cycles of create, use and free of each resource (t_leaks.c) */
void    t_leaks(void);

/** @brief The steps of the leak checks (t_leaks.c: after the unit checks, before their report) */
extern const jt_step    t_leak_steps[];

/** @brief Count of t_leak_steps */
extern const int        t_leak_step_count;

/** @brief Fuzz of the parsers of files (JOM, TGA, WAV, MAP, JOL) and random sequences of the APIs (t_fuzz.c) */
void    t_fuzz(void);

/** @brief The steps of the scenes and of the measures (scenes.c) */
extern const jt_step    t_scene_steps[];

/** @brief Count of t_scene_steps */
extern const int        t_scene_step_count;

/** @brief Initialize the resources of the scenes (scenes.c) */
void    t_scenes_init(void);

/** @brief The views of the anti-glitch checks of the 3D (t_glitch.c): the quick ones (before the report of the checks)
 *  or the others (after the scenes), each one a JT_STEP_SCENE
 *  @return The count of steps written */
int     t_glitch_steps(const bool quick, jt_step * const steps, const int max);

#endif /* !__TESTS_H__ */
