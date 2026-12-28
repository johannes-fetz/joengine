/** @file pc_3d_loops.h
 *  @brief The assembly loops of 3d.c in C (JO_PC). Included by 3d.c where each one stands, one part at a time.
 *  They follow the assembly step by step: meant to give the same vertices.
 */
#if defined(JO_PC_3D_TRANSFORM)

/* The FINISH macro: k = pd / z, the screen position, its outcode, the packed vertex */
static void     jo_pc_project(const jo_3d_transform_params * const k, jo_3d_vertex * const out, const jo_fixed vx, const jo_fixed vy, const jo_fixed vz)
{
    const int   q = __jo_pc_div64(k->pd_high, k->pd_low, vz);
    const long long px = (long long)vx * q, py = (long long)vy * q;
    const int   x = (int)(px >> 32) + k->cx;
    const int   y = (int)(py >> 32) + k->cy;
    int         code = 0;

    if (x < 0)
        code |= JO_3D_CODE_LEFT | (x < -k->guard ? JO_3D_CODE_GUARD : 0);
    else if (x > k->right)
        code |= JO_3D_CODE_RIGHT | (x > k->right_guard ? JO_3D_CODE_GUARD : 0);
    if (y < 0)
        code |= JO_3D_CODE_TOP | (y < -k->guard ? JO_3D_CODE_GUARD : 0);
    else if (y > k->bottom)
        code |= JO_3D_CODE_BOTTOM | (y > k->bottom_guard ? JO_3D_CODE_GUARD : 0);
    if ((code & JO_3D_CODE_GUARD) && (x > k->far || x < -k->far || y > k->far || y < -k->far))
    {
        // Very far outside: the view space position in the parallel array
        jo_3d_view_position *view = (jo_3d_view_position *)((char *)out + k->view_delta);

        view->x = vx;
        view->y = vy;
        code |= JO_3D_CODE_VIEW;
    }
    out->xy = (int)(((unsigned int)x << 16) | ((unsigned int)y & 0xFFFF));
    out->zc = (vz & ~JO_3D_CODE_MASK) | code;
    __jo_pc_vertex(out->xy, out->zc, (unsigned int)px, (unsigned int)py);
}

static void     jo_pc_vertex(const jo_3d_transform_params * const k, jo_3d_vertex * const out, const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    if (z <= k->near_z)
    {
        __jo_3d_project_slow(k, out, x, y, z);
        __jo_pc_vertex_behind();
    }
    else
        jo_pc_project(k, out, x, y, z);
}

void            __jo_3d_transform_loop(const jo_fixed columns[9], const jo_pos3D_fixed *in, jo_3d_vertex *out, const jo_3d_transform_params * const k)
{
    for (; in < k->end; ++in, ++out)
        jo_pc_vertex(k, out, (jo_fixed)(__jo_pc_mac(&in->x, columns, 3, 1) >> 16) + k->tx,
                     (jo_fixed)(__jo_pc_mac(&in->x, columns + 3, 3, 1) >> 16) + k->ty,
                     (jo_fixed)(__jo_pc_mac(&in->x, columns + 6, 3, 1) >> 16) + k->tz);
}

extern void     __jo_3d_project_loop(const jo_fixed *unused, const jo_fixed *in, jo_3d_vertex *out, const jo_3d_transform_params * const k);
void            __jo_3d_project_loop(const jo_fixed *unused, const jo_fixed *in, jo_3d_vertex *out, const jo_3d_transform_params * const k)
{
    (void)unused;
    for (; in < (const jo_fixed *)k->end; in += 3, ++out)
        jo_pc_vertex(k, out, in[0] + k->tx, in[1] + k->ty, in[2] + k->tz);
}

#elif defined(JO_PC_3D_GRID)

void            __jo_3d_grid_project_loop(const jo_fixed (* const view)[3], const int count, jo_3d_vertex * const out, const jo_3d_grid_projection * const k)
{
    const char  *in = (const char *)view;
    char        *to = (char *)out;
    int         i;

    for (i = 0; i < count; ++i, in += k->view_step, to += k->out_step)
    {
        const jo_fixed  *p = (const jo_fixed *)in;
        jo_3d_vertex    *v = (jo_3d_vertex *)to;
        const jo_fixed  z = p[2] >= k->clamp_z ? p[2] : k->clamp_z;
        const int       q = __jo_pc_div64(k->pd_high, k->pd_low, z);
        const long long px = (long long)p[0] * q, py = (long long)p[1] * q;
        int             x = (int)(px >> 32) + k->cx;
        int             y = (int)(py >> 32) + k->cy;
        int             code = 0;

        if (x < 0 || x > k->right)
            code |= x < 0 ? JO_3D_CODE_LEFT : JO_3D_CODE_RIGHT;
        if (y < 0 || y > k->bottom)
            code |= y < 0 ? JO_3D_CODE_TOP : JO_3D_CODE_BOTTOM;
        if (code && (x > k->far_right || x < k->far_left || y > k->far_bottom || y < k->far_top))
        {
            x = JO_MAX(JO_MIN(x, k->far_right), k->far_left);
            y = JO_MAX(JO_MIN(y, k->far_bottom), k->far_top);
            if (p[2] > k->near_z)
                code |= JO_3D_CODE_GUARD;
        }
        if (p[2] <= k->near_z)
            code |= JO_3D_CODE_NEAR;
        v->xy = (int)(((unsigned int)x << 16) | ((unsigned int)y & 0xFFFF));
        v->zc = (z & ~JO_3D_CODE_MASK) | code;
        __jo_pc_vertex(v->xy, v->zc, (unsigned int)px, (unsigned int)py);
    }
}

#elif defined(JO_PC_3D_POLYGONS)

/* The assembly is a fast path for the common polygons: jo's C function draws any of them (the others already go there) */
bool            __jo_3d_polygon_loop(const jo_3d_polygon_loop * const k, const void *indexes, const jo_3d_polygon_attribute *a)
{
    const char  *i;

    for (i = (const char *)indexes; i < (const char *)k->end; i += k->index_stride, ++a)
        if (!__jo_3d_loop_polygon_slow(k, a))
            return (false);
    return (true);
}

#endif
