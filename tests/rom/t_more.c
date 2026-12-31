/*
** Jo Sega Saturn Engine - regression test ROM: more math and lists, the vertex animations of the models
*/

#include "jt.h"
#include "tests.h"

#define T_F(X)                  ((int)((X) * 1000.0f))

static void             t_math_more(void)
{
    jo_vectorf          a;
    jo_vectorf          b;
    jo_vectorf          r;
    jo_matrixf          m;
    jo_matrixf          inv;
    jo_matrixf          p;
    jo_matrixf          t;
    jo_vector_fixed     p0;
    jo_vector_fixed     p1;
    jo_vector_fixed     p2;
    jo_vector_fixed     p3;
    jo_vector_fixed     bz;
    int                 i;
    int                 bad;

    jt_group("math.misc");
    JT_EQ(jo_fixed_pow(JO_FIXED_2, JO_FIXED_3), jo_int2fixed(8));
    JT_EQ(jo_fixed_pow(JO_FIXED_3, 0), JO_FIXED_1);
    JT_EQ(jo_fixed_pow(JO_FIXED_1_DIV_2, JO_FIXED_2), JO_FIXED_1 / 4);
    JT_EQ(jo_highest_bit(0), 0);
    JT_EQ(jo_highest_bit(1), 0);
    JT_EQ(jo_highest_bit(2), 1);
    JT_EQ(jo_highest_bit(0x80000000u), 31);
    for (bad = 0, i = 0; i < 31; ++i)
        if (jo_highest_bit((1u << i) | ((1u << i) - 1)) != (unsigned int)i)
            ++bad;
    JT_EQ(bad, 0);
    JT_EQ(jo_turn_toward(0, 90, 10), 10);
    JT_EQ(jo_turn_toward(10, 350, 30), 350);
    JT_EQ(jo_turn_toward(350, 10, 5), 355);
    JT_EQ(jo_turn_toward(5, 300, 10), 355);
    JT_EQ(jo_turn_toward(100, 100, 10), 100);
    JT_NEAR(jo_fixed_rad2deg(jo_fixed_deg2rad(jo_int2fixed(45))), jo_int2fixed(45), 1024);
    JT_NEAR(jo_fixed_wrap_to_pi(jo_float2fixed(4.0f)), jo_float2fixed(4.0f - 6.2831853f), 64);
    JT_NEAR(jo_tan(45), JO_FIXED_1, 64);
    JT_NEAR(jo_tan(-45), -JO_FIXED_1, 64);
    JT_TRUE(jo_square_intersect(0, 0, 10, 10, 5, 5, 10, 10));
    JT_TRUE(!jo_square_intersect(0, 0, 10, 10, 20, 20, 10, 10));
    // Bezier: t = 0 -> p0, t = 1 -> p3
    p0.x = 0; p0.y = 0; p0.z = 0;
    p1.x = jo_int2fixed(10); p1.y = 0; p1.z = 0;
    p2.x = jo_int2fixed(10); p2.y = jo_int2fixed(10); p2.z = 0;
    p3.x = jo_int2fixed(20); p3.y = jo_int2fixed(10); p3.z = jo_int2fixed(5);
    jo_vector_fixed_compute_bezier_point(0, p0, p1, p2, p3, &bz);
    JT_NEAR(bz.x, 0, 16);
    JT_NEAR(bz.y, 0, 16);
    jo_vector_fixed_compute_bezier_point(JO_FIXED_1, p0, p1, p2, p3, &bz);
    JT_NEAR(bz.x, p3.x, 64);
    JT_NEAR(bz.y, p3.y, 64);
    JT_NEAR(bz.z, p3.z, 64);

    jt_group("math.vectorf");
    a.x = 3.0f; a.y = 4.0f; a.z = 0.0f;
    JT_NEAR(T_F(jo_vectorf_length(&a)), 5000, 5);
    jo_vectorf_normalize(&a, &r);
    JT_NEAR(T_F(r.x), 600, 5);
    JT_NEAR(T_F(r.y), 800, 5);
    b.x = 0.0f; b.y = 0.0f; b.z = 1.0f;
    JT_NEAR(T_F(jo_vectorf_dot(&a, &b)), 0, 1);
    // Parallel vectors: 0 (not negative), opposite: PI
    JT_NEAR(T_F(jo_vectorf_angle_between_radf(&a, &a)), 0, 1);
    r.x = -a.x; r.y = -a.y; r.z = -a.z;
    JT_NEAR(T_F(jo_vectorf_angle_between_radf(&a, &r)), 3142, 2);
    jo_vectorf_cross(&a, &b, &r);
    JT_NEAR(T_F(r.x), 4000, 5);
    JT_NEAR(T_F(r.y), -3000, 5);
    JT_NEAR(T_F(r.z), 0, 5);

    jt_group("math.matrixf");
    // inverse(M) * M = identity, M = T * R
    jo_matrixf_rotation_y_rad(0.7f, &m);
    b.x = 10.0f; b.y = -5.0f; b.z = 3.0f;
    jo_matrixf_translation(&b, &t);
    jo_matrixf_mul(&m, &t, &p);
    jo_matrixf_invert_affine(&p, &inv);
    jo_matrixf_mul(&p, &inv, &m);
    JT_NEAR(T_F(m.m00), 1000, 5);
    JT_NEAR(T_F(m.m11), 1000, 5);
    JT_NEAR(T_F(m.m22), 1000, 5);
    JT_NEAR(T_F(m.m33), 1000, 5);
    JT_NEAR(T_F(m.m01), 0, 5);
    JT_NEAR(T_F(m.m02), 0, 5);
    JT_NEAR(T_F(m.m30), 0, 5);
    JT_NEAR(T_F(m.m31), 0, 5);
    JT_NEAR(T_F(m.m32), 0, 5);
    // A point moved by M then by the inverse comes back
    a.x = 1.0f; a.y = 2.0f; a.z = 3.0f;
    jo_matrixf_mul_pos(&p, &a, &r);
    jo_matrixf_mul_pos(&inv, &r, &b);
    JT_NEAR(T_F(b.x), 1000, 5);
    JT_NEAR(T_F(b.y), 2000, 5);
    JT_NEAR(T_F(b.z), 3000, 5);
}

static int              t_count_30;

static bool             t_is_30(jo_node *node, void *extra)
{
    (void)extra;
    if ((int)node->data.ptr == 30)
        ++t_count_30;
    return ((int)node->data.ptr == 30);
}

static void             t_list_more(void)
{
    jo_list             list;
    int                 i;

    jt_group("list.more");
    jo_list_init(&list);
    for (i = 0; i < 6; ++i)
        jo_list_add_ptr(&list, (void *)(i * 10));
    jo_list_remove_first(&list);
    JT_EQ(list.count, 5);
    JT_EQ((int)jo_list_first(&list)->data.ptr, 10);
    jo_list_remove_last(&list);
    JT_EQ(list.count, 4);
    JT_EQ((int)jo_list_last(&list)->data.ptr, 40);
    JT_TRUE(jo_list_any(&list, t_is_30, JO_NULL));
    JT_EQ(t_count_30, 1);
    jo_list_add_ptr(&list, (void *)30);
    jo_list_add_ptr(&list, (void *)30);
    jo_list_remove_all_value(&list, (jo_list_data)(void *)30);
    JT_EQ(list.count, 3);
    JT_TRUE(!jo_list_any(&list, t_is_30, JO_NULL));
    // Removing at the edges: the first and the last links stay right
    jo_list_remove_at(&list, 0);
    jo_list_remove_at(&list, list.count - 1);
    JT_EQ(list.count, 1);
    JT_TRUE(list.first == list.last);
    JT_TRUE(list.first != JO_NULL && list.first->prev == JO_NULL && list.first->next == JO_NULL);
    jo_list_remove_at(&list, 0);
    JT_EQ(list.count, 0);
    JT_TRUE(list.first == JO_NULL && list.last == JO_NULL);
    jo_list_clear(&list);
}

/** @brief Light gun API without a gun (the test ROM runs with a pad on the port 1): no gun found, no position, safe on
 *  every port; a peripheral with the ID of a gun is typed JoLightGun but has no position until its sensor latches */
static void             t_gun_more(void)
{
    int                 x;
    int                 y;
    int                 port;
    unsigned int        sr;
    jo_peripheral       saved;
    bool                typed;
    bool                seen;

    jt_group("input.gun");
    JT_EQ(JO_GUN_TRIGGER, JO_KEY_A);
    JT_EQ(JO_GUN_START_BUTTON, JO_KEY_START);
    JT_TRUE(jo_get_input_type(0) != JoLightGun);
    for (port = 0; port < JO_INPUT_MAX_DEVICE; ++port)
    {
        x = 123;
        y = 456;
        seen = jo_get_input_gun_position(port, &x, &y);
        JT_TRUE(!seen);
        JT_EQ(x, -1);
        JT_EQ(y, -1);
        JT_TRUE(!jo_calibrate_input_gun(port, 160, 120));
    }
    // (no gun: the HV counters are not latched by the external signal)
    JT_EQ(JO_VDP2_EXTEN & JO_VDP2_EXTEN_EXLTEN, 0);
    // A gun ID on the port 1 for a moment (the VBLANK copies the peripherals: interrupts masked)
    sr = __jo_core_disable_interrupts();
    saved = jo_inputs[0];
    jo_inputs[0].id = JO_PERIPHERAL_ID_GUN;
    typed = jo_get_input_type(0) == JoLightGun;
    seen = jo_get_input_gun_position(0, &x, &y);
    jo_inputs[0] = saved;
    __jo_core_restore_interrupts(sr);
    JT_TRUE(typed);
    JT_TRUE(!seen);
    JT_EQ(x, -1);
}

/* The models of cd/ made by gen_models.py: a square of 4 points and its vertex animation "wave" of 2 frames, a skeleton of
   2 bones and its skin */
#define T_MORPH_FRAMES          (2)
#define T_MORPH_TICKS           (8)
#define T_MORPH_HALF            (T_MORPH_TICKS / 2)
/* The moves of the points of the frame 1 (x 2^shift: 16.16 fixed) */
#define T_MORPH_MOVE_X          (3)
#define T_MORPH_MOVE_Y          (-2)
/* SKIN.JOM: its skin (the points of the child near the joint, the nearest first), the time of the bent pose */
#define T_SKIN_POINTS           (4)
#define T_SKIN_FIRST            (4)
#define T_SKIN_FAR              (6)
#define T_SKIN_BENT             (JO_3D_ANIMATION_TICKS_PER_SECOND)

/** @brief A model of the CD loaded, its wrong chunks ignored (an error expected) */
static jo_3d_model      *t_model_file(const char * const name, const bool wrong)
{
    jo_3d_model         *model;

    jt_expect_errors(wrong);
    model = jo_3d_load_model(name);
    jt_expect_errors(false);
    return (model);
}

/** @brief The point 1 of the square (1, -1) x 2^shift drawn at a time of the vertex animation: moved by the fraction of
 *  the frame 1 */
static bool             t_morph_point(const jo_3d_model * const model, const int time, const int shift, const int num,
                                      const int den)
{
    const jo_pos3D_fixed *p;

    jo_3d_push_matrix();
    jo_3d_model_draw_morph(model, jo_3d_model_find_morph(model, "WAVE"), time);
    jo_3d_pop_matrix();
    p = &model->morph_draw[0]->points[1];
    // (x 2^shift then / den: exact, the fractions are halves)
    return (p->x == (den + T_MORPH_MOVE_X * num) * (1 << shift) / den &&
            p->y == (-den + T_MORPH_MOVE_Y * num) * (1 << shift) / den && p->z == 0);
}

/** @brief How far a point of the skin moved from the point of the model */
static int              t_skin_move(const jo_3d_model * const model, const int point)
{
    const jo_pos3D_fixed *a;
    const jo_pos3D_fixed *b;

    a = &model->mesh->data.points[point];
    b = &model->morph_draw[0]->points[point];
    return (JO_ABS(b->x - a->x) + JO_ABS(b->y - a->y) + JO_ABS(b->z - a->z));
}

/** @brief Vertex animations (morph targets, "MRPH"): the frames interpolated, both paths of the shift (>= 8: a
 *  multiplication, < 8: a multiplication then a shift by 8), the loop, the wrong chunks dropped. The skin of a skeleton
 *  ("SKIN"): the points near the joint follow the parent, the nearest the most, the others rigid */
static void             t_morph_more(void)
{
    static const char * const files[] = {"MRPH12.JOM", "MRPH2.JOM"};
    static const int    shifts[] = {12, 2};
    static const char * const wrong[] = {"MRPHB1.JOM", "MRPHB2.JOM", "MRPHB3.JOM"};
    /* Time, then the fraction of the move of the frame 1 (numerator, denominator) */
    static const int    times[][3] = {{0, 0, 1}, {T_MORPH_HALF, 1, 2}, {T_MORPH_TICKS, 1, 1},
                                      {T_MORPH_TICKS + T_MORPH_HALF, 1, 2}, {T_MORPH_FRAMES * T_MORPH_TICKS, 0, 1}};
    jo_3d_model         *model;
    jo_3d_pose          pose;
    unsigned int        k;
    unsigned int        t;

    jt_group("model.morph");
    for (k = 0; k < sizeof(shifts) / sizeof(shifts[0]); ++k)
    {
        model = t_model_file(files[k], false);
        JT_TRUE(model != JO_NULL && model->morph_count == 1);
        if (model == JO_NULL)
            continue;
        JT_EQ(jo_3d_model_find_morph(model, "walk"), -1);
        // (a loop: the last frame goes back to the first one)
        JT_EQ(jo_3d_model_morph_duration(model, 0), T_MORPH_FRAMES * T_MORPH_TICKS);
        for (t = 0; t < sizeof(times) / sizeof(times[0]); ++t)
            JT_TRUE(t_morph_point(model, times[t][0], shifts[k], times[t][1], times[t][2]));
        // (the model itself doesn't move: the points are interpolated in its buffer)
        JT_EQ(model->mesh->data.points[1].x, 1 << shifts[k]);
        jo_3d_free_model(model);
    }
    // The model is loaded without a wrong vertex animation
    for (k = 0; k < sizeof(wrong) / sizeof(wrong[0]); ++k)
    {
        model = t_model_file(wrong[k], true);
        JT_TRUE(model != JO_NULL && model->morph_count == 0);
        if (model != JO_NULL)
            jo_3d_free_model(model);
    }
    jt_group("model.skin");
    model = t_model_file("SKIN.JOM", false);
    JT_TRUE(model != JO_NULL && model->skin_count == T_SKIN_POINTS);
    if (model != JO_NULL)
    {
        jo_3d_model_get_pose(model, 0, T_SKIN_BENT, &pose);
        jo_3d_push_matrix();
        jo_3d_model_draw_pose(model, &pose, JO_NULL, JO_NULL);
        jo_3d_pop_matrix();
        JT_EQ(t_skin_move(model, 0), 0);
        JT_TRUE(t_skin_move(model, T_SKIN_FIRST) > t_skin_move(model, T_SKIN_FAR));
        JT_TRUE(t_skin_move(model, T_SKIN_FAR) > 0);
        jo_3d_free_model(model);
    }
    model = t_model_file("SKINB.JOM", true);
    JT_TRUE(model != JO_NULL && model->skin_count == 0);
    if (model != JO_NULL)
        jo_3d_free_model(model);
}

/** @brief A string written by jo_sprintf() is the one expected
 *  @return true if they are the same
 */
static bool             t_same_text(const char * const a, const char * const b)
{
    int                 i;

    for (i = 0; a[i] != '\0' && a[i] == b[i]; ++i)
        ;
    return (a[i] == b[i]);
}

/** @brief A map of 4 x 2 tiles of 8 x 8 pixels, 3 tiles, one layer with its attributes (see jo_tilemap_load_from_memory()) */
# define T_MAP_WIDTH            (4)
# define T_MAP_HEIGHT           (2)
# define T_MAP_LAYERS_AT        (48)
# define T_MAP_TILES_AT         (T_MAP_LAYERS_AT + 32)
# define T_MAP_ATTRIBUTES_AT    (T_MAP_TILES_AT + T_MAP_WIDTH * T_MAP_HEIGHT * 2)
# define T_MAP_SIZE             (T_MAP_ATTRIBUTES_AT + T_MAP_WIDTH * T_MAP_HEIGHT)

static void             t_put_u32(unsigned char * const p, const unsigned int v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

/** @brief The map of 16 colors (see t_map_16_colors()) */
# define T_MAP16_WIDTH          (40)
# define T_MAP16_HEIGHT         (28)
# define T_MAP16_TILES          (5)
# define T_MAP16_PALETTES       (4)
# define T_MAP16_COLORS         (T_MAP16_PALETTES * 16 - 1)
# define T_MAP16_COLORS_AT      (48)
# define T_MAP16_TILES_AT       ((T_MAP16_COLORS_AT + T_MAP16_COLORS * 2 + 3) & ~3)
# define T_MAP16_TILE_BYTES     (32)
# define T_MAP16_PALETTES_AT    (T_MAP16_TILES_AT + T_MAP16_TILES * T_MAP16_TILE_BYTES)
# define T_MAP16_LAYERS_AT      ((T_MAP16_PALETTES_AT + T_MAP16_TILES + 3) & ~3)
# define T_MAP16_LAYER_AT       (T_MAP16_LAYERS_AT + 32)
# define T_MAP16_SIZE           (T_MAP16_LAYER_AT + T_MAP16_WIDTH * T_MAP16_HEIGHT * 2)

/** @brief The color index of a pixel of the tiles of the map of 16 colors: 1 to 8 on the top half, 8 to 15 below */
static int              t_map16_pixel(const int x, const int y)
{
    return (1 + x + (y >= 4 ? 7 : 0));
}

unsigned int            t_map_16_colors(unsigned char ** const data)
{
    static unsigned char map[T_MAP16_SIZE] __attribute__((aligned(4)));
    jo_color            color;
    int                 p;
    int                 i;
    int                 x;
    int                 y;

    for (i = 0; i < T_MAP16_SIZE; ++i)
        map[i] = 0;
    t_put_u32(map, 0x4A544D31);
    map[4] = 8;
    map[5] = 1;
    map[7] = 2;
    map[9] = T_MAP16_WIDTH;
    map[11] = T_MAP16_HEIGHT;
    map[13] = T_MAP16_TILES;
    map[15] = T_MAP16_COLORS;
    t_put_u32(map + 16, T_MAP16_COLORS_AT);
    t_put_u32(map + 20, T_MAP16_TILES_AT);
    t_put_u32(map + 24, T_MAP16_LAYERS_AT);
    t_put_u32(map + 28, T_MAP16_SIZE);
    t_put_u32(map + 36, T_MAP16_PALETTES_AT);
    // (the palette 0 red, 1 green, 2 blue, 3 grey: from dark to light)
    for (p = 0; p < T_MAP16_PALETTES; ++p)
        for (i = 1; i < 16; ++i)
        {
            color = JO_COLOR_RGB(p == 0 || p == 3 ? i * 17 : 0, p == 1 || p == 3 ? i * 17 : 0, p == 2 || p == 3 ? i * 17 : 0);
            map[T_MAP16_COLORS_AT + (p * 16 + i - 1) * 2] = (unsigned char)(color >> 8);
            map[T_MAP16_COLORS_AT + (p * 16 + i - 1) * 2 + 1] = (unsigned char)color;
        }
    for (i = 1; i < T_MAP16_TILES; ++i)
    {
        for (y = 0; y < 8; ++y)
            for (x = 0; x < 8; x += 2)
                map[T_MAP16_TILES_AT + i * T_MAP16_TILE_BYTES + y * 4 + x / 2] = (unsigned char)((t_map16_pixel(x, y) << 4) | t_map16_pixel(x + 1, y));
        map[T_MAP16_PALETTES_AT + i] = (unsigned char)(i - 1);
    }
    map[T_MAP16_LAYERS_AT] = 'L';
    t_put_u32(map + T_MAP16_LAYERS_AT + 16, T_MAP16_LAYER_AT);
    for (y = 1; y < T_MAP16_HEIGHT; ++y)
        for (x = 0; x < T_MAP16_WIDTH; ++x)
            map[T_MAP16_LAYER_AT + (y * T_MAP16_WIDTH + x) * 2 + 1] = (unsigned char)(1 + (x / 2 + y / 2) % 4);
    *data = map;
    return (T_MAP16_SIZE);
}

/** @brief The tiles of 16 colors and the modes of the color RAM */
static void             t_colors(void)
{
    unsigned char       *data;
    unsigned int        size;
    jo_tilemap          map;
    jo_tilemap_layer    view;
    jo_scroll_screen    screens;
    jo_palette          p;
    jo_palette          more;
    jo_color            text_color;
    int                 created;

    jt_group("colors.tilemap_16");
    screens = jo_get_displayed_screens();
    size = t_map_16_colors(&data);
    JT_TRUE(jo_tilemap_load_from_memory(data, size, &map));
    if (map.data != JO_NULL)
    {
        JT_TRUE(map.tile_palettes != JO_NULL);
        JT_EQ(map.tile_palettes[3], 2);
        JT_TRUE(jo_tilemap_show_layer(&map, 0, JO_NBG3_SCREEN, false, &view));
        JT_EQ(view.cell_characters, 1);
        JT_EQ(view.tile_characters, 1);
        // (the tile 2 at (2, 1), its palette 1; the first row without tile)
        JT_EQ(view.vram_map[64 + 2], view.first_cell + 2 + (1 << 12));
        JT_EQ(view.vram_map[2], view.first_cell);
        JT_EQ(jo_tilemap_get_tile(&map, 0, 2 * 8, 8), 2);
        JT_TRUE(jo_get_displayed_screens() & JO_NBG3_SCREEN);
        jo_tilemap_hide_layer(&view);
        JT_EQ(jo_get_displayed_screens(), screens & ~JO_NBG3_SCREEN);
        jo_palette_free_from(map.palette.id);
        jo_tilemap_free(&map);
    }

    jt_group("colors.color_ram");
    JT_EQ(jo_vdp2_get_color_ram_mode(), JO_VDP2_COLOR_RAM_2048);
    text_color = jo_get_palette_register(1);
    jo_create_palette(&p);
    if (p.data == JO_NULL)
        return;
    p.data[0] = JO_COLOR_RGB(255, 128, 8);
    if (p.id >= JO_PALETTE_MAX / 2)
    {
        JT_TRUE(!jo_vdp2_set_color_ram_mode(JO_VDP2_COLOR_RAM_1024_24_BITS));
        JT_EQ(jo_vdp2_get_color_ram_mode(), JO_VDP2_COLOR_RAM_2048);
        jo_palette_free_from(p.id);
        return;
    }
    JT_TRUE(jo_vdp2_set_color_ram_mode(JO_VDP2_COLOR_RAM_1024_24_BITS));
    JT_EQ(jo_vdp2_get_color_ram_mode(), JO_VDP2_COLOR_RAM_1024_24_BITS);
    JT_TRUE(((volatile unsigned int *)JO_VDP2_CRAM)[p.id * 256 + 1] == (0x80000000 | JO_COLOR_24_BITS(255, 132, 8)));
    jo_palette_set_color_24_bits(&p, 2, 10, 20, 30);
    JT_TRUE(((volatile unsigned int *)JO_VDP2_CRAM)[p.id * 256 + 2] == JO_COLOR_24_BITS(10, 20, 30));
    JT_TRUE(!jo_vdp2_enable_blur(JO_NBG1_SCREEN));
    JT_TRUE(jo_vdp2_set_color_ram_mode(JO_VDP2_COLOR_RAM_2048));
    JT_EQ(p.data[0], JO_COLOR_RGB(255, 128, 8));
    JT_EQ(p.data[1], (3 << 10) | (2 << 5) | 1);
    JT_EQ(jo_get_palette_register(1), text_color);
    // (1024 colors: 4 palettes at most, the next one refused)
    JT_TRUE(jo_vdp2_set_color_ram_mode(JO_VDP2_COLOR_RAM_1024));
    jt_expect_errors(true);
    for (created = 0; created < JO_PALETTE_MAX; ++created)
    {
        jo_create_palette(&more);
        if (more.data == JO_NULL)
            break;
        JT_TRUE(more.id < JO_PALETTE_MAX / 2);
    }
    jt_expect_errors(false);
    JT_EQ(created, JO_PALETTE_MAX / 2 - 1 - p.id);
    JT_TRUE(jo_vdp2_set_color_ram_mode(JO_VDP2_COLOR_RAM_2048));
    if (jo_vdp2_enable_blur(JO_NBG1_SCREEN))
    {
        JT_TRUE(!jo_vdp2_set_color_ram_mode(JO_VDP2_COLOR_RAM_1024));
        jo_vdp2_disable_blur();
    }
    JT_EQ(jo_vdp2_get_color_ram_mode(), JO_VDP2_COLOR_RAM_2048);
    jo_palette_free_from(p.id);
    jo_create_palette(&more);
    JT_EQ(more.id, p.id);
    jo_palette_free_from(p.id);
}

/** @brief Bump mapping: a material of 2 entries (facing out, facing to the right) on a quad facing the light */
# define T_BUMP_SIZE            (8)
# define T_BUMP_FILE            (12 + 2 * 12 + T_BUMP_SIZE * T_BUMP_SIZE)

static void             t_bump(void)
{
    static unsigned char file[T_BUMP_FILE];
    static jo_vertice   quad[] = JO_3D_PLANE_VERTICES(16);
    jo_bump_material    material;
    jo_bump_material    flat;
    jo_bump_mesh        bump;
    jo_3d_mesh          *mesh;
    jo_vector_fixed     light;
    jo_vector_fixed     eye;
    volatile unsigned short *colors;
    int                 i;

    jt_group("bump");
    for (i = 0; i < T_BUMP_FILE; ++i)
        file[i] = 0;
    t_put_u32(file, 0x4A424D31);
    file[5] = T_BUMP_SIZE;
    file[7] = T_BUMP_SIZE;
    file[8] = 2;
    for (i = 0; i < 2; ++i)
    {
        file[12 + i * 12] = 200;
        file[12 + i * 12 + 1] = 200;
        file[12 + i * 12 + 2] = 200;
    }
    // (entry 1: out of the surface (0, 0, 1); entry 2: to the right (1, 0, 0))
    file[12 + 8] = 0x40;
    file[12 + 12 + 4] = 0x40;
    for (i = 0; i < T_BUMP_SIZE * T_BUMP_SIZE; ++i)
        file[12 + 2 * 12 + i] = (unsigned char)(1 + (i & 1));
    JT_TRUE(jo_bump_load_from_memory(&material, file, T_BUMP_FILE));
    JT_EQ(material.count, 2);
    JT_EQ(material.bank_colors, 64);
    JT_EQ(material.normal[0][2], JO_BUMP_NORMAL_ONE);
    JT_EQ(material.normal[1][0], JO_BUMP_NORMAL_ONE);
    jo_bump_material_flatten(&flat, &material);
    JT_EQ(flat.normal[1][0], 0);
    JT_EQ(flat.normal[1][2], JO_BUMP_NORMAL_ONE);
    JT_EQ(flat.color[1][0], material.color[1][0]);
    jo_3d_turn_quads_inside_out(quad, 1);
    JT_EQ(quad[0].x, 16);
    JT_EQ(quad[1].x, -16);
    JT_EQ(quad[2].x, -16);
    JT_EQ(quad[2].y, 16);
    jo_3d_turn_quads_inside_out(quad, 1);
    JT_EQ(quad[0].x, -16);
    mesh = jo_3d_create_mesh_from_vertices(1, quad);
    if (mesh == JO_NULL || material.sprite_id < 0)
        return;
    JT_TRUE(jo_bump_mesh_create(&bump, mesh, &material));
    jo_3d_push_matrix();
    {
        // (the quad faces -Z: the light toward -Z lights the entry facing out, not the one facing to the right)
        jo_3d_get_light_and_eye_in_object(&light, &eye);
        jo_3d_light_fixed(0, 0, -JO_FIXED_1);
        jo_bump_set_light(64, 192, 0, 4);
        jo_bump_mesh_light(&bump);
        colors = (volatile unsigned short *)JO_VDP2_CRAM + bump.first_palette * 256;
        JT_TRUE(JO_COLOR_SATURN_GET_R(colors[1]) > JO_COLOR_SATURN_GET_R(colors[2]));
        JT_EQ(mesh->data.attributes[0].color, bump.first_palette * 256);
        JT_EQ(mesh->data.attributes[0].draw_mode & JO_VDP1_COLOR_MODE_MASK, JO_VDP1_COLOR_MODE_64_BANK);
        jo_3d_light_fixed(light.x, light.y, light.z);
        jo_bump_set_light(64, 224, 96, 4);
    }
    jo_3d_pop_matrix();
    jo_palette_free_from(bump.first_palette);
    jo_bump_mesh_free(&bump);
    jo_3d_free_mesh(mesh);
    jo_sprite_free_from(material.sprite_id);
}

#ifdef JO_COMPILE_WITH_3D_STEREO_SUPPORT

/** @brief Stereoscopy: the copies of a texture tinted for each eye (red for the left eye, cyan for the right eye, brighter:
 *  c + c (31 - c) / 32),
 *  everything given back by jo_3d_stereo_disable() */
# define T_STEREO_WIDTH         (8)
# define T_STEREO_RED           (10)
# define T_STEREO_GREEN         (20)
# define T_STEREO_BLUE          (30)
# define T_STEREO_COMPONENT_MAX (31)
# define T_STEREO_RED_SEEN      (16)
# define T_STEREO_GREEN_SEEN    (26)
# define T_STEREO_BLUE_SEEN     (30)

static void             t_stereo(void)
{
    static jo_color     pixels[T_STEREO_WIDTH];
    jo_img              img;
    int                 id;
    int                 reserve;
    unsigned int        span;
    volatile jo_color   *texture;
    int                 i;

    jt_group("stereo");
    for (i = 0; i < T_STEREO_WIDTH; ++i)
        pixels[i] = JO_COLOR_SATURN_RGB(T_STEREO_RED, T_STEREO_GREEN, T_STEREO_BLUE);
    img.width = T_STEREO_WIDTH;
    img.height = 1;
    img.data = pixels;
    id = jo_sprite_add(&img);
    if (id < 0)
        return;
    if (jo_3d_stereo_enable(JO_3D_STEREO_COLOR))
    {
        reserve = jo_get_last_sprite_id();
        JT_EQ(reserve, id + 1);
        JT_TRUE(jo_3d_stereo_is_enabled());
        span = __jo_sprite_def[reserve].adr - JO_DIV_BY_8(JO_VDP1_TEXTURE_DEF_BASE_ADDRESS);
        texture = (volatile jo_color *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_def[id].adr));
        JT_EQ(texture[JO_MULT_BY_4(span)], JO_COLOR_SATURN_RGB(0, T_STEREO_GREEN_SEEN, T_STEREO_BLUE_SEEN));
        JT_EQ(texture[JO_MULT_BY_8(span)], JO_COLOR_SATURN_RGB(T_STEREO_RED_SEEN, 0, 0));
        jo_3d_stereo_set_glasses(JO_3D_STEREO_GREEN_MAGENTA);
        JT_EQ(texture[JO_MULT_BY_4(span)], JO_COLOR_SATURN_RGB(T_STEREO_RED_SEEN, 0, T_STEREO_BLUE_SEEN));
        JT_EQ(texture[JO_MULT_BY_8(span)], JO_COLOR_SATURN_RGB(0, T_STEREO_GREEN_SEEN, 0));
        jo_3d_stereo_set_glasses(JO_3D_STEREO_RED_GREEN);
        JT_EQ(texture[JO_MULT_BY_4(span)], JO_COLOR_SATURN_RGB(0, T_STEREO_GREEN_SEEN, 0));
        JT_EQ(texture[JO_MULT_BY_8(span)], JO_COLOR_SATURN_RGB(T_STEREO_RED_SEEN, 0, 0));
        jo_3d_stereo_set_glasses(JO_3D_STEREO_RED_CYAN);
        jo_3d_stereo_set_colors(JO_3D_STEREO_GRAY);
        JT_EQ(texture[JO_MULT_BY_4(span)] & T_STEREO_COMPONENT_MAX, 0);
        jo_3d_stereo_disable();
    }
    JT_TRUE(!jo_3d_stereo_is_enabled());
    JT_EQ(jo_get_last_sprite_id(), id);
    jo_sprite_free_from(id);
}

#endif

/** @brief Smooth environment map: the normal at the points of a square (welded, the mean of its polygon: its normal), the
 *  colors of the cells of a picture of one color, the polygon drawn without texture */
# define T_ENV_TILES            (2)
# define T_ENV_SIZE             (16)
# define T_ENV_RED              (20)
# define T_ENV_GREEN            (10)
# define T_ENV_BLUE             (5)
# define T_ENV_ROUNDING         (2)
/** @brief A torus: its points shared, its normals of length 1 pointing away from the ring (the middle of the tube) */
# define T_TORUS_RADIUS         (40)
# define T_TORUS_TUBE           (15)
# define T_TORUS_SEGMENTS       (12)
# define T_TORUS_SIDES          (8)

static void             t_environment_smooth(void)
{
    static jo_vertice   quad[] = JO_3D_PLANE_VERTICES(T_ENV_SIZE);
    static jo_color     pixels[T_ENV_SIZE * T_ENV_SIZE];
    jo_img              img;
    jo_3d_mesh          *mesh;
    int                 first;
    int                 i;

    jt_group("environment smooth");
    for (i = 0; i < T_ENV_SIZE * T_ENV_SIZE; ++i)
        pixels[i] = JO_COLOR_SATURN_RGB(T_ENV_RED, T_ENV_GREEN, T_ENV_BLUE);
    img.width = T_ENV_SIZE;
    img.height = T_ENV_SIZE;
    img.data = pixels;
    first = jo_sprite_add(&img);
    mesh = jo_3d_create_mesh_from_vertices(1, quad);
    if (first < 0 || mesh == JO_NULL)
        return;
    JT_TRUE(!jo_3d_set_mesh_environment_smooth(mesh, true));
    JT_TRUE(jo_3d_set_mesh_environment(mesh, first, T_ENV_TILES));
    JT_TRUE(jo_3d_set_mesh_polygon_environment(mesh, 0));
    JT_TRUE(jo_3d_set_mesh_environment_smooth(mesh, true));
    JT_NEAR(JO_ABS(mesh->data.polygons[0].normal.z), JO_FIXED_1, T_ENV_ROUNDING);
    JT_TRUE(jo_3d_set_mesh_environment_smooth(mesh, false));
    JT_TRUE(!jo_3d_set_mesh_environment_live(mesh, true) || jo_3d_set_mesh_environment_live(mesh, false));
    jo_3d_free_mesh(mesh);
    mesh = jo_3d_create_torus(T_TORUS_RADIUS, T_TORUS_TUBE, T_TORUS_SEGMENTS, T_TORUS_SIDES);
    JT_TRUE(mesh != JO_NULL);
    if (mesh != JO_NULL)
    {
        const jo_3d_polygon         *p;
        const jo_pos3D_fixed        *a;
        jo_vector_fixed             ring;
        jo_fixed                    length;
        jo_fixed                    outward;
        int                         bad;

        JT_EQ(mesh->data.point_count, T_TORUS_SEGMENTS * T_TORUS_SIDES);
        JT_EQ(mesh->data.polygon_count, T_TORUS_SEGMENTS * T_TORUS_SIDES);
        bad = 0;
        for (i = 0; i < (int)mesh->data.polygon_count; ++i)
        {
            p = &mesh->data.polygons[i];
            a = &mesh->data.points[p->vertices[0]];
            // (the first point: on the tube, the normal points away from the middle of the tube near it)
            ring.x = a->x;
            ring.y = 0;
            ring.z = a->z;
            length = jo_vector_fixed_length(&ring);
            ring.x = a->x - jo_fixed_div(jo_fixed_mult(ring.x, JO_INT_TO_FIXED(T_TORUS_RADIUS)), length);
            ring.z = a->z - jo_fixed_div(jo_fixed_mult(ring.z, JO_INT_TO_FIXED(T_TORUS_RADIUS)), length);
            outward = jo_fixed_mult(p->normal.x, ring.x) + jo_fixed_mult(p->normal.y, a->y) + jo_fixed_mult(p->normal.z, ring.z);
            if (JO_ABS(jo_vector_fixed_length((const jo_vector_fixed *)&p->normal) - JO_FIXED_1) > T_ENV_ROUNDING * T_ENV_ROUNDING ||
                outward <= 0)
                ++bad;
        }
        JT_EQ(bad, 0);
        JT_TRUE(!jo_3d_set_mesh_all_polygons_environment(mesh));
        JT_TRUE(jo_3d_set_mesh_environment(mesh, first, T_ENV_TILES));
        JT_TRUE(jo_3d_set_mesh_all_polygons_environment(mesh));
        JT_EQ(mesh->data.attributes[mesh->data.polygon_count - 1].texture_id, mesh->data.attributes[0].texture_id);
        JT_TRUE((mesh->data.attributes[mesh->data.polygon_count - 1].sort & JO_3D_USE_TEXTURE) != 0);
        jo_3d_free_mesh(mesh);
    }
    jo_sprite_free_from(first);
}

/** @brief The points of the community (CD file names, palettes freed, tiles changed, jo_fixed written) */
static void             t_community(void)
{
    static unsigned char map_data[T_MAP_SIZE] __attribute__((aligned(4)));
    char                text[32];
    jo_palette          p1;
    jo_palette          p2;
    jo_palette          p3;
    jo_tilemap          map;
    int                 first;
    int                 i;

    jt_group("community.printf_fixed");
    jo_sprintf(text, "%k", JO_FIXED_1_DIV_2);
    JT_TRUE(t_same_text(text, "0.500"));
    jo_sprintf(text, "%.1k", -jo_int2fixed(12) - JO_FIXED_1_DIV_2);
    JT_TRUE(t_same_text(text, "-12.5"));
    jo_sprintf(text, "%.0k", jo_int2fixed(2) + JO_FIXED_1_DIV_2);
    JT_TRUE(t_same_text(text, "3"));
    jo_sprintf(text, "%+.2k", JO_FIXED_1 / 3);
    JT_TRUE(t_same_text(text, "+0.33"));
    jo_sprintf(text, "[%8.2k]", jo_int2fixed(-1) / 4);
    JT_TRUE(t_same_text(text, "[   -0.25]"));
    jo_sprintf(text, "%.9k|%d", JO_FIXED_1, 7);
    JT_TRUE(t_same_text(text, "1.00000|7"));
    jo_sprintf(text, "%k", JO_FIXED_1 - 1);
    JT_TRUE(t_same_text(text, "1.000"));

    jt_group("community.fs_names");
    JT_TRUE(jo_fs_file_exists("test.txt"));
    JT_TRUE(jo_fs_file_exists("Test.Txt"));

    jt_group("community.palettes");
    jo_create_palette(&p1);
    jo_create_palette(&p2);
    JT_TRUE(p1.id >= 0 && p2.id == p1.id + 1);
    jo_palette_free_from(p1.id);
    jo_create_palette(&p3);
    JT_EQ(p3.id, p1.id);
    JT_TRUE(p3.data == p1.data);
    jo_palette_free_from(p3.id);

    jt_group("community.tilemap");
    for (i = 0; i < T_MAP_SIZE; ++i)
        map_data[i] = 0;
    t_put_u32(map_data, 0x4A544D31);
    map_data[4] = 8;
    map_data[5] = 1;
    map_data[9] = T_MAP_WIDTH;
    map_data[11] = T_MAP_HEIGHT;
    map_data[13] = 3;
    t_put_u32(map_data + 16, T_MAP_LAYERS_AT);
    t_put_u32(map_data + 20, T_MAP_TILES_AT);
    t_put_u32(map_data + 24, T_MAP_LAYERS_AT);
    t_put_u32(map_data + 28, T_MAP_SIZE);
    map_data[T_MAP_LAYERS_AT] = 'L';
    t_put_u32(map_data + T_MAP_LAYERS_AT + 16, T_MAP_TILES_AT);
    t_put_u32(map_data + T_MAP_LAYERS_AT + 20, T_MAP_ATTRIBUTES_AT);
    first = -1;
    JT_TRUE(jo_tilemap_load_from_memory(map_data, T_MAP_SIZE, &map));
    if (map.data != JO_NULL)
    {
        first = map.palette.id;
        JT_EQ(jo_tilemap_get_tile(&map, 0, 9, 9), 0);
        JT_TRUE(jo_tilemap_set_tile(&map, 0, 9, 9, 2, JO_NULL));
        JT_EQ(jo_tilemap_get_tile(&map, 0, 9, 9), 2);
        JT_EQ(jo_tilemap_get_tile(&map, 0, 1, 1), 0);
        JT_TRUE(!jo_tilemap_set_tile(&map, 0, 9, 9, 3, JO_NULL));
        JT_TRUE(!jo_tilemap_set_tile(&map, 0, T_MAP_WIDTH * 8, 0, 1, JO_NULL));
        JT_TRUE(jo_tilemap_set_attribute(&map, 0, 25, 1, 7));
        JT_EQ(jo_tilemap_get_attribute(&map, 0, 25, 1), 7);
        JT_EQ(jo_tilemap_get_attribute(&map, 0, 25, 9), 0);
        jo_tilemap_free(&map);
    }
    if (first >= 0)
        jo_palette_free_from(first);
}

#ifdef JO_COMPILE_WITH_LOG_SUPPORT

/** @brief The log lines: more lines than kept (the oldest ones replaced), a format, lines split, a line cut */
# define T_LOG_WRITTEN          (JO_LOG_LINES + 3)

static void             t_log(void)
{
    char                expected[JO_LOG_LINE_SIZE];
    const char          *line;
    int                 i;

    jt_group("log");
    jo_log_clear();
    JT_TRUE(jo_log_get_line(0) == JO_NULL);
    for (i = 0; i < T_LOG_WRITTEN; ++i)
        jo_log("line %d", i);
    for (i = 0; i < JO_LOG_LINES; ++i)
    {
        jo_sprintf(expected, "line %d", T_LOG_WRITTEN - 1 - i);
        line = jo_log_get_line(i);
        JT_TRUE(line != JO_NULL && jo_strcmp(line, expected) == 0);
    }
    JT_TRUE(jo_log_get_line(JO_LOG_LINES) == JO_NULL);
    JT_TRUE(jo_log_get_line(-1) == JO_NULL);
    jo_log("a %k\nb\n", JO_FIXED_1 + JO_FIXED_1 / 2);
    line = jo_log_get_line(1);
    JT_TRUE(line != JO_NULL && jo_strcmp(line, "a 1.500") == 0);
    line = jo_log_get_line(0);
    JT_TRUE(line != JO_NULL && jo_strcmp(line, "b") == 0);
    jo_log("%080d", 1);
    line = jo_log_get_line(0);
    JT_TRUE(line != JO_NULL && jo_strlen(line) == JO_LOG_LINE_SIZE - 1);
    jo_log_clear();
    JT_TRUE(jo_log_get_line(0) == JO_NULL);
}

#endif

#ifdef JO_COMPILE_WITH_AUDIO_SUPPORT
/** @brief The sampling rate at random: in its range, 44100 for a sound without rate, the same rate without a range */
static void             t_audio_more(void)
{
#ifdef JO_COMPILE_WITH_AUDIO_DSP_SUPPORT
    jo_audio_reverb_response    response;
#endif
    jo_sound            sound;
    unsigned int        rate;
    bool                in_range;
    bool                lower;
    bool                higher;
    int                 i;

    jt_group("audio_more");
    jo_memset(&sound, 0, sizeof(sound));
    JT_EQ(jo_audio_random_sample_rate(&sound, 0), JO_SCSP_BASE_SAMPLING_RATE);
    sound.sample_rate = 22050;
    JT_EQ(jo_audio_random_sample_rate(&sound, 0), 22050);
    in_range = true;
    lower = false;
    higher = false;
    for (i = 0; i < 200; ++i)
    {
        rate = jo_audio_random_sample_rate(&sound, 10);
        in_range = in_range && rate >= 19845 && rate <= 24255;
        lower = lower || rate < 22050;
        higher = higher || rate > 22050;
    }
    JT_TRUE(in_range && lower && higher);
    rate = jo_audio_random_sample_rate(&sound, 500);
    JT_TRUE(rate >= 220 && rate <= 43879);
#ifdef JO_COMPILE_WITH_AUDIO_DSP_SUPPORT
    JT_TRUE(jo_audio_reverb_presets[JO_AUDIO_REVERB_STEEL].decay_ms < jo_audio_reverb_presets[JO_AUDIO_REVERB_HALL].decay_ms);
    JT_TRUE(jo_audio_reverb_presets[JO_AUDIO_REVERB_HALL].decay_ms < jo_audio_reverb_presets[JO_AUDIO_REVERB_CATHEDRAL].decay_ms);
    jo_audio_get_reverb_response(&jo_audio_reverb_presets[JO_AUDIO_REVERB_HALL], JO_AUDIO_REVERB_SEND_MAX, &response);
    JT_EQ(response.bass_decay_ms, 1400);
    JT_TRUE(response.treble_decay_ms > 100 && response.treble_decay_ms < 1400);
    JT_TRUE(response.early_ms[0] < response.early_ms[JO_AUDIO_REVERB_EARLY_COUNT - 1] && response.tail_start_ms > response.early_ms[0]);
    // (the first reflection: 60 / 127 x 0.45, -13.5 dB, and the path of the DSP, -6 dB)
    JT_TRUE(response.early_db[0] >= -21 && response.early_db[0] <= -17);
    JT_TRUE(response.tail_db > response.early_db[0]);
    jo_audio_get_reverb_response(&jo_audio_reverb_presets[JO_AUDIO_REVERB_HALL], 0, &response);
    JT_TRUE(response.tail_db == JO_AUDIO_REVERB_SILENT_DB && response.early_db[0] == JO_AUDIO_REVERB_SILENT_DB);
    for (i = 0; i < JO_AUDIO_REVERB_PRESET_COUNT; ++i)
        jo_audio_set_reverb(&jo_audio_reverb_presets[i]);
    jo_audio_set_reverb(JO_NULL);
#endif
}
#endif

/** @brief The base 2 logarithm: the powers of 2 exactly, a value between them, the limits */
static void             t_log2(void)
{
    jt_group("fixed_log2");
    JT_EQ(jo_fixed_log2(JO_FIXED_1), 0);
    JT_EQ(jo_fixed_log2(2 * JO_FIXED_1), JO_FIXED_1);
    JT_EQ(jo_fixed_log2(JO_FIXED_1 / 2), -JO_FIXED_1);
    JT_EQ(jo_fixed_log2(1), -16 * JO_FIXED_1);
    JT_EQ(jo_fixed_log2(0), JO_FIXED_MIN);
    JT_EQ(jo_fixed_log2(-JO_FIXED_1), JO_FIXED_MIN);
    // (log2(3) = 1.5849625: 103872.5 / 65536)
    JT_TRUE(JO_ABS(jo_fixed_log2(3 * JO_FIXED_1) - 103872) <= 2);
    // (JO_FIXED_MAX: 32767.99998, log2 = 14.99999)
    JT_TRUE(JO_ABS(jo_fixed_log2(JO_FIXED_MAX) - (15 * JO_FIXED_1 - 1)) <= 2);
}

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT

/* The meshes of t_shared_meshes(): more than the ring of the meshes that wait for the slave CPU (JO_3D_SHARED_MAX, 128) */
#define T_SHARED_MESHES         (140)
#define T_SHARED_PASSES         (2)
#define T_SHARED_COLUMNS        (20)
#define T_SHARED_SPACING        (14)
#define T_SHARED_SIZE           (5)
#define T_SHARED_DEPTH          (400)
#define T_SHARED_TURN_X         (7)
#define T_SHARED_TURN_Y         (13)
#define T_SHARED_HASH           (0x9E3779B1u)
#define T_SHARED_HASH_SHIFT     (15)

/** @brief Draw the meshes of t_shared_meshes() by jo_3d_mesh_draw() or by jo_3d_shared_mesh_draw()
 *  @return A sum of their commands and of their sort keys that does not depend on their order in the frame
 */
static unsigned int     t_shared_pass(jo_3d_mesh * const meshes[2], const bool shared, int * const count)
{
    jo_vdp1_command     *commands;
    unsigned short      *keys;
    const unsigned int  *words;
    unsigned int        reserved;
    unsigned int        sum;
    unsigned int        hash;
    jo_fixed            (*m)[3];
    int                 before;
    int                 i;
    int                 k;

    jo_3d_push_matrix();
    m = __jo_3d_current_matrix();
    for (k = 0; k < 4; ++k)
    {
        m[k][0] = k == 0 ? JO_FIXED_1 : 0;
        m[k][1] = k == 1 ? JO_FIXED_1 : 0;
        m[k][2] = k == 2 ? JO_FIXED_1 : 0;
    }
    before = __jo_vdp1_frame_command_count();
    commands = __jo_vdp1_reserve_commands(0, &keys, &reserved);
    if (shared)
        jo_3d_shared_begin();
    for (i = 0; i < T_SHARED_MESHES; ++i)
    {
        jo_3d_push_matrix();
        jo_3d_translate_matrix((i % T_SHARED_COLUMNS) * T_SHARED_SPACING - (T_SHARED_COLUMNS - 1) * T_SHARED_SPACING / 2,
                               (i / T_SHARED_COLUMNS) * T_SHARED_SPACING - (T_SHARED_MESHES / T_SHARED_COLUMNS - 1) * T_SHARED_SPACING / 2,
                               T_SHARED_DEPTH + i);
        jo_3d_rotate_matrix((short)(i * T_SHARED_TURN_X), (short)(i * T_SHARED_TURN_Y), 0);
        if (shared)
            jo_3d_shared_mesh_draw(meshes[i & 1]);
        else
            jo_3d_mesh_draw(meshes[i & 1]);
        jo_3d_pop_matrix();
    }
    if (shared)
        jo_3d_shared_end();
    *count = __jo_vdp1_frame_command_count() - before;
    jo_3d_pop_matrix();
    for (sum = 0, i = 0; i < *count; ++i)
    {
        words = (const unsigned int *)&commands[i];
        for (hash = keys[i], k = 0; k < (int)(sizeof(jo_vdp1_command) / sizeof(*words)); ++k)
            hash = (hash ^ words[k] ^ (hash >> T_SHARED_HASH_SHIFT)) * T_SHARED_HASH;
        sum += hash;
    }
    return (sum);
}

/** @brief The meshes of jo_3d_shared_begin() are drawn by 2 CPUs (the master CPU takes back meshes given to the slave CPU,
 *  the ring of the meshes that wait goes round): the same commands and the same sort keys as jo_3d_mesh_draw(), each
 *  mesh once (a mesh taken by both CPUs, or by none, changes the count and the sum)
 */
static void             t_shared_meshes(void)
{
    jo_3d_mesh          *meshes[2];
    unsigned int        alone;
    unsigned int        both;
    int                 count_alone;
    int                 count_both;
    int                 i;
    int                 pass;

    for (i = 0; i < 2; ++i)
    {
        meshes[i] = jo_3d_create_mesh(1);
        if (meshes[i] == JO_NULL)
            return;
        jo_3d_set_mesh_vertice(meshes[i], jo_int2fixed(-T_SHARED_SIZE), jo_int2fixed(-T_SHARED_SIZE), 0, 0);
        jo_3d_set_mesh_vertice(meshes[i], jo_int2fixed(T_SHARED_SIZE), jo_int2fixed(-T_SHARED_SIZE), 0, 1);
        jo_3d_set_mesh_vertice(meshes[i], jo_int2fixed(T_SHARED_SIZE), jo_int2fixed(T_SHARED_SIZE), 0, 2);
        jo_3d_set_mesh_vertice(meshes[i], jo_int2fixed(-T_SHARED_SIZE), jo_int2fixed(T_SHARED_SIZE), 0, 3);
        jo_3d_set_mesh_color(meshes[i], i == 0 ? JO_COLOR_Green : JO_COLOR_Yellow);
    }
    jo_3d_set_mesh_light(meshes[1], true);
    alone = t_shared_pass(meshes, false, &count_alone);
    JT_TRUE(count_alone > T_SHARED_MESHES / 4);
    // (several times: the CPU that draws a mesh depends on the time each one takes)
    for (pass = 0; pass < T_SHARED_PASSES; ++pass)
    {
        both = t_shared_pass(meshes, true, &count_both);
        JT_EQ(count_both, count_alone);
        JT_TRUE(both == alone);
    }
    for (i = 0; i < 2; ++i)
        jo_3d_free_mesh(meshes[i]);
}

#endif

/** @brief A texture or a color set on a polygon keeps its sort (a model colored after its loading kept none: the hands of a
 *  stopwatch went under its face); a polygon of a new mesh is sorted on its center */
# define T_SORT_SPRITE_SIZE (8)
static void             t_sort_kept(void)
{
    static jo_color     pixels[T_SORT_SPRITE_SIZE * T_SORT_SPRITE_SIZE];
    jo_3d_mesh          *mesh;
    jo_img              img;
    int                 sprite;

    img.width = T_SORT_SPRITE_SIZE;
    img.height = T_SORT_SPRITE_SIZE;
    img.data = pixels;
    sprite = jo_sprite_add(&img);
    mesh = jo_3d_create_mesh(2);
    if (mesh == JO_NULL || sprite < 0)
        return;
    jo_3d_set_mesh_polygon_color(mesh, JO_COLOR_Green, 0);
    JT_EQ(mesh->data.attributes[0].sort & JO_3D_SORT_MASK, JO_3D_SORT_CENTER);
    jo_3d_set_mesh_polygon_sort(mesh, JO_3D_SORT_MIN, 0);
    jo_3d_set_mesh_polygon_color(mesh, JO_COLOR_Yellow, 0);
    JT_EQ(mesh->data.attributes[0].sort & JO_3D_SORT_MASK, JO_3D_SORT_MIN);
    jo_3d_set_mesh_polygon_sort(mesh, JO_3D_SORT_PREVIOUS, 0);
    jo_3d_set_mesh_polygon_color_ex(mesh, JO_COLOR_Yellow, 0, true);
    JT_EQ(mesh->data.attributes[0].sort & JO_3D_SORT_MASK, JO_3D_SORT_PREVIOUS);
    jo_3d_set_mesh_polygon_texture(mesh, sprite, 1);
    JT_EQ(mesh->data.attributes[1].sort & JO_3D_SORT_MASK, JO_3D_SORT_CENTER);
    jo_3d_set_mesh_polygon_sort(mesh, JO_3D_SORT_MAX, 1);
    jo_3d_set_mesh_polygon_texture(mesh, sprite, 1);
    JT_EQ(mesh->data.attributes[1].sort & JO_3D_SORT_MASK, JO_3D_SORT_MAX);
    jo_3d_set_mesh_polygon_color(mesh, JO_COLOR_Green, 1);
    JT_EQ(mesh->data.attributes[1].sort & JO_3D_SORT_MASK, JO_3D_SORT_MAX);
    jo_3d_free_mesh(mesh);
    jo_sprite_free_from(sprite);
}

void                    t_more(void)
{
    t_sort_kept();
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    t_shared_meshes();
#endif
    t_math_more();
    t_log2();
    t_community();
    t_colors();
    t_bump();
    t_environment_smooth();
#ifdef JO_COMPILE_WITH_3D_STEREO_SUPPORT
    t_stereo();
#endif
#ifdef JO_COMPILE_WITH_LOG_SUPPORT
    t_log();
#endif
#ifdef JO_COMPILE_WITH_AUDIO_SUPPORT
    t_audio_more();
#endif
    t_list_more();
    t_gun_more();
    t_morph_more();
}
