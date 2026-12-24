/*
** JoEngineRayTracer: traces a scene for jo_ray.py (see it for the use of the pictures by the VDP2)
**
** Linux, macOS: cc -O3 -ffast-math -o JoEngineRayTracer JoEngineRayTracer.c -lm (jo_ray.py does it)
** Windows: i686-w64-mingw32-gcc -O3 -ffast-math -msse2 -mfpmath=sse -static -s -o JoEngineRayTracer.exe JoEngineRayTracer.c
**
** JoEngineRayTracer THINGS.TXT OUT.BIN SAMPLES PHOTONS
**
** For each pixel, 11 floats: 0 the sky, 1 the floor (its place, how much of its color is kept, the light added), 2 a color that does not move;
** the last one: how much of the pixel is seen in a metal with a color (gold, copper)
*/
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WIDTH 320
#define HEIGHT 256
#define FOCAL 260.f
#define MIDDLE_X 160.f
#define MIDDLE_Y 112.f
#define PITCH (17.f * (float)M_PI / 180.f)
#define EYE_Y 2.60f
#define EYE_Z -5.70f
#define FARTHEST 33.f
#define NEAR 4e-4f
#define MOST_HITS 14
#define SPAN 6.f
#define GRID 720
#define MOST_THINGS 48
#define KNOT_POINTS 400
#define FLOATS 11
/* A mirror whose color is less grey than this is a metal */
#define METAL_TINT .15f
/* A picture: its distances, from -1.25 to 1.25 */
#define PICTURE_SIDE 160
#define PICTURE_SPAN 1.25f

typedef struct {float x, y, z;} vec;
static inline vec v(float x, float y, float z) {vec a = {x, y, z}; return a;}
static inline vec add(vec a, vec b) {return v(a.x + b.x, a.y + b.y, a.z + b.z);}
static inline vec sub(vec a, vec b) {return v(a.x - b.x, a.y - b.y, a.z - b.z);}
static inline vec mul(vec a, float k) {return v(a.x * k, a.y * k, a.z * k);}
static inline vec by(vec a, vec b) {return v(a.x * b.x, a.y * b.y, a.z * b.z);}
static inline float dot(vec a, vec b) {return a.x * b.x + a.y * b.y + a.z * b.z;}
static inline float len(vec a) {return sqrtf(dot(a, a));}
static inline vec unit(vec a) {return mul(a, 1.f / len(a));}
static inline float clampf(float x, float a, float b) {return x < a ? a : x > b ? b : x;}
static inline float smooth(float a, float b, float x) {float t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t);}

enum {MIRROR, GLASS, MATTE};
enum {BALL, BOX, RING, KNOT, LETTER_J, LETTER_O, CONE, PICTURE};
typedef struct {int shape, matter; vec at; float size, a, b; vec color; float reach; float cy, sy, ct, st, cr, sr; float *far;} thing;
static thing things[MOST_THINGS];
static int count = 0;
static vec knot[KNOT_POINTS];

/* The distance to the edge of a picture, between its 4 nearest points */
static float flat_picture(const thing *t, float x, float y)
{
    float a = clampf((x + PICTURE_SPAN) / PICTURE_SPAN / 2 * PICTURE_SIDE - .5f, 0, PICTURE_SIDE - 1.01f), b = clampf((PICTURE_SPAN - y) / PICTURE_SPAN / 2 * PICTURE_SIDE - .5f, 0, PICTURE_SIDE - 1.01f); int j = (int)a, i = (int)b; const float *f = t->far + i * PICTURE_SIDE + j;
    a -= j; b -= i; return (f[0] * (1 - a) + f[1] * a) * (1 - b) + (f[PICTURE_SIDE] * (1 - a) + f[PICTURE_SIDE + 1] * a) * b;
}

static inline float box2(float x, float y, float w, float h) {float a = fabsf(x) - w, b = fabsf(y) - h; return sqrtf(fmaxf(a, 0) * fmaxf(a, 0) + fmaxf(b, 0) * fmaxf(b, 0)) + fminf(fmaxf(a, b), 0);}

static float inside(const thing *t, vec p)
{
    float d, x, y, z;
    p = sub(p, t->at);
    if (t->shape == BALL) return len(p) - t->size;
    d = len(p) - t->reach;
    if (d > .25f) return d + .05f;
    x = p.x * t->cy - p.z * t->sy; z = p.x * t->sy + p.z * t->cy; y = p.y * t->ct - z * t->st; z = p.y * t->st + z * t->ct;
    d = x * t->cr - y * t->sr; y = x * t->sr + y * t->cr; x = d;
    if (t->shape == BOX) {vec q = v(fabsf(x) - t->size + t->a, fabsf(y) - t->size * t->b + t->a, fabsf(z) - t->size + t->a); return len(v(fmaxf(q.x, 0), fmaxf(q.y, 0), fmaxf(q.z, 0))) + fminf(fmaxf(q.x, fmaxf(q.y, q.z)), 0) - t->a;}
    if (t->shape == RING) {float r = sqrtf(x * x + y * y) - t->size; return sqrtf(r * r + z * z) - t->a;}
    if (t->shape == CONE)
    {
        float r = sqrtf(x * x + z * z), c = cosf(t->b), s = sinf(t->b);
        return fmaxf(-y, r * c + (y - t->size) * s) - t->a;
    }
    if (t->shape == KNOT)
    {
        float best = 1e9f; int i, k = 0; vec q = v(x / t->size, y / t->size, z / t->size);
        for (i = 0; i < KNOT_POINTS; i += 4) {vec w = sub(q, knot[i]); float e = dot(w, w); if (e < best) {best = e; k = i;}}
        best = 1e9f;
        for (i = k - 4; i < k + 4; ++i)
        {
            vec a = knot[(i + KNOT_POINTS) % KNOT_POINTS], w = sub(knot[(i + KNOT_POINTS + 1) % KNOT_POINTS], a), r = sub(q, a); float h = clampf(dot(r, w) / dot(w, w), 0, 1); r = sub(r, mul(w, h)); if (dot(r, r) < best) best = dot(r, r);
        }
        return (sqrtf(best) - t->a) * t->size * .9f;
    }
    {
        /* The letters and the pictures: 2 high, a stroke of width 2 x a, thick of 2 x b, round edges */
        float s = t->size, flat, e, r = .055f; x /= s; y /= s; z /= s;
        if (t->shape == PICTURE) flat = flat_picture(t, x, y);
        else if (t->shape == LETTER_O) {float w = box2(x, y, .08f, .30f) - .52f; flat = fabsf(w - .0f) - t->a; flat = fabsf(w + t->a) - t->a;}
        else
        {
            /* a stem at the right, a half ring under it, a bar over it */
            float stem = box2(x - .34f, y - .26f, t->a, .74f - .0f), hook, k = sqrtf(x * x + (y + .44f) * (y + .44f)) - .34f;
            hook = fmaxf(fabsf(k) - t->a, y + .44f); hook = fminf(hook, box2(x + .34f, y + .36f, t->a, .09f));
            flat = fminf(fminf(stem, hook), box2(x - .20f, y - .86f, .42f, .14f));
        }
        flat += r; e = fabsf(z) - t->b + r;
        return ((sqrtf(fmaxf(flat, 0) * fmaxf(flat, 0) + fmaxf(e, 0) * fmaxf(e, 0)) + fminf(fmaxf(flat, e), 0)) - r) * s * .92f;
    }
}

static float nearest(vec p, int *which)
{
    float best = 1e9f; int i;
    for (i = 0; i < count; ++i) {float d = fabsf(inside(&things[i], p)); if (d < best) {best = d; *which = i;}}
    return best;
}

static vec slope(const thing *t, vec p)
{
    const float e = 1.5e-3f;
    if (t->shape == BALL) return unit(sub(p, t->at));
    return unit(v(inside(t, v(p.x + e, p.y, p.z)) - inside(t, v(p.x - e, p.y, p.z)), inside(t, v(p.x, p.y + e, p.z)) - inside(t, v(p.x, p.y - e, p.z)), inside(t, v(p.x, p.y, p.z + e)) - inside(t, v(p.x, p.y, p.z - e))));
}

static float top = 0;
static int only_balls = 1;

/* The next ball on the way, exactly */
static int cross(vec *p, vec d, float most)
{
    double best = most + 1; int i, which = -1;
    for (i = 0; i < count; ++i)
    {
        double x = (double)p->x - things[i].at.x, y = (double)p->y - things[i].at.y, z = (double)p->z - things[i].at.z, b = x * d.x + y * d.y + z * d.z, c = x * x + y * y + z * z - (double)things[i].size * things[i].size, e = b * b - c, s;
        if (e <= 0) continue;
        e = sqrt(e); s = -b - e; if (s < 1e-5) s = -b + e;
        if (s >= 1e-5 && s < best) {best = s; which = i;}
    }
    if (which >= 0) *p = add(*p, mul(d, (float)best));
    return which;
}

/* The next thing on the way, -1: none */
static int march(vec *p, vec d, float most)
{
    if (only_balls) return cross(p, d, most);
{
    int k, which = -1; float gone = 0;
    for (k = 0; k < 500; ++k)
    {
        float s = nearest(*p, &which);
        if (s < NEAR * .5f) return which;
        if (gone > most || (p->y > top && d.y > 0) || (p->y < -.02f && d.y < 0)) return -1;
        *p = add(*p, mul(d, s)); gone += s;
    }
    return which;
}
}

static const vec LAMP = {-.4611f, .8019f, -.3809f};
static const vec AXIS_LAMP = {.8669f, .4266f, -.1512f};
static float grid[GRID][GRID];

static vec sky(vec d)
{
    float up = clampf(d.y, 0, 1), a = smooth(-.01f, .10f, up), b = smooth(.10f, .42f, up), s = dot(d, LAMP), g = smooth(.6f, 1, s), h = smooth(.955f, .975f, s); vec c;
    c = up < .10f ? v(1 - .62f * a, 1 - .40f * a, 1 - .12f * a) : v(.38f + (.035f - .38f) * b, .60f + (.12f - .60f) * b, .88f + (.42f - .88f) * b);
    g = g * g * g; return v(c.x * .97f + .03f + h * 1.3f + g * .32f, c.y * .97f + .03f + h * 1.25f + g * .28f, c.z * .97f + .03f + h * 1.1f + g * .22f);
}

static float light(float x, float z)
{
    float a = clampf((x + SPAN) / SPAN / 2 * GRID - .5f, 0, GRID - 1.01f), b = clampf((z + SPAN) / SPAN / 2 * GRID - .5f, 0, GRID - 1.01f); int j = (int)a, i = (int)b; a -= j; b -= i;
    return (grid[i][j] * (1 - a) + grid[i][j + 1] * a) * (1 - b) + (grid[i + 1][j] * (1 - a) + grid[i + 1][j + 1] * a) * b;
}
static float mist(float d) {d /= 9.5f; return 1 - expf(-d * d * d);}
static float fresnel(float c, float f) {c = 1 - clampf(c, 0, 1); return f + (1 - f) * c * c * c * c * c;}

/* kind, then the place on the floor, the part of its color kept, the light added (linear); or the color */
typedef struct {int kind; float x, z; vec keep, more; int metal;} result;

static result trace(vec p, vec d)
{
    result r = {0, 0, 0, {1, 1, 1}, {0, 0, 0}, 0}; int k, in = 0;
    for (k = 0; k < MOST_HITS; ++k)
    {
        vec from = p, n; int w = march(&p, d, 60); const thing *t;
        if (w < 0)
        {
            if (d.y >= -1e-4f) {vec c = sky(d); r.more = add(r.more, by(c, r.keep)); r.kind = k ? 2 : 0; return r;}
            {
                float s = -p.y / d.y, far, l; r.x = p.x + d.x * s; r.z = p.z + d.z * s; s = len(sub(v(r.x, 0, r.z), from)); far = mist(s); l = light(r.x, r.z); r.kind = 1;
                if (s > FARTHEST) {r.kind = 2; r.more = add(r.more, r.keep); return r;}
                r.more = add(r.more, mul(r.keep, powf(far, 1.7f) + fmaxf(l - 1, 0) * .35f * (1 - far))); r.keep = mul(r.keep, fminf(l, 1) + (1 - fminf(l, 1)) * far); return r;
            }
        }
        t = &things[w]; n = slope(t, p); 
        if (t->matter == MATTE)
        {
            /* its light, and the one of what is around on its varnish (the floor there is a mean color) */
            vec q = add(p, mul(n, NEAR * 4)), c, m; float l = fmaxf(dot(n, LAMP), 0), f = fresnel(-dot(d, n), .045f), s; int i; float lit = 0; vec b = v(AXIS_LAMP.y * LAMP.z - AXIS_LAMP.z * LAMP.y, AXIS_LAMP.z * LAMP.x - AXIS_LAMP.x * LAMP.z, AXIS_LAMP.x * LAMP.y - AXIS_LAMP.y * LAMP.x);
            if (l > 0) for (i = 0; i < 6; ++i) {float a = i * 2.39996f, e = .10f * sqrtf((i + .5f) / 6); vec o = q; if (march(&o, unit(add(LAMP, add(mul(AXIS_LAMP, e * cosf(a)), mul(b, e * sinf(a))))), 20) < 0) lit += 1 / 6.f;}
            s = .20f + .22f * (n.y * .5f + .5f); c = mul(t->color, l * lit * .95f + s); m = sub(d, mul(n, 2 * dot(d, n)));
            c = add(c, m.y > 0 ? mul(sky(m), f * (dot(m, LAMP) > .93f ? .3f + lit : 1)) : mul(v(.36f, .35f, .33f), f));
            r.more = add(r.more, by(c, r.keep)); r.kind = 2; return r;
        }
        if (dot(d, n) > 0) n = mul(n, -1);
        if (t->matter == MIRROR) {r.keep = by(r.keep, t->color); r.metal |= t->color.x - t->color.z > METAL_TINT || t->color.z - t->color.x > METAL_TINT; d = unit(sub(d, mul(n, 2 * dot(d, n)))); p = add(p, mul(n, NEAR * 3)); continue;}
        {
            float ratio = in ? 1.5f : 1 / 1.5f, c = -dot(d, n), e = 1 - ratio * ratio * (1 - c * c);
            if (e < 0) {d = unit(add(d, mul(n, 2 * c))); p = add(p, mul(n, NEAR * 3)); continue;}
            e = sqrtf(e);
            {
                float f = fresnel(in ? e : c, .04f);
                if (!in) {vec m = add(d, mul(n, 2 * c)); vec s = m.y > 0 ? sky(m) : v(.30f, .29f, .28f); r.more = add(r.more, mul(by(s, r.keep), f));}
                r.keep = by(mul(r.keep, 1 - f), in ? t->color : v(1, 1, 1));
            }
            d = unit(add(mul(d, ratio), mul(n, ratio * c - e))); p = sub(p, mul(n, NEAR * 3)); in = !in;
        }
    }
    r.kind = 2; return r;
}

static unsigned int next(unsigned int *s) {*s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s;}
static float rnd(unsigned int *s) {return (next(s) >> 8) / 16777216.f;}

static void make_light(int photons)
{
    static float more[GRID][GRID], other[GRID][GRID]; vec b = v(AXIS_LAMP.y * LAMP.z - AXIS_LAMP.z * LAMP.y, AXIS_LAMP.z * LAMP.x - AXIS_LAMP.x * LAMP.z, AXIS_LAMP.x * LAMP.y - AXIS_LAMP.y * LAMP.x); int i, j, k; const float R = 4.2f;
    for (i = 0; i < GRID; ++i) for (j = 0; j < GRID; ++j)
    {
        vec p = v((j + .5f) / GRID * 2 * SPAN - SPAN, 0, (i + .5f) / GRID * 2 * SPAN - SPAN); float free = 0, close = 1; int w;
        for (k = 0; k < 16; ++k) {float a = k * 2.39996f, e = .085f * sqrtf((k + .5f) / 16); vec q = p, d = unit(add(LAMP, add(mul(AXIS_LAMP, e * cosf(a)), mul(b, e * sinf(a))))); q.y = .002f; w = march(&q, d, 30); free += w < 0 ? 1 : things[w].matter == GLASS ? .30f : 0;}
        /* (darker near the things that stand on it) */
        for (k = 1; k <= 4; ++k) {float s = .12f * k; close -= fmaxf(s - nearest(v(p.x, s, p.z), &w), 0) * .62f / k;}
        grid[i][j] = (.50f + .50f * free / 16) * clampf(close, .35f, 1);
    }
    for (k = 0; k < photons; ++k)
    {
        static unsigned int s = 12345; float r = R * sqrtf(rnd(&s)), a = rnd(&s) * 2 * (float)M_PI, e = .06f * sqrtf(rnd(&s)), g = rnd(&s) * 2 * (float)M_PI; vec p = add(mul(LAMP, 9.f), add(mul(AXIS_LAMP, r * cosf(a)), mul(b, r * sinf(a)))), d = unit(add(mul(LAMP, -1), add(mul(AXIS_LAMP, e * cosf(g)), mul(b, e * sinf(g))))); float w = 1; int in = 0, h;
        p.y += .9f; p = add(p, v(0, 0, 0));
        for (h = 0; h < 8; ++h)
        {
            int t = march(&p, d, 60); vec n;
            if (t < 0) {if (h && d.y < -.05f) {float q = -p.y / d.y; int x = (int)((p.x + d.x * q + SPAN) / SPAN / 2 * GRID), z = (int)((p.z + d.z * q + SPAN) / SPAN / 2 * GRID); if (x >= 0 && z >= 0 && x < GRID && z < GRID) more[z][x] += w;} break;}
            if (things[t].matter == MATTE) break;
            n = slope(&things[t], p); if (dot(d, n) > 0) n = mul(n, -1);
            if (things[t].matter == MIRROR) {d = unit(sub(d, mul(n, 2 * dot(d, n)))); p = add(p, mul(n, NEAR * 3)); w *= .8f; continue;}
            {float ratio = in ? 1.5f : 1 / 1.5f, c = -dot(d, n), q = 1 - ratio * ratio * (1 - c * c); if (q < 0) {d = unit(add(d, mul(n, 2 * c))); p = add(p, mul(n, NEAR * 3)); continue;} w *= 1 - fresnel(c, .04f); d = unit(add(mul(d, ratio), mul(n, ratio * c - sqrtf(q)))); p = sub(p, mul(n, NEAR * 3)); in = !in;}
        }
    }
    for (k = 0; k < 5; ++k) {for (i = 1; i < GRID - 1; ++i) for (j = 1; j < GRID - 1; ++j) other[i][j] = (4 * more[i][j] + 2 * (more[i - 1][j] + more[i + 1][j] + more[i][j - 1] + more[i][j + 1]) + more[i - 1][j - 1] + more[i + 1][j - 1] + more[i - 1][j + 1] + more[i + 1][j + 1]) / 16; memcpy(more, other, sizeof(more));}
    if (photons) {float one = photons / ((float)M_PI * R * R) * LAMP.y * (2 * SPAN / GRID) * (2 * SPAN / GRID); for (i = 0; i < GRID; ++i) for (j = 0; j < GRID; ++j) grid[i][j] = fminf(grid[i][j] + .55f * more[i][j] / one, 2.2f);}
}

/* The things: a line for each one, written by jo_ray.py */
static int read_things(const char *name)
{
    FILE *f = fopen(name, "r"); char line[1024], picture[512]; int i;
    if (!f) return 0;
    for (i = 0; i < KNOT_POINTS; ++i) {float t = i * 2 * (float)M_PI / KNOT_POINTS, r = .62f + .27f * cosf(3 * t); knot[i] = v(r * cosf(2 * t), r * sinf(2 * t), .30f * sinf(3 * t));}
    while (count < MOST_THINGS && fgets(line, sizeof(line), f))
    {
        thing t; float yaw, tilt, roll; memset(&t, 0, sizeof(t));
        if (sscanf(line, "%d %d %f %f %f %f %f %f %f %f %f %f %f %f %f %511[^\n]", &t.shape, &t.matter, &t.at.x, &t.at.y, &t.at.z, &t.size, &t.a, &t.b, &yaw, &tilt, &roll, &t.color.x, &t.color.y, &t.color.z, &t.reach, picture) < 15) continue;
        t.cy = cosf(yaw); t.sy = sinf(yaw); t.ct = cosf(tilt); t.st = sinf(tilt); t.cr = cosf(roll); t.sr = sinf(roll);
        if (t.shape == PICTURE)
        {
            FILE *p = fopen(picture, "rb"); t.far = malloc(PICTURE_SIDE * PICTURE_SIDE * sizeof(float));
            if (!p || !t.far || fread(t.far, sizeof(float), PICTURE_SIDE * PICTURE_SIDE, p) != PICTURE_SIDE * PICTURE_SIDE) return 0;
            fclose(p);
        }
        if (t.shape != BALL) only_balls = 0;
        if (t.at.y + t.reach > top) top = t.at.y + t.reach;
        things[count++] = t;
    }
    fclose(f); return 1;
}

int main(int argc, char **argv)
{
    static float out[HEIGHT][WIDTH][FLOATS]; int samples, x, y; FILE *f; vec eye = v(0, EYE_Y, EYE_Z), right = v(1, 0, 0), down = v(0, -cosf(PITCH), -sinf(PITCH)), way = v(0, -sinf(PITCH), cosf(PITCH));
    if (argc != 5 || !read_things(argv[1])) {fprintf(stderr, "JoEngineRayTracer THINGS.TXT OUT.BIN SAMPLES PHOTONS\n"); return 1;}
    samples = atoi(argv[3]); make_light(atoi(argv[4]));
    for (y = 0; y < HEIGHT; ++y) for (x = 0; x < WIDTH; ++x)
    {
        float *o = out[y][x], n = 0; int i, j, k; result c, r; vec keep = {0, 0, 0}, more = {0, 0, 0}; float wide = 0, metal = 0;
#define RAY(A, B) unit(add(add(mul(right, x + (A) - MIDDLE_X), mul(down, y + (B) - MIDDLE_Y)), mul(way, FOCAL)))
        c = trace(eye, RAY(0, 0));
        for (i = 0; i < samples; ++i) for (j = 0; j < samples; ++j)
        {
            r = trace(eye, RAY((i + .5f) / samples - .5f, (j + .5f) / samples - .5f));
            if (r.kind != c.kind) continue;
            /* (a color: the mean of what is seen, not of the light) */
            r.more = v(powf(clampf(r.more.x, 0, 1), 1 / 1.9f), powf(clampf(r.more.y, 0, 1), 1 / 1.9f), powf(clampf(r.more.z, 0, 1), 1 / 1.9f));
            if (c.kind == 1) {float e = (r.x - c.x) * (r.x - c.x) + (r.z - c.z) * (r.z - c.z); wide += fminf(e, 9);}
            keep = add(keep, v(powf(r.keep.x, 1 / 1.9f), powf(r.keep.y, 1 / 1.9f), powf(r.keep.z, 1 / 1.9f))); more = add(more, r.more); metal += r.metal; n += 1;
        }
        if (!n) {n = 1; metal = c.metal; keep = v(powf(c.keep.x, 1 / 1.9f), powf(c.keep.y, 1 / 1.9f), powf(c.keep.z, 1 / 1.9f)); more = v(powf(clampf(c.more.x, 0, 1), 1 / 1.9f), powf(clampf(c.more.y, 0, 1), 1 / 1.9f), powf(clampf(c.more.z, 0, 1), 1 / 1.9f));}
        k = 0; o[k++] = c.kind; o[k++] = c.x; o[k++] = c.z; o[k++] = keep.x / n; o[k++] = keep.y / n; o[k++] = keep.z / n; o[k++] = more.x / n; o[k++] = more.y / n; o[k++] = more.z / n; o[k++] = sqrtf(wide / n / 2); o[k++] = metal / n;
    }
    f = fopen(argv[2], "wb"); if (!f || fwrite(out, sizeof(out), 1, f) != 1) return 1;
    return fclose(f) != 0;
}
