/** @file pc_sdl_glass.c
 *  @brief Draws the effects of the menu (pc_glass.c) in the window: what is behind the glass is blurred by the graphics card
 */
#include "pc_sdl.h"

#define HALVES          4           // the picture, each time half as big
#define BLUR_WIDTH      640         // of the first one
#define BLUR_HEIGHT     400
#define BLUR_TURNS      3           // over the smallest one
#define AROUND          4
#define SPOT_SIDE       32
static SDL_Texture      *halves[HALVES], *other, *spot, *behind;
static int              behind_from;            // where the picture of the makers starts
static SDL_Point        behind_size;

/* A renderer without a graphics card would take the time of the game for it */
bool                    pc_glass_can(void)
{
    static int          can = -1;
    SDL_RendererInfo    info;

    if (can < 0)
        can = SDL_GetRendererInfo(pc_renderer, &info) == 0 && (info.flags & SDL_RENDERER_ACCELERATED) && SDL_RenderTargetSupported(pc_renderer);
    return can && pc_set.menu_effects;
}

static SDL_Texture      *make_target(int width, int height)
{
    SDL_Texture * const made = SDL_CreateTexture(pc_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, width, height);

    if (made != NULL)
        SDL_SetTextureScaleMode(made, SDL_ScaleModeLinear);
    return made;
}

static SDL_Texture      *make_spot(void)
{
    static Uint32       dots[SPOT_SIDE * SPOT_SIDE];
    SDL_Texture * const made = SDL_CreateTexture(pc_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, SPOT_SIDE, SPOT_SIDE);

    for (int i = 0; i < SPOT_SIDE * SPOT_SIDE; ++i)
    {
        const float     x = ((float)(i % SPOT_SIDE) + 0.5f) / SPOT_SIDE * 2 - 1, y = ((float)(i / SPOT_SIDE) + 0.5f) / SPOT_SIDE * 2 - 1;
        const float     inside = SDL_max(1 - x * x - y * y, 0);

        dots[i] = 0xFFFFFFu | (Uint32)(inside * inside * 255) << 24;
    }
    if (made == NULL)
        return NULL;
    SDL_UpdateTexture(made, NULL, dots, SPOT_SIDE * (int)sizeof(*dots));
    SDL_SetTextureBlendMode(made, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(made, SDL_ScaleModeLinear);
    return made;
}

static bool             make_textures(void)
{
    if (spot != NULL)
        return true;
    for (int i = 0; i < HALVES; ++i)
        halves[i] = make_target(BLUR_WIDTH >> i, BLUR_HEIGHT >> i);
    other = make_target(BLUR_WIDTH >> (HALVES - 1), BLUR_HEIGHT >> (HALVES - 1));
    spot = make_spot();
    return other != NULL && halves[HALVES - 1] != NULL && spot != NULL;
}

static void             copy_to(SDL_Texture *from, const SDL_Rect *part, SDL_Texture *to)
{
    SDL_SetRenderTarget(pc_renderer, to);
    SDL_SetTextureBlendMode(from, SDL_BLENDMODE_NONE);
    SDL_RenderCopy(pc_renderer, from, part, NULL);
}

/* The mean of four copies, each a little aside: the n-th one counts for 1 / n of what is there */
static void             spread(SDL_Texture *from, SDL_Texture *to, float by)
{
    static const float  ways[AROUND][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
    const float         width = BLUR_WIDTH >> (HALVES - 1), height = BLUR_HEIGHT >> (HALVES - 1);

    copy_to(from, NULL, to);
    SDL_SetTextureBlendMode(from, SDL_BLENDMODE_BLEND);
    for (int i = 0; i < AROUND; ++i)
    {
        const SDL_FRect place = {ways[i][0] * by, ways[i][1] * by, width, height};

        SDL_SetTextureAlphaMod(from, (Uint8)(255 / (i + 1)));
        SDL_RenderCopyF(pc_renderer, from, NULL, &place);
    }
    SDL_SetTextureAlphaMod(from, 255);
}

static void             blur(SDL_Texture *picture, const SDL_Rect *part)
{
    SDL_ScaleMode       mode;
    SDL_BlendMode       blend;

    SDL_GetTextureScaleMode(picture, &mode);
    SDL_GetTextureBlendMode(picture, &blend);
    SDL_SetTextureScaleMode(picture, SDL_ScaleModeLinear);
    copy_to(picture, part, halves[0]);
    SDL_SetTextureScaleMode(picture, mode);
    SDL_SetTextureBlendMode(picture, blend);
    for (int i = 1; i < HALVES; ++i)
        copy_to(halves[i - 1], NULL, halves[i]);
    for (int i = 0; i < BLUR_TURNS; ++i)
    {
        spread(halves[HALVES - 1], other, 1.5f + 2 * (float)i);
        spread(other, halves[HALVES - 1], 2.5f + 2 * (float)i);
    }
    SDL_SetRenderTarget(pc_renderer, NULL);
}

/* The picture of the makers, at the size of the window. Kept: it is long to make */
static void             make_behind(int width, int height)
{
    unsigned int        *dots;

    if (behind != NULL && behind_size.x == width && behind_size.y == height)
        return;
    if (behind != NULL)
        SDL_DestroyTexture(behind);
    dots = SDL_malloc((size_t)width * (size_t)height * sizeof(*dots));
    behind = SDL_CreateTexture(pc_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, width, height);
    if (dots != NULL && behind != NULL)
    {
        behind_from = pc_menu_behind(dots, width, height);
        SDL_UpdateTexture(behind, NULL, dots, width * (int)sizeof(*dots));
        SDL_SetTextureBlendMode(behind, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(behind, SDL_ScaleModeLinear);
    }
    SDL_free(dots);
    behind_size = (SDL_Point){width, height};
}

static void             draw_behind(int width, int height)
{
    const float         size = pc_glass_nearer(), more = ((float)width - (float)behind_from) * (size - 1) / 2;
    const SDL_FRect     place = {-(float)behind_from * (size - 1) - more, -(float)height * (size - 1) / 2, (float)width * size, (float)height * size};

    SDL_SetTextureAlphaMod(behind, (Uint8)(255 * pc_glass_picture_seen() + 0.5f));
    SDL_RenderCopyF(pc_renderer, behind, NULL, &place);
}

static void             draw_part(const pc_corner *corners, int count, SDL_Texture *with, float fine)
{
    static SDL_Vertex   *to = NULL;
    static int          room = 0;

    if (count > room)
    {
        to = SDL_realloc(to, (size_t)count * sizeof(*to));
        room = to != NULL ? count : 0;
    }
    for (int i = 0; i < count && to != NULL; ++i)
    {
        const unsigned int c = corners[i].color;

        to[i] = (SDL_Vertex){{corners[i].x * fine, corners[i].y * fine}, {(Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, (Uint8)(c >> 24)}, {corners[i].u, corners[i].v}};
    }
    if (to != NULL)
        SDL_RenderGeometry(pc_renderer, with, to, count, NULL, 0);
}

static void             draw_texts(SDL_Texture *texts, int width, int height, float fine)
{
    float               top, next, aside, alpha;
    _Bool               is_chosen, next_chosen;

    for (int i = 0; pc_menu_strip(i, &top, &is_chosen); ++i)
    {
        const int       from = (int)SDL_roundf(top * fine), to = pc_menu_strip(i + 1, &next, &next_chosen) ? (int)SDL_roundf(next * fine) : height;
        const SDL_Rect  part = {0, from, width, to - from};
        SDL_FRect       place = {0, (float)from, (float)width, (float)(to - from)};

        pc_glass_strip(i, is_chosen, &aside, &alpha);
        place.x = SDL_roundf(aside * fine);
        SDL_SetTextureAlphaMod(texts, (Uint8)(255 * alpha + 0.5f));
        SDL_RenderCopyF(pc_renderer, texts, &part, &place);
    }
    SDL_SetTextureAlphaMod(texts, 255);
}

/* The window is the one of SDL: its dots, no logical size. game: its picture, already drawn beside */
void                    pc_glass_draw(SDL_Texture *game, SDL_Texture *texts, int width, int height)
{
    const float         fine = pc_menu_fine(width, height);
    const pc_menu_shape * const shape = pc_menu_shape_now();
    const pc_glass_part *parts;
    const pc_corner     *corners;
    int                 count;

    pc_glass_step(shape);
    if (!make_textures())
        return;
    if (pc_menu_picture.width > 0)
        make_behind(width, height);
    if (shape->has_picture && behind != NULL)
        blur(behind, &(SDL_Rect){behind_from, 0, width - behind_from, height});
    else
        blur(game, NULL);
    if (behind != NULL && pc_glass_picture_seen() > 0)
        draw_behind(width, height);
    SDL_SetRenderDrawBlendMode(pc_renderer, SDL_BLENDMODE_BLEND);
    corners = pc_glass_make((float)width / fine, (float)height / fine, 1 / fine, ((float)height / fine - PC_MENU_DOWN_TO) / 2, &parts, &count);
    for (int i = 0; i < count; ++i)
        draw_part(corners + parts[i].first, parts[i].count, parts[i].look == PC_GLASS_BLUR ? halves[HALVES - 1] : parts[i].look == PC_GLASS_SOFT ? spot : NULL, fine);
    draw_texts(texts, width, height, fine);
}
