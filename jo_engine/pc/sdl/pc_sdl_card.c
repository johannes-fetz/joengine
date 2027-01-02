/** @file pc_sdl_card.c
 *  @brief The graphics card, by OpenGL 3.3: it draws the frame of the VDP1 with many dots for one of the Saturn, puts it with the
 *         screens of the VDP2, and adds the light of a computer of today (pc_card.c, pc_vdp2.c give it all it needs)
 *
 *  It draws in pictures of its own, and the last one comes back to the memory: the window, the menu and the files get it as when the
 *  processor has drawn it. Anything missing on this computer: pc_card_there() says no, for ever, and the processor draws.
 */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "pc_sdl.h"
#include <SDL_opengl.h>
#include <SDL_opengl_glext.h>

/* The functions of OpenGL after its version 1, asked for one by one */
#define FUNCTIONS(F) \
    F(PFNGLCREATESHADERPROC, CreateShader) F(PFNGLSHADERSOURCEPROC, ShaderSource) F(PFNGLCOMPILESHADERPROC, CompileShader) \
    F(PFNGLGETSHADERIVPROC, GetShaderiv) F(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog) F(PFNGLCREATEPROGRAMPROC, CreateProgram) \
    F(PFNGLATTACHSHADERPROC, AttachShader) F(PFNGLLINKPROGRAMPROC, LinkProgram) F(PFNGLGETPROGRAMIVPROC, GetProgramiv) \
    F(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog) F(PFNGLUSEPROGRAMPROC, UseProgram) F(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation) \
    F(PFNGLUNIFORM1IPROC, Uniform1i) F(PFNGLUNIFORM1FPROC, Uniform1f) F(PFNGLUNIFORM2FPROC, Uniform2f) F(PFNGLUNIFORM1FVPROC, Uniform1fv) F(PFNGLUNIFORM4FVPROC, Uniform4fv) F(PFNGLUNIFORM1IVPROC, Uniform1iv) \
    F(PFNGLGENVERTEXARRAYSPROC, GenVertexArrays) F(PFNGLBINDVERTEXARRAYPROC, BindVertexArray) F(PFNGLGENBUFFERSPROC, GenBuffers) \
    F(PFNGLBINDBUFFERPROC, BindBuffer) F(PFNGLBUFFERDATAPROC, BufferData) F(PFNGLVERTEXATTRIBPOINTERPROC, VertexAttribPointer) \
    F(PFNGLENABLEVERTEXATTRIBARRAYPROC, EnableVertexAttribArray) F(PFNGLGENFRAMEBUFFERSPROC, GenFramebuffers) \
    F(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer) F(PFNGLFRAMEBUFFERTEXTURE2DPROC, FramebufferTexture2D) \
    F(PFNGLCHECKFRAMEBUFFERSTATUSPROC, CheckFramebufferStatus) F(PFNGLTEXIMAGE2DMULTISAMPLEPROC, TexImage2DMultisample) \
    F(PFNGLTEXIMAGE3DPROC, TexImage3D) F(PFNGLTEXSUBIMAGE3DPROC, TexSubImage3D) F(PFNGLACTIVETEXTUREPROC, ActiveTexture) \
    F(PFNGLDRAWBUFFERSPROC, DrawBuffers) F(PFNGLCOLORMASKIPROC, ColorMaski) F(PFNGLENABLEIPROC, Enablei) F(PFNGLDISABLEIPROC, Disablei) \
    F(PFNGLCLEARBUFFERFVPROC, ClearBufferfv) F(PFNGLBLENDFUNCSEPARATEPROC, BlendFuncSeparate) F(PFNGLBLENDEQUATIONPROC, BlendEquation) F(PFNGLGETBUFFERSUBDATAPROC, GetBufferSubData) F(PFNGLGETSTRINGIPROC, GetStringi) \
    F(PFNGLGENRENDERBUFFERSPROC, GenRenderbuffers) F(PFNGLBINDRENDERBUFFERPROC, BindRenderbuffer) F(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, RenderbufferStorageMultisample) \
    F(PFNGLFRAMEBUFFERRENDERBUFFERPROC, FramebufferRenderbuffer) F(PFNGLGENQUERIESPROC, GenQueries) F(PFNGLQUERYCOUNTERPROC, QueryCounter) F(PFNGLGETQUERYOBJECTUI64VPROC, GetQueryObjectui64v) \
    F(PFNGLBLITFRAMEBUFFERPROC, BlitFramebuffer) F(PFNGLFENCESYNCPROC, FenceSync) F(PFNGLCLIENTWAITSYNCPROC, ClientWaitSync) F(PFNGLDELETESYNCPROC, DeleteSync)
#define FIRST_FUNCTIONS(F) \
    F(const GLubyte *, GetString, (GLenum)) F(GLenum, GetError, (void)) F(void, GetIntegerv, (GLenum, GLint *)) F(void, Enable, (GLenum)) \
    F(void, Disable, (GLenum)) F(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) F(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) F(void, GenTextures, (GLsizei, GLuint *)) \
    F(void, BindTexture, (GLenum, GLuint)) F(void, TexParameteri, (GLenum, GLenum, GLint)) \
    F(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    F(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
    F(void, DrawElements, (GLenum, GLsizei, GLenum, const void *)) F(void, DrawArrays, (GLenum, GLint, GLsizei)) \
    F(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) F(void, LogicOp, (GLenum)) F(void, PixelStorei, (GLenum, GLint)) \
    F(void, Flush, (void)) F(void, Finish, (void)) F(void, DepthFunc, (GLenum)) F(void, DepthMask, (GLboolean)) F(GLboolean, IsTexture, (GLuint))

#define MEMBER(TYPE, NAME)  TYPE NAME;
#define FIRST_MEMBER(TYPE, NAME, ARGUMENTS) TYPE (APIENTRY *NAME) ARGUMENTS;
static struct { FUNCTIONS(MEMBER) FIRST_FUNCTIONS(FIRST_MEMBER) } gl;

/*
** The programs of the card. The places of the textures
*/
enum { VRAM, COMMANDS, NUMBERS, COLOR, NUMBER, VEIL, DEPTH, LIGHT, EMPTY, CHANGE, ONE, TWO, THREE, FOUR, MEMORY, PALETTE, PLACES, SEEN, LAYER_COLOR, LAYER_NUMBER, SUN_SEES, SHIFTS, LAMPS_SEE, AIRS, LETTERS, ATLAS, UNITS };
static const char * const unit_names[UNITS] = {"vram", "commands", "numbers", "color_of", "number_of", "veil_of", "depth_of", "light_of", "empty", "change",
                                               "one", "two", "three", "four", "memory", "palette", "places", "seen", "layer_color", "layer_number", "sun_sees", "shifts", "lamps_see", "airs", "letters", "atlas"};
#define VRAM_WIDTH      1024
#define VRAM_HEIGHT     256
#define VRAM_TEXEL      2           // bytes
#define COMMANDS_WIDTH  1024        // texels: 4 for a command
#define COMMANDS_HEIGHT (PC_CARD_COMMANDS * 4 / COMMANDS_WIDTH)
#define NUMBERS_SIDE    256
#define PALETTE_WIDTH   2048
#define TARGETS         5           // color, number, veil, depth, light

#define VERSION         "#version 330 core\n"

static const char       draw_vertex[] = VERSION
    "layout(location = 0) in vec3 place; layout(location = 1) in vec2 texel; layout(location = 2) in vec3 shade; layout(location = 3) in float command;\n"
    "uniform isampler2D commands; uniform vec2 size, shake; uniform float quads;\n"
    "out vec2 at; out vec3 lit; out float far; flat out int number; out float gl_ClipDistance[4];\n"
    "void main() {\n"
    "  number = int(command + 0.5);\n"
    "  ivec4 room = texelFetch(commands, ivec2(number * 4 % 1024 + 1, number * 4 / 1024), 0);\n"
    "  gl_ClipDistance[0] = (place.x - float(room.x)) * place.z; gl_ClipDistance[1] = (place.y - float(room.y)) * place.z;\n"
    "  gl_ClipDistance[2] = (float(room.z) - place.x) * place.z; gl_ClipDistance[3] = (float(room.w) - place.y) * place.z;\n"
    "  at = texel; lit = shade; far = place.z;\n"
         // its place in the order of the drawing, as a depth: see draw_sorted()
    "  gl_Position = vec4(vec3(place.xy / size, float(gl_VertexID / 4 + 1) / quads) * 2.0 - 1.0, 1.0) * place.z; gl_Position.xy += shake / size * 2.0 * place.z;\n"
    "}\n";

/* The 3D as the sun sees it: how near to it. What isn't of the 3D is out of the picture */
static const char       sun_vertex[] = VERSION
    "layout(location = 0) in vec3 place; layout(location = 1) in vec2 texel; layout(location = 3) in float command;\n"
    "uniform isampler2D commands; uniform vec2 size; uniform vec4 view, sun_map[3], inner;\n"
    "out vec2 at; out vec3 lit; out float far; flat out int number;\n"
    "void main() {\n"
    "  number = int(command + 0.5); at = texel; lit = vec3(0.0); far = place.z;\n"
    "  vec4 room = vec4(texelFetch(commands, ivec2(number * 4 % 1024 + 1, number * 4 / 1024), 0)); bool other = room.x >= inner.z || room.z <= inner.x || room.y >= inner.w || room.w <= inner.y;\n"
    "  int flags = texelFetch(commands, ivec2(number * 4 % 1024, number * 4 / 1024), 0).z >> 16;\n"
    "  vec4 p = vec4((place.xy / size * view.zw - view.xy) * place.z, place.z, 1.0);\n"
    "  gl_Position = (flags & 2) == 0 || other ? vec4(2.0, 2.0, 2.0, 1.0) : vec4(dot(sun_map[0], p), dot(sun_map[1], p), dot(sun_map[2], p), 1.0);\n"
    "}\n";

/* The same as a lamp sees it, one of the 6 ways around it. face: the axis, and which way along it */
static const char       lamp_vertex[] = VERSION
    "layout(location = 0) in vec3 place; layout(location = 1) in vec2 texel; layout(location = 3) in float command;\n"
    "uniform isampler2D commands; uniform vec2 size; uniform vec4 view, lamp, face, inner;\n"
    "out vec2 at; out vec3 lit; out float far; flat out int number;\n"
    "void main() {\n"
    "  number = int(command + 0.5); at = texel; lit = vec3(0.0); far = place.z;\n"
    "  vec4 room = vec4(texelFetch(commands, ivec2(number * 4 % 1024 + 1, number * 4 / 1024), 0)); bool other = room.x >= inner.z || room.z <= inner.x || room.y >= inner.w || room.w <= inner.y;\n"
    "  int flags = texelFetch(commands, ivec2(number * 4 % 1024, number * 4 / 1024), 0).z >> 16, a = int(face.x);\n"
    "  vec3 p = vec3((place.xy / size * view.zw - view.xy) * place.z, place.z) - lamp.xyz; float ahead = p[a] * face.y, near = face.z;\n"
    "  gl_Position = (flags & 2) == 0 || other ? vec4(2.0, 2.0, 2.0, 1.0) : vec4(p[(a + 1) % 3], p[(a + 2) % 3], ((lamp.w + near) * ahead - 2.0 * lamp.w * near) / (lamp.w - near), ahead);\n"
    "}\n";

/* The outlines of a drawing made for big dots: a letter, a cloud. Where the dots draw a stair, the slope they stand for (at 45
   degrees, or 1 dot for 2) cuts them, and each side keeps its color: rounder, not softer. dot_of(): a dot, no alpha: nothing there.
   The answer: how much of the dot `other` is seen in the dot e at f (0 to 1), soft: the size of a dot of the picture */
#define ROUNDED \
    "float apart(vec4 a, vec4 b) { vec3 d = a.rgb - b.rgb; float y = dot(d, vec3(0.299, 0.587, 0.114)); return abs(y) + abs(d.b - y) * 0.1 + abs(d.r - y) * 0.12 + abs(a.a - b.a) * 2.0; }\n" \
    "bool near(vec4 a, vec4 b) { return apart(a, b) < 0.06; }\n" \
    "float rounded(ivec2 e, vec2 f, float soft, out ivec2 other) {\n" \
    "  const ivec2 ways[5] = ivec2[5](ivec2(1, 0), ivec2(0, 1), ivec2(-1, 0), ivec2(0, -1), ivec2(1, 0)); float best = 0.0; other = e;\n" \
    "  vec4 E = dot_of(e), s[4]; for (int k = 0; k < 4; ++k) s[k] = dot_of(e + ways[k]);\n" \
    "  if (near(E, s[0]) && near(E, s[1]) && near(E, s[2]) && near(E, s[3])) return 0.0;\n" \
    "  for (int k = 0; k < 4; ++k) {\n" \
    "    ivec2 X = ways[k], Y = ways[k + 1]; float u = dot(f - 0.5, vec2(X)) + 0.5, v = dot(f - 0.5, vec2(Y)) + 0.5; if (max(u, v) < 0.5 - soft || u + v < 1.0 - soft) continue;\n" \
    "    vec4 F = s[k], H = s[(k + 1) & 3], D = s[(k + 2) & 3], B = s[(k + 3) & 3]; if (near(E, F) || near(E, H)) continue;\n" \
    "    vec4 I = dot_of(e + X + Y), C = dot_of(e + X - Y), G = dot_of(e - X + Y), F4 = dot_of(e + X * 2), H5 = dot_of(e + Y * 2), I4 = dot_of(e + X * 2 + Y), I5 = dot_of(e + X + Y * 2);\n" \
    "    float along = apart(E, C) + apart(E, G) + apart(I, H5) + apart(I, F4) + 4.0 * apart(H, F), over = apart(H, D) + apart(H, I5) + apart(F, I4) + apart(F, B) + 4.0 * apart(E, I);\n" \
    "    if (along >= over) continue;\n" \
    "    if (!((!near(F, B) && !near(F, C)) || (!near(H, D) && !near(H, G)) || (near(E, I) && ((!near(F, F4) && !near(F, I4)) || (!near(H, H5) && !near(H, I5)))) || near(E, G) || near(E, C))) continue;\n" \
    "    float w = smoothstep(1.5 - soft, 1.5 + soft, u + v), fg = apart(F, G), hc = apart(H, C);\n" \
    "    if (2.0 * fg <= hc && !near(E, G) && !near(D, G)) w = max(w, smoothstep(1.0 - soft, 1.0 + soft, v + 0.5 * u));\n" \
    "    if (fg >= 2.0 * hc && !near(E, C) && !near(B, C)) w = max(w, smoothstep(1.0 - soft, 1.0 + soft, u + 0.5 * v));\n" \
    "    if (w > best) { best = w; other = e + (apart(E, F) <= apart(E, H) ? X : Y); }\n" \
    "  }\n" \
    "  return best;\n" \
    "}\n"

/* Between the dots of a picture made for big ones: a curve through 16 of them, longer the way that its outlines go. Never a color that the
   nearest ones don't have between them, no halo beside an edge. The alpha: how much there is of something. A dot alone has no way: the
   ways of the 4 nearest ones count nearly the same */
#define FINER(DOT) \
    "vec4 around[16];\n" /* (the dots that finer() has read) */ \
    "vec4 finer(vec2 p) {\n" \
    "  vec2 q = p - 0.5, f = fract(q); ivec2 b = ivec2(floor(q)); float l[16]; bool even = true; const int inner[4] = int[4](5, 6, 9, 10);\n" \
    "  for (int n = 0; n < 16; ++n) { around[n] = " DOT "(b + ivec2(n & 3, n >> 2) - 1); l[n] = around[n].a > 0.0 ? dot(around[n].rgb, vec3(0.299, 0.587, 0.114)) : -0.5; even = even && around[n] == around[0]; }\n" \
    "  if (even) return around[0];\n" \
    "  float xx = 0.0, xy = 0.0, yy = 0.0; vec3 low = vec3(1.0), high = vec3(0.0);\n" \
    "  for (int k = 0; k < 4; ++k) {\n" \
    "    int n = inner[k]; float w = mix(((k & 1) == 0 ? 1.0 - f.x : f.x) * (k < 2 ? 1.0 - f.y : f.y), 0.25, 0.8); vec2 g = vec2(l[n + 1] - l[n - 1], l[n + 4] - l[n - 4]) * 0.5;\n" \
    "    xx += w * g.x * g.x; xy += w * g.x * g.y; yy += w * g.y * g.y; if (around[n].a > 0.0) { low = min(low, around[n].rgb); high = max(high, around[n].rgb); }\n" \
    "  }\n" \
    "  vec2 twice = vec2(xx - yy, 2.0 * xy); float one_way = clamp(length(twice) / (xx + yy + 0.0002), 0.0, 1.0), turn = twice == vec2(0.0) ? 0.0 : 0.5 * atan(twice.y, twice.x), all = 0.0; vec2 a = vec2(cos(turn), sin(turn)); vec4 sum = vec4(0.0);\n" \
    "  for (int n = 0; n < 16; ++n) {\n" \
    "    vec2 d = vec2(n & 3, n >> 2) - 1.0 - f; d = vec2(dot(d, a) * (1.0 + 0.15 * one_way), (d.y * a.x - d.x * a.y) * (1.0 - 0.55 * one_way));\n" \
    "    float r = min(dot(d, d), 4.0), u = 0.4 * r - 1.0, v = 0.25 * r - 1.0, w = (1.5625 * u * u - 0.5625) * v * v; sum += vec4(around[n].rgb, 1.0) * around[n].a * w; all += w;\n" \
    "  }\n" \
    "  if (low.r > high.r || sum.a <= 0.0) return vec4(0.0);\n" \
    "  return vec4(clamp(sum.rgb / sum.a, low, high), clamp(sum.a / all, 0.0, 1.0));\n" \
    "}\n"

/* The letters of the font of the engine, kept as how far each dot is from their outline. in_cell(): how far the place p of a cell of 8 x 8 dots
   is inside its letter, in the dots they are kept in */
#define LETTERS_IN_A_ROW 16
#define LETTERS_FIRST   32
#define LETTERS_ROWS    6
#define LETTERS_WIDTH   (LETTERS_IN_A_ROW * PC_TEXT_LETTER_SIDE)
#define LETTERS_HEIGHT  (LETTERS_ROWS * PC_TEXT_LETTER_SIDE)
#define SHADES_AT       (LETTERS_HEIGHT + PC_TEXT_LAYERS * PC_TEXT_LINES)
#define TEXT_ROWS       (SHADES_AT + PC_TEXT_SHADES)       // the letters, the cells of the text, its shades
#define PC_LETTER_OTHER 'z'         // takes the place of the backslash
#define NUMBER_TEXT(N) NUMBER_TEXT_OF(N)
#define NUMBER_TEXT_OF(N) #N
#define LETTERS_OF_FONT \
    "uniform sampler2D letters;\n" \
    "const int side = " NUMBER_TEXT(PC_TEXT_LETTER_SIDE) ", in_a_row = 16, first_letter = 32; const float reach = " NUMBER_TEXT(PC_TEXT_LETTER_REACH) ".0, dot_size = " NUMBER_TEXT(PC_TEXT_LETTER_DOT) ".0, around_it = " NUMBER_TEXT(PC_TEXT_LETTER_AROUND) ".0;\n" \
    "float outline(int letter, vec2 p) {\n" \
    "  if (any(lessThan(p, vec2(0.5))) || any(greaterThan(p, vec2(float(side) - 0.5)))) return -reach;\n" \
    "  ivec2 at = ivec2((letter - first_letter) % in_a_row, (letter - first_letter) / in_a_row) * side; vec2 q = p - 0.5, f = fract(q); ivec2 b = at + ivec2(floor(q));\n" \
    "  return (mix(mix(texelFetch(letters, b, 0).r, texelFetch(letters, b + ivec2(1, 0), 0).r, f.x), mix(texelFetch(letters, b + ivec2(0, 1), 0).r, texelFetch(letters, b + 1, 0).r, f.x), f.y) * 2.0 - 1.0) * reach;\n" \
    "}\n" \
    "float in_cell(int letter, vec2 p) { return outline(letter, p * dot_size + around_it); }\n"

/* As texel() and plot() of pc_vdp1.c. A number: 2 bytes; a color of RGB has its top bit, and 0.5 in alpha, for the mix */
#define DRAW_FRAGMENT(SORT) VERSION \
    "#extension GL_ARB_sample_shading : enable\n" SORT DRAW_BODY
#define DRAW_BODY \
    "in vec2 at; in vec3 lit; in float far; flat in int number;\n" \
    "\n#ifdef PLAIN\nconst int kind = 0, eyes = 0, adding = 0;\n#else\nuniform int kind, eyes, adding;\n#endif\n" \
    "uniform sampler2D atlas; uniform isampler2D commands; uniform usampler2D vram, numbers; uniform int fine, samples, of_bytes, smooth_screens, details; uniform float scale; uniform vec4 water, view; uniform vec2 size;\n" \
    "layout(location = 0) out vec4 out_color; layout(location = 1) out vec2 out_number; layout(location = 2) out vec4 out_veil;\n" \
    "layout(location = 3) out float out_depth; layout(location = 4) out vec4 out_light;\n" \
         /* (2 bytes in a texel, the addresses of the VDP1 are even) */ \
    "uvec2 pair(uint a) { a &= 0x7FFFFu; return texelFetch(vram, ivec2(a >> 1 & 1023u, a >> 11), 0).rg; }\n" \
    "uint read8(uint a) { uvec2 p = pair(a); return (a & 1u) != 0u ? p.y : p.x; }\n" \
    "uint read16(uint a) { uvec2 p = pair(a); return p.x << 8 | p.y; }\n" \
    "vec3 rgb(uint c) { return vec3(float(c & 31u), float(c >> 5 & 31u), float(c >> 10 & 31u)) * 8.0 / 255.0; }\n" \
    "uint kept() { return of_bytes != 0 ? 0xFFu : 0xFFFFu; }\n" \
    "ivec4 t; uint pmod; int width, height, tiles = 0, step_of, light_on = 0; ivec2 one_tile, corner; bool decoded = false, numbered = false;\n#ifdef PLAIN\nconst int allowed = 8343;\n#else\nconst int allowed = 0xFFFF;\n#endif\n" \
    "bool texel(ivec2 p, out uint c) {\n" \
    "  p = clamp(p, ivec2(0), ivec2(width - 1, height - 1));\n" \
    "  if (decoded) { vec4 d = texelFetch(atlas, corner + p, 0); uvec3 n = uvec3(d.rgb * 31.875 + 0.5); c = 0x8000u | n.x | n.y << 5 | n.z << 10; return d.a > 0.5; }\n" \
    "\n#ifdef PLAIN\n  c = 0u; return false;\n#else\n" \
    "  uint mode = pmod >> 3 & 7u, i = uint(p.y * width + p.x), v; bool clear = (pmod & 0x40u) == 0u, ends = (pmod & 0x80u) == 0u; uint from = uint(t.x);\n" \
         /* a picture in tiles, one after the other: see PC_CARD_SHINY */ \
    "  if (tiles > 0) { ivec2 q = p / one_tile; p -= q * one_tile; from += uint((q.y * tiles + q.x) * step_of); i = uint(p.y * one_tile.x + p.x); }\n" \
    "  c = 0u;\n" \
    "  if (mode < 2u) {\n" \
    "    v = read8(from + (i >> 1)); v = (i & 1u) != 0u ? v & 15u : v >> 4;\n" \
    "    if ((clear && v == 0u) || (ends && v == 15u)) return false;\n" \
    "    c = mode == 0u ? (uint(t.w) & 0xFFF0u) | v : read16(uint(t.w) * 8u + v * 2u) & kept(); return true;\n" \
    "  }\n" \
    "  if (mode < 5u) {\n" \
    "    v = read8(from + i);\n" \
    "    if ((clear && v == 0u) || (ends && v == 255u)) return false;\n" \
    "    uint mask = mode == 2u ? 63u : mode == 3u ? 127u : 255u; c = (uint(t.w) & (0xFFFFu ^ mask)) | (v & mask); return true;\n" \
    "  }\n" \
    "  c = read16(from + i * 2u); if ((clear && (c & 0xC000u) == 0u) || (ends && c == 0x7FFFu)) return false; c &= kept(); return true;\n" \
    "\n#endif\n" \
    "}\n" \
         /* a color of a palette too: a number of the frame buffer, as the VDP2 shows it */ \
    "uint known = 0u;\n" \
    "vec3 color_of_texel(uint c) { if ((c & 0x8000u) != 0u) return rgb(c); known = c; uint n = texelFetch(numbers, ivec2(c & 255u, c >> 8), 0).r; return vec3(float(n >> 16 & 255u), float(n >> 8 & 255u), float(n & 255u)) / 255.0; }\n" \
    "void smooth_add(vec2 p, inout vec4 sum) {\n"        /* four texels as one; one that isn't drawn leaves its part to the others */ \
    "  if (decoded || (numbered && known != 0u)) { sum += textureLod(atlas, (vec2(corner) + clamp(p, vec2(0.5), vec2(width, height) - 0.5)) / " NUMBER_TEXT(PC_ATLAS_SIDE) ".0, 0.0); return; }\n" \
    "  vec2 q = p - 0.5, f = fract(q); ivec2 b = ivec2(floor(q)); uint c;\n" \
    "  if (texel(b, c)) sum += vec4(color_of_texel(c), 1.0) * (1.0 - f.x) * (1.0 - f.y);\n" \
    "  if (texel(b + ivec2(1, 0), c)) sum += vec4(color_of_texel(c), 1.0) * f.x * (1.0 - f.y);\n" \
    "  if (texel(b + ivec2(0, 1), c)) sum += vec4(color_of_texel(c), 1.0) * (1.0 - f.x) * f.y;\n" \
    "  if (texel(b + ivec2(1, 1), c)) sum += vec4(color_of_texel(c), 1.0) * f.x * f.y;\n" \
    "}\n" \
         /* the same with 16 texels, rounder: a halo, a shadow */ \
    "vec4 parts(float f) { vec4 n = vec4(1.0, 2.0, 3.0, 4.0) - f, c = n * n * n; float a = c.x, b = c.y - 4.0 * c.x, d = c.z - 4.0 * c.y + 6.0 * c.x; return vec4(a, b, d, 6.0 - a - b - d) / 6.0; }\n" \
    "vec4 softest(vec2 p) {\n" \
    "  vec2 q = p - 0.5, f = fract(q); ivec2 b = ivec2(floor(q)); vec4 across = parts(f.x), down = parts(f.y), sum = vec4(0.0); uint c;\n" \
    "  for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) { ivec2 o = b + ivec2(i, j) - 1; if (all(greaterThanEqual(o, ivec2(0))) && o.x < width && o.y < height && texel(o, c)) sum += vec4(color_of_texel(c), 1.0) * across[i] * down[j]; }\n" \
    "  return sum;\n" \
    "}\n" \
         /* a halo, a flame of a layer of lights: what isn't drawn is black, no light has an outline. The 32 levels of a color make rings when it */ \
         /* fades slowly: the texels around that differ by a level or so are one with it */ \
    "vec4 light_of(vec2 p) {\n" \
    "  vec4 here = softest(p), sum = here * 0.3; float weight = 0.3; vec2 q = p - 0.5, f = fract(q); ivec2 b = ivec2(floor(q)); uint c;\n" \
    "  for (int j = -3; j <= 4; ++j) for (int i = -3; i <= 4; ++i) {\n" \
    "    vec2 d = vec2(i, j) - f; float near = max(1.0 - dot(d, d) / 14.0, 0.0); ivec2 o = b + ivec2(i, j); if (near <= 0.0) continue;\n" \
    "    vec4 one = all(greaterThanEqual(o, ivec2(0))) && o.x < width && o.y < height && texel(o, c) ? vec4(rgb(c), 1.0) : vec4(0.0); vec3 apart = abs(one.rgb - here.rgb);\n" \
    "    float w = near * near * (1.0 - smoothstep(0.03, 0.07, max(apart.r, max(apart.g, apart.b)))); sum += one * w; weight += w;\n" \
    "  }\n" \
    "  return sum / weight;\n" \
    "}\n" \
         /* the outline of a leaf, of a trunk: a curve through its big texels, not the stairs that they make. How much of the dot is in it */ \
    "float inside_of(vec2 p, vec2 dx, vec2 dy) {\n" \
    "  vec2 q = p - 0.5, f = fract(q); ivec2 b = ivec2(floor(q)); vec4 across = parts(f.x), down = parts(f.y), next_x = parts(max(f.x - 0.05, 0.0)), next_y = parts(max(f.y - 0.05, 0.0)), last_x = parts(min(f.x + 0.05, 1.0)), last_y = parts(min(f.y + 0.05, 1.0));\n" \
    "  float all = 0.0; vec2 slope = vec2(0.0); uint c;\n" \
    "  for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) if (texel(b + ivec2(i, j) - 1, c)) { all += across[i] * down[j]; slope += vec2((last_x[i] - next_x[i]) * down[j], across[i] * (last_y[j] - next_y[j])); }\n" \
    "  slope /= vec2(min(f.x + 0.05, 1.0) - max(f.x - 0.05, 0.0), min(f.y + 0.05, 1.0) - max(f.y - 0.05, 0.0));\n" \
    "  return (all - 0.42) / max(length(vec2(dot(slope, dx), dot(slope, dy))), 0.01) + 0.5;\n" \
    "}\n" \
         /* a color of the frame buffer: RGB, or a number, then as the VDP2 shows it */ \
    "vec4 dot_of(ivec2 p) {\n" \
    "  if ((decoded || numbered) && all(greaterThanEqual(p, ivec2(0))) && p.x < width && p.y < height) return texelFetch(atlas, corner + p, 0);\n" \
    "  uint c; if (any(lessThan(p, ivec2(0))) || p.x >= width || p.y >= height || !texel(p, c)) return vec4(0.0); if ((c & 0x8000u) != 0u) return vec4(rgb(c), 1.0);\n" \
    "  uint n = texelFetch(numbers, ivec2(c & 255u, c >> 8), 0).r; return vec4(float(n >> 16 & 255u), float(n >> 8 & 255u), float(n & 255u), 255.0) / 255.0;\n" \
    "}\n" \
    ROUNDED \
    "vec4 dot_inside(ivec2 p) { return dot_of(clamp(p, ivec2(0), ivec2(width, height) - 1)); }\n" \
    FINER("dot_inside") \
         /* a sprite: its colors between its dots, when they are of the same sort. The nearest one that is drawn tells the number. Its sides */ \
         /* go on over the end of the picture: another sprite can be beside it */ \
    "bool is_fine(vec2 p, inout uint c) {\n" \
    "  if (kind == 3) return false; vec2 q = p - 0.5, f = fract(q); ivec2 b = ivec2(floor(q)); float most = -1.0; uint d, sort = 99u;\n" \
    "  for (int k = 0; k < 4; ++k) {\n" \
    "    if (!texel(b + ivec2(k & 1, k >> 1), d)) continue; uint own = (d & 0x8000u) != 0u ? 98u : texelFetch(numbers, ivec2(d & 255u, d >> 8), 0).r >> 24; if (sort != 99u && own != sort) return false; sort = own;\n" \
    "    float w = ((k & 1) == 0 ? 1.0 - f.x : f.x) * (k < 2 ? 1.0 - f.y : f.y); if (w > most) { most = w; c = d; }\n" \
    "  }\n" \
    "  return sort != 99u && (sort == 98u || (kind == 0 && (pmod & 4u) == 0u && sort < 15u));\n" \
    "}\n" \
         /* a texture seen from near: between its texels as finer() does, and a grain smaller than them, as strong as they differ from each */ \
         /* other: a wood, a sand, a wall have one, a paint has none, the outline of a letter neither */ \
    "float chance(vec2 i) { vec3 q = fract(vec3(i.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }\n" \
    "float bumps(vec2 p) { vec2 i = floor(p), f = p - i; f *= f * (3.0 - 2.0 * f); return mix(mix(chance(i), chance(i + vec2(1.0, 0.0)), f.x), mix(chance(i + vec2(0.0, 1.0)), chance(i + 1.0), f.x), f.y) - 0.5; }\n" \
    "vec3 detailed(vec2 p, float size, vec3 plain) {\n" \
    "  vec4 seen = finer(p); if (seen.a < 0.5) return plain; vec2 f = fract(p - 0.5); vec4 across = parts(f.x), down = parts(f.y); float all = 0.0, mean = 0.0, squares = 0.0;\n" \
    "  for (int n = 0; n < 16; ++n) { float w = across[n & 3] * down[n >> 2] * around[n].a, l = dot(around[n].rgb, vec3(0.299, 0.587, 0.114)); all += w; mean += w * l; squares += w * l * l; }\n" \
    "  mean /= all; float differ = sqrt(max(squares / all - mean * mean, 0.0)), strong = min(differ / max(mean, 0.05), 0.2) * (1.0 - smoothstep(0.12, 0.25, differ)), grain = 0.0;\n" \
    "  const vec3 sorts[3] = vec3[3](vec3(2.0, 0.7, 1.0), vec3(4.3, -1.1, 0.8), vec3(8.9, 2.0, 0.6));\n"        /* (how many in a texel, their turn, how much) */ \
    "  for (int k = 0; k < 3; ++k) { vec3 o = sorts[k]; vec2 a = vec2(cos(o.y), sin(o.y)) * o.x; grain += bumps(vec2(p.x * a.x - p.y * a.y, p.x * a.y + p.y * a.x) + 100.0 * float(k + 1)) * o.z * (1.0 - smoothstep(0.35, 0.7, size * o.x)); }\n" \
    "  return mix(clamp(seen.rgb * (1.0 + grain * strong * 1.6), 0.0, 1.0), plain, smoothstep(0.35, 0.7, size));\n" \
    "}\n" \
    LETTERS_OF_FONT \
    "void main() {\n" \
    "\n#ifdef GL_ARB_sample_shading\n" \
    "  gl_SampleMask[0] = -1;\n" \
    "\n#endif\n" \
    "  t = texelFetch(commands, ivec2(number * 4 % 1024, number * 4 / 1024), 0);\n" \
    "  pmod = uint(t.z) & 0xFFFFu; int flags = t.z >> 16 & allowed; width = t.y & 0xFFFF; height = t.y >> 16;\n" \
    "  if ((flags & 24576) != 0) { ivec2 more = texelFetch(commands, ivec2(number * 4 % 1024 + 3, number * 4 / 1024), 0).zw; int of = more.y; decoded = (flags & 8192) != 0; light_on = decoded ? more.x : 0; numbered = !decoded; corner = ivec2(of & 0xFFFF, of >> 16); }\n" \
    "  if ((flags & 512) != 0) { ivec4 more = texelFetch(commands, ivec2(number * 4 % 1024 + 3, number * 4 / 1024), 0); one_tile = ivec2(width, height); tiles = more.z; step_of = more.w; width *= tiles; height *= tiles; }\n" \
    "  vec2 dx = dFdx(at), dy = dFdy(at); uint c = uint(t.w); float there = 1.0; vec4 sum = vec4(0.0); bool smoothed = false, in_palette = false; float covered = 1.0;\n" \
         /* the sides alone: how far the nearest one is, in dots of the picture */ \
    "\n#ifndef PLAIN\n" \
    "  if ((flags & 32768) != 0) {\n" \
    "    vec2 each = vec2(length(vec2(dx.x, dy.x)), length(vec2(dx.y, dy.y))), away = min(at, 1.0 - at) / max(each, vec2(0.000001));\n" \
    "    float inside = max(scale * 0.35, 1.3) - min(away.x, away.y) + 0.5; if (inside <= (samples > 1 ? 0.5 / float(samples) : 0.5)) discard;\n" \
    "\n#ifdef GL_ARB_sample_shading\n" \
    "    if (samples > 1 && inside < 1.0) gl_SampleMask[0] = (1 << int(inside * float(samples) + 0.5)) - 1;\n" \
    "\n#endif\n" \
    "  }\n" \
         /* a letter of the font of the engine: its color is the one of a dot of the sprite */ \
    "  if ((flags & 2048) != 0) {\n" \
    "    ivec4 more = texelFetch(commands, ivec2(number * 4 % 1024 + 3, number * 4 / 1024), 0); int other = more.z >> 8 & 3; vec2 move = vec2(0.0), grow = vec2(1.0);\n" \
    "    if (more.x != 0) { move = (vec2(more.x & 255, more.x >> 8 & 255) - 128.0) / 16.0; grow = vec2(more.x >> 16 & 255, more.x >> 24 & 255) / 128.0; }\n" \
    "    vec2 p = at * grow + move, ex = dx * grow, ey = dy * grow; float fine_dot = dot_size * max(sqrt(max(dot(ex, ex), dot(ey, ey))), 0.0001), weight = float(more.z >> 11 & 7) * 0.5, d = in_cell(more.z & 255, p);\n" \
    "    float inside = d <= -reach ? 0.0 : (d + weight) / fine_dot + 0.5, all_of_it = inside;\n" \
             /* the border of a font of the game, or its shadow: a dot to the right and under */ \
    "    if (other == 1 && d > -reach) all_of_it = max(inside, (d + 3.0) / fine_dot + 0.5);\n" \
    "    if (other == 2) { float under = in_cell(more.z & 255, p - grow); if (under > -reach) all_of_it = max(inside, (under + weight) / fine_dot + 0.5); }\n" \
    "    if (all_of_it <= (samples > 1 ? 0.5 / float(samples) : 0.5)) discard;\n" \
    "\n#ifdef GL_ARB_sample_shading\n" \
    "    if (samples > 1 && all_of_it < 1.0) gl_SampleMask[0] = (1 << int(all_of_it * float(samples) + 0.5)) - 1;\n" \
    "\n#endif\n" \
    "    int lit_dot = more.w & 4095, other_dot = more.w >> 12; uint o = 0u; if (other != 0) texel(ivec2(other_dot % width, other_dot / width), o);\n" \
    "    texel(ivec2(lit_dot % width, lit_dot / width), c); vec3 own = rgb(c);\n" \
             /* its shades: of the first dot of the letter in the rows over and under */ \
    "    if ((more.z >> 10 & 1) != 0) {\n" \
    "      float row = clamp(at.y - 0.5, 0.0, float(height - 1)); uint two_rows[2] = uint[2](c, c);\n" \
    "      for (int k = 0; k < 2; ++k) { bool found = false; for (int far_row = 0; far_row < height && !found; ++far_row) for (int way = -1; way < 2 && !found; way += 2) { int y = int(row) + k + far_row * way; if (y >= 0 && y < height) for (int x = 0; x < width && !found; ++x) { uint one = 0u; if (texel(ivec2(x, y), one) && (other == 0 || one != o)) { found = true; two_rows[k] = one; } } } }\n" \
    "      c = two_rows[fract(row) < 0.5 ? 0 : 1]; own = mix(rgb(two_rows[0]), rgb(two_rows[1]), fract(row));\n" \
    "    }\n" \
    "    if ((c & 0x8000u) != 0u && (other == 0 || (o & 0x8000u) != 0u)) { sum = vec4(other == 0 ? own : mix(rgb(o), own, clamp(inside, 0.0, 1.0)), 1.0); smoothed = true; c = 0x8000u; }\n" \
    "    else if (other != 0 && inside < 0.5) c = o;\n" \
    "  } else\n#endif\n  if ((flags & 1) != 0) {\n" \
    "    bool drawn = texel(ivec2(floor(at)), c);\n" \
    "    uint mode = pmod >> 3 & 7u; if (numbered && drawn && (c & 0x8000u) == 0u) known = c;\n" \
    "    if (kind == 3 && ((flags & 4192) != 0 || (flags & 6) == 6)) { sum = softest(at); there = sum.a; if (there < 0.002) discard; smoothed = true; if (known == 0u) c = 0x8000u; else { c = known; in_palette = true; } }\n"      /* (their sides: little by little) */ \
    "    else if (adding != 0 && kind == 0 && (flags & 4) != 0 && (mode == 1u || mode >= 5u) && !(drawn && (c & 0x8000u) == 0u)) {\n" \
    "      float size_of = sqrt(max(dot(dx, dx), dot(dy, dy)));\n" \
    "      if (size_of < 1.0) sum = light_of(at);\n" \
    "      else { int one_way = int(min(ceil(size_of), 6.0)); for (int i = 0; i < one_way * one_way; ++i) { vec2 o = (vec2(i % one_way, i / one_way) + 0.5) / float(one_way) - 0.5; smooth_add(at + dx * o.x + dy * o.y, sum); } sum /= float(one_way * one_way); }\n" \
    "      if (sum.a < 0.002) discard; covered = sum.a; sum.a = 1.0; smoothed = true; c = 0x8000u;\n" \
    "    } else if ((flags & 4) != 0 && (mode == 1u || mode >= 5u || ((pmod & 4u) == 0u && kind == 0))) {\n" \
             /* a texture seen from the side: several texels along the way it is squeezed */ \
    "      bool along = dot(dx, dx) > dot(dy, dy); vec2 way = along ? dx : dy, across = along ? dy : dx; int one_way = int(clamp(ceil(length(way)), 1.0, 6.0)), other_way = int(clamp(ceil(length(across) * 0.8), 1.0, 5.0)), taps = one_way * other_way;\n" \
    "      for (int i = 0; i < taps; ++i) smooth_add(at + way * ((float(i % one_way) + 0.5) / float(one_way) - 0.5) + across * ((float(i / one_way) + 0.5) / float(other_way) - 0.5), sum);\n" \
    "      if (sum.a < 0.999 * float(taps)) {\n" \
    "        bool big = max(dot(dx, dx), dot(dy, dy)) < 0.6; float inside = sum.a == 0.0 ? 0.0 : big ? inside_of(at, dx, dy) : sum.a / float(taps);\n" \
    "        if (inside <= (samples > 1 ? 0.5 / float(samples) : 0.5)) discard;\n" \
    "\n#ifdef GL_ARB_sample_shading\n" \
    "        if (samples > 1) gl_SampleMask[0] = (1 << int(clamp(inside, 0.0, 1.0) * float(samples) + 0.5)) - 1;\n" \
    "\n#endif\n" \
    "      }\n" \
    "      float near_size = sqrt(max(dot(dx, dx), dot(dy, dy))); if (details != 0 && tiles == 0 && near_size < 0.7 && sum.a > 0.0) sum = vec4(detailed(at, near_size, sum.rgb / sum.a), 1.0);\n" \
    "      if (known != 0u && !(drawn && (c & 0x8000u) != 0u)) { if (kind == 0 && (pmod & 4u) == 0u) { smoothed = in_palette = true; c = known; } else if (!drawn) { smoothed = true; c = 0x8000u; } }\n" \
    "      else if (drawn ? (c & 0x8000u) != 0u : true) { smoothed = true; c = 0x8000u; }\n" \
    "    }\n#ifndef PLAIN\n" \
    "    else if ((flags & 8) != 0 && smooth_screens > 1 && max(dot(dx, dx), dot(dy, dy)) < 0.6 && is_fine(at, c)) {\n" \
    "      sum = finer(at); float inside = (sum.a - 0.5) / sqrt(max(max(dot(dx, dx), dot(dy, dy)), 0.0001)) + 0.5; if (inside <= (samples > 1 ? 0.5 / float(samples) : 0.5)) discard;\n" \
    "\n#ifdef GL_ARB_sample_shading\n" \
    "      if (samples > 1 && inside < 1.0) gl_SampleMask[0] = (1 << int(inside * float(samples) + 0.5)) - 1;\n" \
    "\n#endif\n" \
    "      sum.a = 1.0; smoothed = true; if ((c & 0x8000u) != 0u) c = 0x8000u; else in_palette = true;\n" \
    "    } else if ((flags & 8) != 0 && max(dot(dx, dx), dot(dy, dy)) < 0.6) {\n" \
             /* a sprite made bigger: a color of RGB can be between two, a number is one or the other */ \
    "      ivec2 e = clamp(ivec2(floor(at)), ivec2(0), ivec2(width, height) - 1), o; uint d = 0u; float w = rounded(e, at - vec2(e), sqrt(max(dot(dx, dx), dot(dy, dy))) * 0.7, o);\n" \
    "      if (w > 0.0) {\n" \
    "        bool there = !any(lessThan(o, ivec2(0))) && o.x < width && o.y < height && texel(o, d);\n" \
    "        if (drawn && there && (c & d & 0x8000u) != 0u) { smoothed = true; sum = vec4(mix(rgb(c), rgb(d), w), 1.0); }\n" \
    "        else if (w >= 0.5) { drawn = there; c = d; }\n" \
    "      }\n" \
    "      if (!drawn) discard;\n" \
    "    }\n#endif\n    else if (!drawn) discard;\n" \
    "  }\n" \
    "\n#ifdef SHADOW\n  return;\n#endif\n" \
    "  if ((pmod & 0x600u) == 0x600u) {\n" \
    "    ivec4 user = texelFetch(commands, ivec2(number * 4 % 1024 + 2, number * 4 / 1024), 0); vec2 dot_at = gl_FragCoord.xy / scale;\n" \
    "    if (all(greaterThanEqual(dot_at, vec2(user.xy))) && all(lessThan(dot_at, vec2(user.zw)))) discard;\n" \
    "  }\n" \
    "  if ((pmod & 0x100u) != 0u && kind != 3) { ivec2 o = ivec2(gl_FragCoord.xy / scale); if (((o.x ^ o.y) & 1) != 0) discard; }\n" \
    "  bool is_rgb = (c & 0x8000u) != 0u; vec3 color = smoothed ? sum.rgb / sum.a : is_rgb ? rgb(c) : vec3(0.0);\n" \
    "  if (light_on != 0) color *= vec3(float(light_on & 1023), float(light_on >> 10 & 1023), float(light_on >> 20 & 1023)) / " NUMBER_TEXT(PC_ATLAS_LIGHT) ".0;\n" \
    "  if ((pmod & 4u) != 0u) {\n" \
    "    if (is_rgb) color = clamp(color + lit * covered * 8.0 / 255.0, 0.0, 248.0 / 255.0);\n" \
    "    uvec3 n = uvec3(clamp(ivec3(uvec3(c, c >> 5, c >> 10) & 31u) + ivec3(floor(lit + 16.0)) - 16, 0, 31)); c = (c & 0x8000u) | n.x | n.y << 5 | n.z << 10;\n" \
    "  }\n" \
    "  if (fine == 0) color = floor(color * 255.0 / 8.0 + 0.01) * 8.0 / 255.0;\n" \
    "  if ((pmod & 3u) == 2u) color *= 0.5;\n" \
    "  out_depth = (flags & 2) != 0 ? (flags & 128) != 0 ? -far : far : 0.0; out_light = vec4(0.0);\n"      /* (less than 0: the surface of a water) */ \
    "  if (kind == 3) {\n" \
    "    uint n = texelFetch(numbers, ivec2(c & 255u, c >> 8), 0).r;\n" \
    "    float covers = (flags & 4096) != 0 ? 13.0 : 8.0, grain = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));\n" \
    "    if ((flags & 64) != 0) { out_light.a = there * 0.5; out_veil = vec4(0.0); out_color = vec4(0.0); out_number = vec2(0.0); return; }\n"        /* (a shadow of the game: put later, with soft sides) */ \
    "    if (!is_rgb && n >> 24 >= 15u) discard; if (!is_rgb && !in_palette) { color = vec3(float(n >> 16 & 255u), float(n >> 8 & 255u), float(n & 255u)) / 255.0; }\n" \
         /* how much it covers: in 16 parts, over the number of its class */ \
         /* a halo: nothing is left of it where it was cut */ \
    "    if ((flags & 32) != 0) {\n" \
    "      color *= there; float rim = float(texelFetch(commands, ivec2(number * 4 % 1024 + 3, number * 4 / 1024), 0).x) / 255.0, left = smoothstep(rim * 0.7, max(rim * 2.0, 0.4), max(color.r, max(color.g, color.b)));\n" \
    "      if (left <= 0.0) discard; color *= left; out_veil = vec4(color * 0.5, (floor(covers * left + grain) * 16.0 + (is_rgb ? 0.0 : float(n >> 24)) + 1.0) / 255.0);\n" \
    "      out_color = vec4(0.0); out_number = vec2(0.0); if ((flags & 16) == 0) out_light = vec4(color * color * 0.5, 0.0); return;\n" \
    "    }\n" \
         /* a polished floor over what it reflects: from above it is the floor that is seen, from the side the reflection */ \
    "    if ((flags & 1024) != 0) {\n" \
    "      vec3 to_it = vec3(gl_FragCoord.xy / scale / size * view.zw - view.xy, 1.0), here = to_it * far; float facing = abs(dot(normalize(cross(dFdx(here), dFdy(here))), normalize(to_it)));\n" \
    "      covers = floor(16.0 * (1.0 - mix(0.42, 0.9, pow(1.0 - clamp(facing, 0.0, 1.0), 3.0))) + grain);\n" \
    "    }\n" \
    "    if (there < 1.0) { covers = floor(covers * smoothstep(0.1, 0.9, there) + grain); if (covers < 1.0) discard; }\n" \
    "    out_veil = vec4(color * covers / 16.0, (covers * 16.0 + float(n >> 24) + 1.0) / 255.0); out_color = vec4(0.0); out_number = vec2(0.0);\n" \
    "    if ((flags & 16) == 0 && ((flags & 1) != 0 || (pmod & 4u) != 0u)) out_light = vec4(color * color * 0.5, 0.0); return;\n" \
    "  }\n" \
         /* half transparent: a sprite is a light (a halo, a flame). A polygon of a model can be glass or water: only strong colors */ \
    "  if (kind == 1 || kind == 5) {\n" \
    "    float most = max(color.r, max(color.g, color.b)), least = min(color.r, min(color.g, color.b)), shines = (flags & 16) != 0 || ((flags & 1) == 0 && (pmod & 4u) == 0u) ? 0.0 : 1.0;\n" \
    "    if ((flags & 2) != 0) shines *= smoothstep(0.5, 0.8, most) * smoothstep(0.4, 0.7, (most - least) / max(most, 0.01));\n" \
         /* (what isn't a light is a surface: a floor that reflects, a glass) */ \
    "    if (kind == 5 && ((flags & 2) == 0 || shines > 0.3)) discard; out_light = vec4(color * color * shines, 0.0);\n" \
    "  }\n" \
         /* (a number with its color already made, smoother: marked by the least alpha) */ \
    "  out_color = vec4(color, is_rgb ? 0.5 : in_palette ? 1.0 / 255.0 : 0.0); out_number = vec2(float(c & 255u), float(c >> 8)) / 255.0; out_veil = vec4(0.0);\n" \
    "  if (kind == 4) out_number = vec2(0.0, 128.0 / 255.0);\n" \
         /* lights over lights: each leaves the more of the others the weaker it is. The color 0 takes them all away (jo_3d_transparency_mask()) */ \
    "  if (adding != 0 && kind == 0) out_color = is_rgb ? vec4(color, max(color.r, max(color.g, color.b))) : vec4(0.0, 0.0, 0.0, 1.0);\n" \
         /* under a water: less and less of it is left with what there is of water before it (its depth, 512 in a unit) */ \
    "  if ((flags & 256) != 0 && water.w > 0.0) {\n" \
    "    vec3 ray = vec3(gl_FragCoord.xy / scale / size * view.zw - view.xy, 1.0); float smaller = float(texelFetch(commands, ivec2(number * 4 % 1024 + 3, number * 4 / 1024), 0).y) / 65536.0;\n" \
    "    float deep = max(dot(ray * far / 512.0 / smaller, water.xyz) - water.w, 0.0), left = exp(-deep / max(dot(normalize(ray), water.xyz), 0.05) / 200.0);\n" \
    "    float grain = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); int count = samples > 1 ? int(left * float(samples) + grain) : 1; if (count == 0) discard;\n" \
    "    if (samples > 1) gl_SampleMask[0] = gl_SampleMask[0] & ((1 << count) - 1);\n" \
         /* (as far as the surface before it: it is seen through its waves) */ \
    "    out_depth = -512.0 * water.w / max(dot(ray, water.xyz), 0.01);\n" \
    "  }\n" \
    "  if (eyes != 0) out_light = vec4(1.0);\n"           /* (for glasses: no light, but which colors the eyes have drawn) */ \
    "}\n"

/* All of it, then what most of the polygons of the 3D need: a texture of pc_atlas.c or a color, opaque. Much shorter, so much faster on a small
   card. And the ones that the sun and the lamps see: only where there is something */
#define PLAIN_FLAGS     (PC_CARD_TEXTURED | PC_CARD_SOLID | PC_CARD_SMOOTH | PC_CARD_DULL | PC_CARD_WATER | PC_CARD_DECODED)
static const char       draw_fragment[] = DRAW_FRAGMENT("");
static const char       plain_fragment[] = DRAW_FRAGMENT("#define PLAIN\n");
static const char       shadow_fragment[] = DRAW_FRAGMENT("#define SHADOW\n");

static const char       whole_vertex[] = VERSION
    "out vec2 at; void main() { at = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0; gl_Position = vec4(at * 2.0 - 1.0, 0.0, 1.0); }\n";

/* The screen of the VDP2 that turns: fetch(), character() and pixel() of pc_vdp2.c, between the dots of the Saturn */
#define MAP_NUMBERS     (int)(sizeof(pc_card_map) / sizeof(int))
#define GROUND \
    "uniform usampler2D memory, palette; uniform sampler2D places, seen; uniform int ground, maps[64], soft;\n" \
    "uvec2 pair(uint a) { a &= 0x7FFFFu; return texelFetch(memory, ivec2(a >> 1 & 1023u, a >> 11), 0).rg; }\n" \
    "uint r8(uint a) { uvec2 p = pair(a); return (a & 1u) != 0u ? p.y : p.x; }\n" \
    "uint r16(uint a) { uvec2 p = pair(a); return p.x << 8 | p.y; }\n" \
    "vec4 of_palette(uint i, bool drawn) { uint c = texelFetch(palette, ivec2(i & 2047u, 0), 0).r; return vec4(float(c >> 16 & 255u), float(c >> 8 & 255u), float(c & 255u), 255.0) / 255.0 * float(drawn); }\n" \
    "vec4 read_dot(int m, uint at, uint n, uint colors) {\n" \
    "  uint c, first = uint(maps[m + 12]); bool opaque = maps[m + 11] != 0; int kind = maps[m + 9];\n" \
    "  if (kind == 0) { c = r8(at + (n >> 1)); c = (n & 1u) != 0u ? c & 15u : c >> 4; return of_palette(first + colors * 16u + c, c != 0u || opaque); }\n" \
    "  if (kind == 1) { c = r8(at + n); return of_palette(first + (colors >> 4) * 256u + c, c != 0u || opaque); }\n" \
    "  if (kind == 2) { c = r16(at + n * 2u) & 0x7FFu; return of_palette(first + c, c != 0u || opaque); }\n" \
    "  if (kind == 4) { c = r16(at + n * 4u); uint d = r16(at + n * 4u + 2u); return vec4(float(d & 255u), float(d >> 8), float(c & 255u), 255.0) / 255.0 * float((c & 0x8000u) != 0u || opaque); }\n" \
    "  c = r16(at + n * 2u); return vec4(vec3(float(c & 31u), float(c >> 5 & 31u), float(c >> 10 & 31u)) * 8.0 / 255.0, 1.0) * float((c & 0x8000u) != 0u || opaque);\n" \
    "}\n" \
    "const uint cell_bytes[5] = uint[5](32u, 64u, 128u, 128u, 256u);\n" \
    "vec4 of_map(int m, ivec2 p) {\n" \
    "  ivec2 end = ivec2(maps[m + 29], maps[m + 30]); bool out_of_it = end.x != 0 && maps[m + 31] != 0 && (any(lessThan(p, ivec2(0))) || any(greaterThanEqual(p, end))); if (end.x != 0 && !out_of_it) p = clamp(p, ivec2(0), end - 1); ivec2 there = p;\n" \
    "  if (maps[m] != 0) { p &= ivec2(maps[m + 1], maps[m + 2]) - 1; return read_dot(m, uint(maps[m + 3]), uint(p.y * maps[m + 1] + p.x), uint(maps[m + 4])); }\n" \
    "  int px = maps[m + 6], py = maps[m + 7], side = maps[m + 8]; bool big = maps[m + 10] != 0; uint pattern = uint(maps[m + 5]);\n" \
    "  p &= ivec2(512 * px, 512 * py) * side - 1;\n" \
    "  int plane = (p.y >> (9 + (py >> 1))) * side + (p.x >> (9 + (px >> 1))), page = (p.y >> 9 & (py - 1)) * px + (p.x >> 9 & (px - 1)), shift = big ? 4 : 3, cells = 512 >> shift;\n" \
    "  uint at = uint(page * cells * cells + ((p.y & 511) >> shift) * cells + ((p.x & 511) >> shift));\n" \
    "  at = uint(maps[m + 13 + plane]) + at * ((pattern & 0x8000u) != 0u ? 2u : 4u);\n" \
    "  uint entry = out_of_it ? uint(maps[m + 31] - 1) : r16(at), number, colors, flips; int most = (1 << shift) - 1; p = there & most;\n" \
    "  if ((pattern & 0x8000u) != 0u) {\n" \
    "    uint extra = pattern & 31u;\n" \
    "    if ((pattern & 0x4000u) != 0u) { flips = 0u; number = big ? (entry & 0xFFFu) << 2 | (extra & 3u) | (extra & 16u) << 10 : (entry & 0xFFFu) | (extra & 28u) << 10; }\n" \
    "    else { flips = entry >> 10 & 3u; number = big ? (entry & 0x3FFu) << 2 | (extra & 3u) | (extra & 28u) << 10 : (entry & 0x3FFu) | extra << 10; }\n" \
    "    colors = maps[m + 9] == 0 ? entry >> 12 | (pattern >> 5 & 7u) << 4 : (entry >> 12 & 7u) << 4;\n" \
    "  } else { flips = entry >> 14; colors = entry & 127u; number = out_of_it ? 0u : r16(at + 2u) & 0x7FFFu; }\n" \
    "  if ((flips & 1u) != 0u) p.x = most - p.x; if ((flips & 2u) != 0u) p.y = most - p.y;\n" \
    "  return read_dot(m, number * 32u + uint((p.y >> 3) * 2 + (p.x >> 3)) * cell_bytes[maps[m + 9]], uint((p.y & 7) * 8 + (p.x & 7)), colors);\n" \
    "}\n" \
    "vec2 turn;\n"                                      /* (a map goes on at its other side) */ \
    "vec2 near_way(vec2 d) { return d - turn * floor(d / turn + 0.5); }\n" \
    "bool surface;\n"                                   /* (whether the dots around are places of the same surface) */ \
    "vec3 at_dot(ivec2 p) { return texelFetch(places, clamp(p, ivec2(0), textureSize(places, 0) - 1), 0).xyz; }\n" \
    "vec2 slope(vec3 own, ivec2 place, ivec2 way) {\n"          /* (the side where the surface goes on. A table of a game can jump anywhere from a dot to the next) */ \
    "  vec3 a = at_dot(place - way), b = at_dot(place + way); vec2 da = near_way(own.xy - a.xy), db = near_way(b.xy - own.xy); bool ga = a.z == own.z, gb = b.z == own.z; float la = length(da), lb = length(db), most = max(la, lb);\n" \
    "  vec2 ra = own.xy - a.xy, rb = b.xy - own.xy; if (ground == 1) return ga && gb ? length(ra) < length(rb) * 0.25 ? ra : length(rb) < length(ra) * 0.25 ? rb : (ra + rb) * 0.5 : ga ? ra : gb ? rb : vec2(0.0);\n"  /* (a perspective: far away, more than the map from a dot to the next) */ \
    "  if (ga && gb && most < 64.0 && distance(da, db) <= 0.3 * most + 1.0) return (da + db) * 0.5;\n" \
    "  bool left = ga && (!gb || la < lb); float least = left ? la : gb ? lb : 1000.0; if (least > 6.0) surface = false; return left ? da : gb ? db : vec2(0.0);\n" \
    "}\n" \
    "vec3 with_ground(ivec2 place, vec2 on, float size, vec3 color) {\n" \
    "  vec4 how = texelFetch(seen, place, 0); vec3 own = at_dot(place); if (ground == 0 || own.z < 0.0 || how.a <= 0.0) return color;\n" \
    "  int m = int(own.z) * 32; turn = maps[m + 29] != 0 ? vec2(1e6) : maps[m] != 0 ? vec2(maps[m + 1], maps[m + 2]) : vec2(512 * maps[m + 6], 512 * maps[m + 7]) * float(maps[m + 8]);\n" \
    "  surface = true; vec2 across = slope(own, place, ivec2(1, 0)), down = slope(own, place, ivec2(0, 1));\ if (!surface) return color;\n" \
    "  vec2 q = on - 0.5; ivec2 b = ivec2(floor(q)); vec2 f = q - vec2(b); vec3 c00 = at_dot(b), c10 = at_dot(b + ivec2(1, 0)), c01 = at_dot(b + ivec2(0, 1)), c11 = at_dot(b + ivec2(1, 1));\n" \
    "  c00.xy = own.xy + near_way(c00.xy - own.xy); c10.xy = own.xy + near_way(c10.xy - own.xy); c01.xy = own.xy + near_way(c01.xy - own.xy); c11.xy = own.xy + near_way(c11.xy - own.xy);\n" \
    "  vec2 off = on - vec2(place) - 0.5, uv = own.xy + across * off.x + down * off.y; float wide = max(length(across), length(down)) + 0.5;\n" \
    "  if (c00.z == own.z && c10.z == own.z && c01.z == own.z && c11.z == own.z && distance(c00.xy, own.xy) < wide * 2.0 && distance(c10.xy, own.xy) < wide * 2.0 && distance(c01.xy, own.xy) < wide * 2.0 && distance(c11.xy, own.xy) < wide * 2.0)\n" \
    "    uv = mix(mix(c00.xy, c10.xy, f.x), mix(c01.xy, c11.xy, f.x), f.y);\n" \
    "  vec4 sum = vec4(0.0); float step_size = max(length(across), length(down)) * size;\n" \
    "  if (soft == 0) sum = of_map(m, ivec2(floor(uv)));\n" \
    "  else if (step_size < 1.0) {\n" \
    "    vec2 t = uv - 0.5; ivec2 c = ivec2(floor(t)); vec2 g = t - vec2(c);\n" \
    "    sum = mix(mix(of_map(m, c), of_map(m, c + ivec2(1, 0)), g.x), mix(of_map(m, c + ivec2(0, 1)), of_map(m, c + ivec2(1, 1)), g.x), g.y);\n" \
    "  } else {\n" \
    "    int n = step_size < 2.0 ? 3 : 5; vec2 px = across * size * 1.5, py = down * size * 1.5;\n" \
    "    for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) sum += of_map(m, ivec2(floor(uv + px * ((float(i) + 0.5) / float(n) - 0.5) + py * ((float(j) + 0.5) / float(n) - 0.5))));\n" \
    "    sum /= float(n * n);\n" \
    "  }\n" \
    "  if (sum.a < 0.5) return color;\n" \
    "  return clamp(sum.rgb / sum.a * how.a + how.rgb * 32767.0 / 32.0 / 255.0, 0.0, 1.0);\n" \
    "}\n"

/* The samples of a dot with the screens of the VDP2 */
/* The small waves of a water, that its polygons don't have: how much it leans along the axes X and Z, at a place of the world (units).
   They start again with water_time, 0 to 1: each one goes a whole number of times over */
#define RIPPLES \
    "uniform vec4 water, water_across[2]; uniform float water_time;\n" \
    "vec2 chance(vec2 i) { vec3 q = fract(vec3(mod(i, 64.0).xyx) * vec3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return fract((q.xx + q.yz) * q.zy) * 2.0 - 1.0; }\n" \
    "vec2 slope(vec2 p) {\n" \
    "  vec2 i = floor(p), f = p - i, u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0), a = chance(i), b = chance(i + vec2(1.0, 0.0)), c = chance(i + vec2(0.0, 1.0)), d = chance(i + 1.0);\n" \
    "  float va = dot(a, f), vb = dot(b, f - vec2(1.0, 0.0)), vc = dot(c, f - vec2(0.0, 1.0)), vd = dot(d, f - 1.0);\n" \
    "  return mix(mix(a, b, u.x), mix(c, d, u.x), u.y) + 30.0 * f * f * (f * (f - 2.0) + 1.0) * vec2(mix(vb - va, vd - vc, u.y), mix(vc - va, vd - vb, u.x));\n" \
    "}\n" \
    "vec2 ripple(vec3 at_view, float far_away) {\n" \
    "  vec2 p = vec2(dot(at_view, water_across[0].xyz) + water_across[0].w, dot(at_view, water_across[1].xyz) + water_across[1].w), g = vec2(0.0);\n" \
    "  float grain = far_away * far_away * 0.003 / max(dot(at_view, water.xyz), 0.01 * far_away);\n" \
         /* the size of one across, along, where it goes in a turn (times 64: the places of chance() come back), how much */ \
    "  const vec4 waves[5] = vec4[5](vec4(71.0, 160.0, 64.0, 0.5), vec4(29.0, 55.0, 64.0, 0.7), vec4(17.0, 31.0, -64.0, 0.65), vec4(9.3, 15.0, 128.0, 0.5), vec4(5.1, 7.7, -192.0, 0.35)); const vec2 turns[5] = vec2[5](vec2(0.87, 0.5), vec2(0.94, 0.34), vec2(0.62, 0.78), vec2(0.99, -0.14), vec2(0.36, 0.93));\n" \
    "  for (int i = 0; i < 5; ++i) {\n" \
    "    vec4 w = waves[i]; vec2 t = turns[i]; float seen = clamp(1.6 - 2.0 * grain / w.x, 0.0, 1.0); if (seen <= 0.0) continue;\n" \
    "    vec2 k = slope(vec2(dot(p, t), dot(p, vec2(-t.y, t.x))) / w.xy + vec2(water_time * w.z, 0.0)) * w.w * seen * vec2(1.0, w.x / w.y); g += t * k.x + vec2(-t.y, t.x) * k.y;\n" \
    "  }\n" \
    "  return g * 0.17;\n" \
    "}\n"

/* What a water reflects: the nearest thing that is on the picture, on the way of the look once it has bounced, else the sky. And the sun */
static const char       wet_fragment[] = VERSION
    "uniform sampler2D one, two, three, four; uniform vec4 view, sun; in vec2 at; out vec4 color; const float bends = 40.0;\n"
    RIPPLES
    "void main() {\n"
    "  color = texture(one, at); float wet = texture(four, at).g, d = texture(three, at).r / 512.0; if (wet <= 0.0 || d <= 0.0) return;\n"
    "  vec3 ray = vec3(at * view.zw - view.xy, 1.0), from = ray * d, look = normalize(ray), up = -water.xyz; vec2 lean = ripple(from, d);\n"
         // what is under it is seen a little beside where it is, as the water leans: never something that is over it
         // (by the calm surface: the same way in front of something as beside it)
    "  float flat_away = clamp(water.w / max(dot(ray, water.xyz), 0.001), d * 0.5, d * 2.0); vec2 calm_lean = ripple(ray * flat_away, flat_away);\n"
    "  vec2 aside = clamp((water_across[0].xy * calm_lean.x + water_across[1].xy * calm_lean.y) * bends / flat_away / view.zw, vec2(-0.03), vec2(0.03));\n"
    "  for (int i = 0; i < 3; ++i, aside *= 0.5) {\n"
    "    vec2 q = clamp(at + aside, 0.0, 1.0); if (textureLod(four, q, 0.0).g > 0.98 && textureLod(four, at + aside * 0.5, 0.0).g > 0.98) { color.rgb = mix(color.rgb, textureLod(one, q, 0.0).rgb, wet); break; }\n"
    "  }\n"
    "  vec3 n = normalize(up - water_across[0].xyz * lean.x - water_across[1].xyz * lean.y), way = reflect(look, n); way = normalize(way + up * max(0.03 - dot(way, up), 0.0));\n"
    "  float shine = 0.02 + 0.98 * pow(1.0 - clamp(-dot(look, n), 0.0, 1.0), 5.0); vec2 on = way.z > 0.01 ? (way.xy / way.z + view.xy) / view.zw : vec2(0.5, 0.0);\n"
    "  vec3 seen = textureLod(two, clamp(on, 0.002, 0.998), 0.0).rgb; float grain = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), far = d * 0.03, before = 0.0;\n"
    "  for (int i = 0; i < 18; ++i) {\n"
    "    float to = far * (0.7 + 0.6 * grain); vec3 p = from + way * to; if (p.z <= 1.0) break; vec2 q = (p.xy / p.z + view.xy) / view.zw; if (any(lessThan(q, vec2(0.0))) || any(greaterThan(q, vec2(1.0)))) break;\n"
    "    float z = textureLod(three, q, 0.0).r / 512.0, over = p.z - z;\n"
    "    if (z > 0.0 && over > 0.0 && over < (to - before) * 1.5 + 4.0 && textureLod(four, q, 0.0).g < 0.5) { vec2 side = min(q, 1.0 - q); seen = mix(seen, textureLod(one, q, 0.0).rgb, smoothstep(0.0, 0.06, min(side.x, side.y))); break; }\n"
    "    before = to; far *= 1.32;\n"
    "  }\n"
    "  color.rgb = mix(color.rgb, seen, shine * 0.6 * wet);\n"
    "  color.rgb += (1.0 - color.rgb) * vec3(1.0, 0.94, 0.80) * pow(max(dot(way, sun.xyz), 0.0), 260.0) * sun.w * 0.9 * wet;\n"
    "}\n";

static const char       join_fragment[] = VERSION GROUND
    "uniform sampler2DMS color_of, number_of, veil_of, depth_of, light_of; uniform sampler2D empty; uniform sampler2DArray change; uniform usampler2D numbers;\n"
    "uniform int inside, samples, dots, lit, even, shades, bands; uniform vec4 classes[16]; uniform float priority[16];\n"
    "uniform vec4 sky[3], view; uniform int smooth_screens, eyes, layered; uniform sampler2DMS layer_color, layer_number; uniform float layer_priority, layer_part, under_part; uniform vec4 layer_more;\n"
    "uniform sampler2D shifts; uniform int shifted; vec2 here;\n"         // here: the place in the screens, in dots
    "int block = 1; vec4 dot_of(ivec2 p) { return vec4(texelFetch(empty, clamp(p * block, ivec2(0), textureSize(empty, 0) - 1), 0).rgb, 1.0); }\n" ROUNDED FINER("dot_of")
         // in a fine mode, most screens have the dots of the usual ones: 2 x 2 the same
    "bool is_block(ivec2 p) { p *= 2; vec3 c = texelFetch(empty, p, 0).rgb; return texelFetch(empty, p + ivec2(1, 0), 0).rgb == c && texelFetch(empty, p + ivec2(0, 1), 0).rgb == c && texelFetch(empty, p + 1, 0).rgb == c; }\n"
    "const int fine_width = 640;\n"
    "layout(location = 0) out vec4 out_color; layout(location = 1) out float out_depth; layout(location = 2) out vec4 out_light; layout(location = 3) out vec4 out_under; layout(location = 4) out vec4 out_shade;\n"
    RIPPLES
         // between the dots of the VDP2, evenly, where their colors are near: a sky, a ground. A text keeps its edges
    "vec3 screen(ivec2 place, vec3 own) {\n"
    "  vec2 q = here - 0.5, f = fract(q); ivec2 b = ivec2(floor(q)), most = textureSize(empty, 0) - 1; vec3 sum = vec3(0.0); float all = 0.0;\n"
    "  for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {\n"
    "    vec3 c = texelFetch(empty, clamp(b + ivec2(i, j), ivec2(0), most), 0).rgb; vec3 d = abs(c - own);\n"
    "    float w = (i == 0 ? 1.0 - f.x : f.x) * (j == 0 ? 1.0 - f.y : f.y) * (1.0 - smoothstep(0.10, 0.22, max(d.r, max(d.g, d.b)))); sum += c * w; all += w;\n"
    "  }\n"
    "  return all > 0.0 ? sum / all : own;\n"
    "}\n"
         // the 32 levels of a color make bands in a sky: what is to be added for them to go from one to the next little by little.
         // Only where the dots are the same as those beside them (a sand keeps its grains), and never past a real edge
    "vec3 without_bands(ivec2 place, vec3 own) {\n"
    "  ivec2 most = textureSize(empty, 0) - 1; int same = 0;\n"
    "  for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) same += int(texelFetch(empty, clamp(place + ivec2(i, j), ivec2(0), most), 0).rgb == own);\n"
    "  if (same < 3) return vec3(0.0);\n"
    "  float turn = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715)))) * 6.2831853, all = 1.0; vec3 mine = smooth_screens != 0 ? screen(place, own) : own, sum = mine; vec2 at = here;\n"
    "  for (int k = 0; k < 16; ++k) {\n"
    "    float a = turn + float(k) * 2.39996323; vec2 o = vec2(cos(a), sin(a)) * sqrt((float(k) + 0.5) / 16.0) * 18.0;\n"
    "    vec3 c = texelFetch(empty, clamp(ivec2(floor(at + o)), ivec2(0), most), 0).rgb, d = abs(c - mine); float w = 1.0 - smoothstep(0.04, 0.10, max(d.r, max(d.g, d.b))); sum += c * w; all += w;\n"
    "  }\n"
    "  return sum / all - mine;\n"
    "}\n"
         // the edge of a plane (a horizon) is known dot by dot: a line through the middle of its steps. x: how far this side goes
         // over the edge, in dots; y: how long the step is. n: to the other side, way: along the edge, t: the place on the dot
    "float same_ground;\n"
    "bool on_ground(ivec2 p) { return at_dot(p).z == same_ground; }\n"
    "const int longest = 40;\n"
    "vec2 step_end(ivec2 p, ivec2 n, ivec2 way) {\n"
    "  for (int k = 1; k <= longest; ++k) { bool a = on_ground(p + way * k), b = on_ground(p + way * k + n); if (a == b) return vec2(a ? 0.5 : -0.5, float(k) - 0.5); if (!a) return vec2(0.0, float(k) - 0.5); }\n"
    "  return vec2(0.0, float(longest));\n"
    "}\n"
    "vec2 edge(ivec2 p, ivec2 n, ivec2 way, float t) {\n"
    "  vec2 a = step_end(p, n, -way), b = step_end(p, n, way); float all = a.y + b.y, at = (t + a.y) / all;\n"
    "  return vec2(a.x * b.x > 0.0 ? a.x * abs(2.0 * at - 1.0) : mix(a.x, b.x, at), all);\n"
    "}\n"
         // what the VDP2 mixes with the 3D (a halo, a fog), evenly too where it changes little by little
    "vec4 one_change(ivec2 p, int sort) {\n"
    "  if (even == 0) return texelFetch(change, ivec3(p, sort), 0); if (sort == 15) return vec4(0.0);\n"
    "  vec4 there = texelFetch(empty, p, 0), k = classes[sort]; bool shown = k.x > 0.0 && k.x + 0.5 > there.a * 255.0;\n"
    "  return vec4(there.rgb * (shown ? k.z : 1.0) * 255.0 * 32.0 / 32767.0, shown ? k.y : 0.0);\n"
    "}\n"
    "vec4 change_at(ivec2 place, int sort) {\n"
    "  vec4 own = one_change(place, sort); if (smooth_screens == 0 || dots < 2) return own;\n"
    "  vec2 q = here - 0.5, f = fract(q); ivec2 b = ivec2(floor(q)), most = textureSize(empty, 0) - 1; vec4 sum = vec4(0.0); float all = 0.0;\n"
    "  for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {\n"
    "    vec4 c = one_change(clamp(b + ivec2(i, j), ivec2(0), most), sort); vec4 d = abs(c - own) * vec4(vec3(32767.0 / 32.0 / 255.0), 1.0);\n"
    "    float w = (i == 0 ? 1.0 - f.x : f.x) * (j == 0 ? 1.0 - f.y : f.y) * (1.0 - smoothstep(0.25, 0.45, max(max(d.r, d.g), max(d.b, d.a)))); sum += c * w; all += w;\n"
    "  }\n"
    "  return all > 0.0 ? sum / all : own;\n"
    "}\n"
         // how much more than on the Saturn is seen through a water: from above its bottom, from the side only its surface and its color
    "float clear_water() {\n"
    "  vec2 size = vec2(textureSize(empty, 0)); float down = max(dot(normalize(vec3(here / size * view.zw - view.xy, 1.0)), water.xyz), 0.02);\n"
    "  return 3.0 * (1.0 - pow(1.0 - down, 5.0)) * exp(-0.22 / down);\n"
    "}\n"
         // the same surface on all the samples of the dot, and nothing of the screens through it
    "bool is_hidden(ivec2 from, ivec2 place) {\n"
    "  vec2 own = texelFetch(number_of, from, 0).rg; if (own == vec2(0.0)) return false;\n"
    "  for (int k = 0; k < inside * inside; ++k) {\n"
    "    ivec2 p = from + ivec2(k % inside, k / inside); if (texelFetch(number_of, p, samples - 1).rg != own || (samples > 2 && texelFetch(number_of, p, samples / 2).rg != own)) return false;\n"
    "    if (lit != 0 && (texelFetch(veil_of, p, 0).a > 0.0 || texelFetch(veil_of, p, samples - 1).a > 0.0 || texelFetch(veil_of, p, samples / 2).a > 0.0)) return false;\n"
    "  }\n"
    "  uvec2 two = uvec2(own * 255.0 + 0.5); uint sort = texelFetch(numbers, ivec2(two.x, two.y), 0).r >> 24; return sort < 15u && change_at(place, int(sort)).a > 0.96;\n"
    "}\n"
         // the text of jo_printf(): its letters are kept as how far each dot is from their outline, then the cells of the screen
    "uniform int text_on; uniform float text_priority;\n"
    "void main() {\n"
    "  ivec2 to = ivec2(gl_FragCoord.xy), place = to / dots; here = gl_FragCoord.xy / float(dots);\n"
         // a screen that scrolls by a part of a dot: where it really is, unless another one is there
    "  if (shifted != 0 && dots > 1) {\n"
    "    vec4 by = texelFetch(shifts, place, 0); vec2 there = here + by.xy * 255.0 / 256.0; ivec2 p = min(ivec2(floor(there)), textureSize(empty, 0) - 1);\n"
    "    if (texelFetch(shifts, p, 0).z == by.z) { here = there; place = p; }\n"
    "  }\n"
    "  vec4 base = texelFetch(empty, place, 0); vec3 bare_dot = base.rgb; float other = base.a * 255.0, bare = 0.0, clean = 0.0;\n"
         // (behind the 3D, nobody sees the screens: most of the work of this program)
    "  bool hidden = is_hidden(to * inside, place);\n"
    "  if (smooth_screens != 0 && !hidden) {\n"
    "    ivec2 o, twice = place / 2, last_one = textureSize(empty, 0) / 2 - 1; float w = 0.0; vec3 own = screen(place, base.rgb);\n"
    "    if (last_one.x * 2 + 2 >= fine_width && all(greaterThan(twice, ivec2(0))) && all(lessThan(twice, last_one)) && is_block(twice) && is_block(twice + ivec2(1, 0)) && is_block(twice - ivec2(1, 0)) && is_block(twice + ivec2(0, 1)) && is_block(twice - ivec2(0, 1))) {\n"
    "      block = 2; if (smooth_screens > 1) own = finer(here / 2.0).rgb; else w = rounded(twice, here / 2.0 - vec2(twice), 0.35 / float(dots), o);\n"
    "    } else if (dots > 1 && smooth_screens > 1) own = finer(here).rgb;\n"
    "    else if (dots > 1) w = rounded(place, here - vec2(place), 0.7 / float(dots), o);\n"
    "    base.rgb = w > 0.0 ? mix(own, dot_of(o).rgb, w) : own;\n"
    "  }\n"
         // between two frames: the place is where its direction is in the picture that the VDP2 shows
    "  vec2 on = here; ivec2 spot = place;\n"
    "  if (!hidden && ground == 1 && sky[0].w > 0.0 && at_dot(place).z >= 0.0 && texelFetch(seen, place, 0).a > 0.0) {\n"
    "    vec2 size = vec2(textureSize(empty, 0)); vec3 way = vec3(on / size * view.zw - view.xy, 1.0); way = way.x * sky[0].xyz + way.y * sky[1].xyz + way.z * sky[2].xyz;\n"
    "    vec2 to_there = (way.xy / way.z + view.xy) / view.zw * size; ivec2 there = clamp(ivec2(floor(to_there)), ivec2(0), ivec2(size) - 1);\n"
    "    if (at_dot(there).z >= 0.0 && texelFetch(seen, there, 0).a > 0.0) { on = to_there; spot = there; }\n"
    "  }\n"
    "  if (!hidden) base.rgb = with_ground(spot, on, 1.0 / float(dots), base.rgb);\n"
    "  if (!hidden && ground != 0 && inside * samples > 1) {\n"
    "    vec2 off = on - vec2(spot) - 0.5; same_ground = at_dot(spot).z; ivec2 nx = ivec2(off.x < 0.0 ? -1 : 1, 0), ny = ivec2(0, off.y < 0.0 ? -1 : 1), n = ivec2(0); vec2 best = vec2(0.0);\n"
    "    if (!on_ground(spot + ny)) { best = edge(spot, ny, ivec2(1, 0), off.x); n = ny; }\n"
    "    if (!on_ground(spot + nx)) { vec2 e = edge(spot, nx, ivec2(0, 1), off.y); if (e.y > best.y) { best = e; n = nx; } }\n"
    "    if (n != ivec2(0)) {\n"
    "      float covers = clamp((0.5 - dot(off, vec2(n)) + best.x) * float(dots) + 0.5, 0.0, 1.0); vec3 there = texelFetch(empty, clamp(spot + n, ivec2(0), textureSize(empty, 0) - 1), 0).rgb;\n"
    "      if (covers < 1.0) base.rgb = mix(with_ground(spot + n, on, 1.0 / float(dots), there), base.rgb, covers);\n"
    "    }\n"
    "  }\n"
    "  if (bands != 0 && dots > 1 && !hidden) base.rgb = clamp(base.rgb + without_bands(place, bare_dot), 0.0, 1.0);\n"
    "  float clear = water.w > 0.0 ? clear_water() : 1.0; vec3 sum = vec3(0.0), light = vec3(0.0); float near = 0.0, solid = 0.0, over = 0.0, shade = 0.0, wet = 0.0, under_text = 0.0, deep;\n"
    "  for (int j = 0; j < inside; ++j) for (int i = 0; i < inside; ++i) {\n"
         // (inside a polygon all the samples are the same: one tells for all)
    "   ivec2 p = to * inside + ivec2(i, j); int count = samples; float each = 1.0;\n"
    "   if (samples > 1 && texelFetch(color_of, p, 0) == texelFetch(color_of, p, samples - 1) && texelFetch(color_of, p, 0) == texelFetch(color_of, p, samples / 2) &&\n"
    "       texelFetch(number_of, p, 0).rg == texelFetch(number_of, p, samples - 1).rg && (lit == 0 || (texelFetch(veil_of, p, 0) == texelFetch(veil_of, p, samples - 1) && texelFetch(light_of, p, 0).a == texelFetch(light_of, p, samples - 1).a))) { count = 1; each = float(samples); }\n"
    "   for (int s = 0; s < count; ++s) {\n"
    "    uvec2 two = uvec2(texelFetch(number_of, p, s).rg * 255.0 + 0.5); uint n = two.x | two.y << 8;\n"
    "    vec3 c = base.rgb; vec4 veil = lit != 0 ? texelFetch(veil_of, p, s) : vec4(0.0); float top = other, part = 0.0;\n"
    "    if (n != 0u) {\n"
    "      uint info = texelFetch(numbers, ivec2(n & 255u, n >> 8), 0).r, sort = info >> 24;\n"
    "      if (sort < 15u) {\n"
    "        vec4 how = change_at(place, int(sort)); how.rgb *= 32767.0 / 32.0;\n"
    "        if (water.w > 0.0 && how.a > 0.0 && how.a < 1.0 && (deep = -texelFetch(depth_of, p, s).r / 512.0) > 0.0) {\n"
    "          wet += each; vec3 own = texelFetch(color_of, p, s).rgb; float most = min((1.0 - how.a) * clear, 0.8), much = most / (1.0 - how.a); how = vec4(how.rgb * much * mix(vec3(1.0), own / max(max(own.r, max(own.g, own.b)), 0.01), 0.45), 1.0 - most); }\n"
    "        else if (ground != 0 && how.a < 0.96) how.rgb += (base.rgb - bare_dot) * 255.0 * clamp(dot(how.rgb, vec3(1.0)) / max(dot(bare_dot, vec3(255.0)), 1.0), 0.0, 1.0);\n"
    "        vec4 made = texelFetch(color_of, p, s);\n"
    "        c = (sort == 0u || made.a > 0.0 ? made.rgb : vec3(float(info >> 16 & 255u), float(info >> 8 & 255u), float(info & 255u)) / 255.0) * how.a + how.rgb / 255.0;\n"
         // a water that nothing is seen through: its small waves are light and dark
    "        if (water.w > 0.0 && how.a >= 1.0 && (deep = -texelFetch(depth_of, p, s).r / 512.0) > 0.0) { wet += each; vec2 lean = ripple(vec3(here / vec2(textureSize(empty, 0)) * view.zw - view.xy, 1.0) * deep, deep); c *= 1.0 + dot(lean, vec2(0.8, 0.6)) * 1.3; }\n"
    "        c = clamp(c, 0.0, 1.0); part = how.a; top = max(other, priority[sort]);\n"
    "      }\n"
    "    }\n"
    "    if (n == 0u) bare += each;\n"
    "    float d = abs(texelFetch(depth_of, p, s).r) * step(0.01, part); near += d * each; solid += step(0.0001, d) * each;\n"
    "    vec3 more = lit != 0 ? texelFetch(light_of, p, s).rgb : vec3(0.0);\n"
    "    if (eyes != 0) { if (n != 0u) c = mix(base.rgb, c, more); more = vec3(0.0); }\n"
    "    int mark = int(veil.a * 255.0 + 0.5); float covered = float(mark >> 4) / 16.0;\n"
    "    if (shades != 0 && top <= priority[0]) shade += texelFetch(light_of, p, s).a * each;\n"
         // the dots of a mesh are dots of the VDP1 as the others, each one mixed by the VDP2: a part of the place has them, the rest what is there
    "    if ((mark & 15) == 1) { vec4 how = change_at(place, 0); c = clamp(c * (1.0 - covered) + veil.rgb * how.a + how.rgb * 32767.0 / 32.0 / 255.0 * covered, 0.0, 1.0); part = max(part, how.a); }\n"
    "    else if (mark > 0 && top <= priority[(mark & 15) - 1]) { c = clamp(c * (1.0 - covered) + veil.rgb + 2.0 * covered * one_change(place, 15).rgb * 32767.0 / 32.0 / 255.0, 0.0, 1.0); part = 1.0; }\n"
    "    if (text_on != 0 && other <= text_priority && (n == 0u || part <= 0.01 || top < text_priority) && ((mark & 15) < 2 || priority[(mark & 15) - 1] < text_priority)) under_text += each;\n"
    "    over += layered != 0 && top < layer_priority ? each : 0.0;\n"
    "    sum += c * each; light += more * part * each; clean += n == 0u ? 0.0 : part * each;\n"
    "   }\n"
    "  }\n"
    "  float all = float(inside * inside * samples);\n"
         // the transparency layer, over it: its color where it is drawn
    "  if (over > 0.0) {\n"
    "    vec4 layer = vec4(0.0);\n"
    "    for (int j = 0; j < inside; ++j) for (int i = 0; i < inside; ++i) for (int s = 0; s < samples; ++s)\n"
    "      if (texelFetch(layer_number, to * inside + ivec2(i, j), s).g > 0.4) layer += vec4(texelFetch(layer_color, to * inside + ivec2(i, j), s).rgb, 1.0);\n"
    "    if (under_part < 1.0) clean *= 1.0 - layer.a / all;\n"
    "    if (layer.a > 0.0) sum = mix(sum, clamp(sum * under_part + (layer.rgb / layer.a * layer_part + layer_more.rgb) * all, 0.0, all), layer.a / all * over / all);\n"
    "  }\n"
    "  out_color = vec4(sum / all, solid / all); out_depth = solid > 0.0 ? near / solid : 0.0; out_light = vec4(light / all, clean / all); out_under = vec4(base.rgb, bare / all); out_shade = vec4(shade, wet, under_text, 0.0) / all;\n"
    "}\n";

/* The picture at the size it is seen, and the text of jo_printf(): its letters are kept as how far each dot is from their outline, then the
   cells of the screen. After all the rest, in the dots of the window: as sharp as it can be. two: how much of it is seen, in blue. kind: 1:
   between the dots of the picture */
static const char       write_fragment[] = VERSION
    "uniform sampler2D one, two; uniform vec2 size; uniform float lines; uniform int kind; in vec2 at; out vec4 color;\n"
    LETTERS_OF_FONT
    "uniform int text_on; uniform vec4 text_place; const int cells_from = " NUMBER_TEXT(LETTERS_ROWS) " * side, text_lines = 66;\n"
    "vec4 text_at(vec2 p) {\n"
    "  vec4 found = vec4(0.0); vec2 cell = (p - text_place.xy) / text_place.zw; ivec2 c = ivec2(floor(cell)); float fine_dot = dot_size * 8.0 * lines / (text_place.w * size.y);\n"
         // (the foot of a letter goes under its cell, the top of a tall one over it)
    "  for (int near = 0; near < 5; ++near) {\n"
    "    ivec2 aside = near < 3 ? ivec2(0, near - 1) : ivec2(near * 2 - 7, 0), k = c - aside; if (k.x < 0 || k.y < 0 || k.y >= text_lines) continue; vec4 own = texelFetch(letters, ivec2(k.x, k.y + cells_from), 0); int letter = int(own.a * 255.0 + 0.5); if (letter == 0) continue;\n"
         // the shades of a font of the game
    "    ivec4 more = ivec4(texelFetch(letters, ivec2(k.x, k.y + cells_from + 2 * text_lines), 0) * 255.0 + 0.5); int shade = more.r - 1, turn = more.b; if (aside.x != 0 && turn == 0 || aside.y != 0 && turn != 0) continue;\n"
         // (a letter lies on its side for a TV that does: jo_tate_set())
    "    vec2 p = (cell - vec2(k)) * 8.0; if (turn == 1) p = vec2(p.y, 8.0 - p.x); else if (turn == 3) p = vec2(8.0 - p.y, p.x);\n"
    "    if (shade >= 0) { float row = clamp(p.y - 0.5, 0.0, 7.0); ivec2 r = ivec2(int(row), shade + cells_from + 3 * text_lines); own.rgb = mix(texelFetch(letters, r, 0).rgb, texelFetch(letters, ivec2(min(r.x + 1, 7), r.y), 0).rgb, fract(row)); }\n"
    "    float weight = float(more.g) * 0.5;\n"
    "    float d = in_cell(letter, p), covers = clamp((d + (d > -reach ? weight : 0.0)) / fine_dot + 0.5, 0.0, 1.0); vec4 border = texelFetch(letters, ivec2(k.x, k.y + cells_from + text_lines), 0);\n"
    "    if (border.a > 0.0) { float under = in_cell(letter, p - 1.0), around = border.a > 0.75 ? clamp((d + 3.0) / fine_dot + 0.5, 0.0, 1.0) * clamp((d + reach) * 3.0, 0.0, 1.0) : max(covers, clamp((under + (under > -reach ? weight : 0.0)) / fine_dot + 0.5, 0.0, 1.0)); own.rgb = mix(border.rgb, own.rgb, covers); covers = around; }\n"
    "    if (covers > found.a) found = vec4(own.rgb, covers);\n"
    "  }\n"
    "  return found;\n"
    "}\n"
    "void main() {\n"
    "  color = vec4(kind != 0 ? textureLod(one, at, 0.0).rgb : texelFetch(one, ivec2(at * vec2(textureSize(one, 0))), 0).rgb, 1.0); if (text_on == 0) return;\n"
    "  vec2 q = at * vec2(textureSize(two, 0)) - 0.5, f = fract(q); ivec2 b = ivec2(floor(q)), last_one = textureSize(two, 0) - 1; float seen_there = 0.0;\n"
    "  for (int k = 0; k < 4; ++k) { ivec2 o = ivec2(k & 1, k >> 1); seen_there += texelFetch(two, clamp(b + o, ivec2(0), last_one), 0).b * (o.x != 0 ? f.x : 1.0 - f.x) * (o.y != 0 ? f.y : 1.0 - f.y); }\n"
    "  vec4 t = text_at(at * vec2(lines * size.x / size.y, lines)); color.rgb = mix(color.rgb, t.rgb, t.a * seen_there);\n"
    "}\n";

/* A thin line of the background with the same surface on both sides is a hole between two polygons: closed */
static const char       mend_fragment[] = VERSION
    "uniform sampler2D one, two, three; uniform int dots; layout(location = 0) out vec4 color; layout(location = 1) out float depth;\n"
    "void main() {\n"
    "  const ivec2 ways[4] = ivec2[4](ivec2(1, 0), ivec2(0, 1), ivec2(1, 1), ivec2(1, -1));\n"
    "  ivec2 p = ivec2(gl_FragCoord.xy); vec4 under = texelFetch(two, p, 0); color = texelFetch(one, p, 0); depth = texelFetch(three, p, 0).r;\n"
    "  if (under.a < 0.01) return;\n"
    "  for (int r = 1; r <= dots; ++r) for (int k = 0; k < 4; ++k) {\n"
    "    ivec2 a = p + ways[k] * r, b = p - ways[k] * r; vec4 ca = texelFetch(one, a, 0), cb = texelFetch(one, b, 0);\n"
    "    if (ca.a < 0.99 || cb.a < 0.99) continue;\n"
    "    float da = texelFetch(three, a, 0).r, db = texelFetch(three, b, 0).r;\n"
    "    if (abs(da / db - 1.0) > 0.4) continue;\n"
    "    color = vec4(color.rgb + ((ca.rgb + cb.rgb) * 0.5 - under.rgb) * under.a, 1.0); depth = (da + db) * 0.5; return;\n"
    "  }\n"
    "}\n";

/* The shadows: see pc_effects.c. Pairs of places all around, turned at each dot, then smoothed */
static const char       hollow_fragment[] = VERSION
    "uniform sampler2D one, two; uniform vec2 size; uniform float penumbra; in vec2 at; out vec4 dark;\n"
         // how much of the shadow of the game there is around, on the same surface
    "float shaded(float d, float turn) {\n"
    "  float wide = d > 0.0 ? clamp(penumbra / d, 0.4, 7.0) : 2.0, sum = 0.0, weight = 0.0001;\n"
    "  for (int i = 0; i < 16; ++i) {\n"
    "    float a = turn * 2.0 + float(i) * 2.39996323; vec2 q = at + vec2(cos(a), sin(a)) * sqrt((float(i) + 0.5) / 16.0) * wide / size;\n"
    "    float e = texture(one, q).r, w = d <= 0.0 ? float(e <= 0.0) : float(e > 0.0 && abs(e / d - 1.0) < 0.25); sum += texture(two, q).r * w; weight += w;\n"
    "  }\n"
    "  return sum / weight;\n"
    "}\n"
    "void main() {\n"
    "  float d = texture(one, at).r, turn = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715)))) * 3.14159265, sum = 0.0, weight = 0.0;\n"
    "  dark = vec4(1.0, penumbra > 0.0 ? shaded(d, turn) : 0.0, 0.0, 1.0); if (d <= 0.0) return;\n"
    "  for (int i = 0; i < 10; ++i) {\n"
    "    float a = turn + float(i) * 2.39996323, reach = (1.0 + 11.0 * (float(i) + 0.5) / 10.0); vec2 o = vec2(cos(a), sin(a)) * reach / size;\n"
    "    float p = texture(one, at + o).r, q = texture(one, at - o).r; weight += 1.0; if (p <= 0.0 || q <= 0.0) continue;\n"
    "    p = d / p; q = d / q; float deep = (p + q) * 0.5 - 1.0; if (deep < 0.12) sum += max(0.0, deep * (1.0 - deep / 0.12) - 0.004 - 0.25 * abs(p - q));\n"
    "  }\n"
    "  dark.r = 1.0 - min(sum / weight * 26.0, 1.0) * 0.6;\n"
    "}\n";
static const char       calm_fragment[] = VERSION
    "uniform sampler2D one, two; uniform vec2 size; in vec2 at; out vec4 dark;\n"
    "void main() {\n"
    "  float d = texture(two, at).r, all = 0.0001; vec4 sum = vec4(0.0);\n"
    "  for (int j = -2; j <= 2; ++j) for (int i = -2; i <= 2; ++i) {\n"
    "    vec2 p = at + vec2(i, j) / size; float e = texture(two, p).r, w = d <= 0.0 || e <= 0.0 ? 0.0 : max(0.0, 1.0 - abs(e / d - 1.0) * 20.0);\n"
    "    sum += texture(one, p) * w; all += w;\n"
    "  }\n"
    "  dark = d <= 0.0 ? texture(one, at) : sum / all;\n"
    "}\n";

/* The lamps and the sun, on the surfaces their depths tell. Between a dot and a light, something nearer to the eye than the way: a
   shadow. color: what comes from the lamps; alpha: what is left of the sun */
/* (a card gives 31 places of 4 numbers between the 2 programs, whatever is in them: the small numbers go by 4) */
static const char       lamps_vertex[] = VERSION
    "uniform sampler2D one; uniform vec4 lamp_places[16], view; uniform int lamps; out vec2 at; flat out vec4 there[4], places[16];\n"
    "void main() {\n"
    "  at = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0; gl_Position = vec4(at * 2.0 - 1.0, 0.0, 1.0);\n"
         // is a lamp seen: else it can be behind a wall. Less and less near the sides, for it not to go out at once
    "  for (int i = 0; i < 16; ++i) {\n"
    "    there[i >> 2][i & 3] = 0.0; vec4 l = lamp_places[i]; places[i] = l; if (i >= lamps || l.z < 0.0) continue;\n"
         // a sprite: as far as the nearest thing it is on
    "    if (l.z == 0.0) {\n"
    "      float near = 0.0;\n"
    "      for (int k = 0; k < 25; ++k) {\n"
    "        float z = textureLod(one, clamp((l.xy + (vec2(k % 5, k / 5) - 2.0) * 0.04 * l.w + view.xy) / view.zw, 0.001, 0.999), 0.0).r; if (z > 0.0 && (near == 0.0 || z < near)) near = z;\n"
    "      }\n"
    "      if (near == 0.0) continue; l = places[i] = vec4(l.xy * near, near, l.w * near);\n"
    "    }\n"
    "    vec2 on = (l.xy / l.z + view.xy) / view.zw, wide = vec2(l.w * 0.1) / l.z / view.zw, side = min(on, 1.0 - on); float sum = 0.0;\n"
    "    for (int k = 0; k < 25; ++k) {\n"
    "      vec2 q = on + (vec2(k % 5, k / 5) - 2.0) * 0.5 * wide; float z = textureLod(one, clamp(q, 0.001, 0.999), 0.0).r; sum += z <= 0.0 || z > l.z - l.w * 0.25 ? 1.0 : 0.0;\n"
    "    }\n"
    "    there[i >> 2][i & 3] = smoothstep(0.0, 0.6, sum / 25.0) * smoothstep(-0.12, 0.04, min(side.x, side.y));\n"
    "  }\n"
    "}\n";
static const char       lamps_fragment[] = VERSION
    "uniform sampler2D one; uniform vec2 size; uniform vec4 lamp_places[16], lamp_colors[16], view, sun; uniform int lamps; uniform sampler2D sun_sees, lamps_see; uniform vec4 bulbs[4], bulb_ways[4]; uniform vec4 sun_map[3]; in vec2 at; flat in vec4 there[4], places[16]; out vec4 lit;\n"
         // view: the middle and the size of the screen of the Saturn, in parts of the distance of the eye
    "vec3 place(vec2 p) { float z = texture(one, p).r; return vec3((p * view.zw - view.xy) * z, z); }\n"
    "float hidden(vec3 from, vec3 way, float thick, float turn, int steps) {\n"
    "  float hits = 0.0;\n"
    "  for (int i = 0; i < steps; ++i) {\n"
    "    vec3 p = from + way * ((float(i) + turn) / float(steps)); if (p.z <= 1.0) break;\n"
    "    vec2 on = (p.xy / p.z + view.xy) / view.zw; if (any(lessThan(on, vec2(0.0))) || any(greaterThan(on, vec2(1.0)))) break;\n"
    "    float z = texture(one, on).r, over = p.z - z; if (z > 0.0 && over > p.z * 0.006 && over < thick) hits += 1.0;\n"
    "  }\n"
    "  return clamp(hits * 0.5, 0.0, 1.0);\n"
    "}\n"
         // what a lamp doesn't see is in its shadow. row: its place in the picture of what the lamps see, a square for each way
    "float in_shadow(vec3 way, float reach, float near, float row, float turn, float leans) {\n"
    "  vec3 w = abs(way); int a = w.x > w.y ? (w.x > w.z ? 0 : 2) : (w.y > w.z ? 1 : 2); float ahead = w[a], sum = 0.0; if (ahead <= near) return 0.0;\n"
    "  vec2 q = vec2(way[(a + 1) % 3], way[(a + 2) % 3]) / ahead * 0.5 + 0.5, cell = vec2(float(a) * 2.0 + (way[a] < 0.0 ? 1.0 : 0.0), row), one_dot = vec2(1.0) / (vec2(textureSize(lamps_see, 0)) / vec2(6.0, 4.0));\n"
    "  ahead -= ahead * (0.012 + 0.03 * leans) + reach * 0.004; float mine = ((reach + near) - 2.0 * reach * near / ahead) / (reach - near) * 0.5 + 0.5;\n"
    "  for (int i = 0; i < 8; ++i) { float t = (turn + float(i) * 0.381966) * 6.2831853; vec2 o = vec2(cos(t), sin(t)) * sqrt((float(i) + 0.5) / 8.0) * 2.2 * one_dot; sum += texture(lamps_see, (cell + clamp(q + o, one_dot, 1.0 - one_dot)) / vec2(6.0, 4.0)).r < mine ? 0.125 : 0.0; }\n"
    "  return sum;\n"
    "}\n"
    "void main() {\n"
    "  vec3 p = place(at); lit = vec4(0.0, 0.0, 0.0, 1.0); if (p.z <= 0.0) return;\n"
    "  vec2 o = 1.5 / size; vec3 l = place(at - vec2(o.x, 0.0)), r = place(at + vec2(o.x, 0.0)), t = place(at - vec2(0.0, o.y)), b = place(at + vec2(0.0, o.y));\n"
    "  vec3 across = abs(r.z - p.z) < abs(p.z - l.z) ? r - p : p - l, down = abs(b.z - p.z) < abs(p.z - t.z) ? b - p : p - t;\n"
    "  vec3 n = normalize(cross(across, down)); if (dot(n, p) > 0.0) n = -n;\n"
    "  float turn = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));\n"
    "  vec3 from = p + n * p.z * 0.004;\n"
    "  for (int i = 0; i < lamps; ++i) {\n"
    "    if (there[i >> 2][i & 3] <= 0.0) continue; vec3 way = places[i].xyz - p; float reach = places[i].w, d = length(way), k = d / reach; if (k >= 1.0) continue;\n"
    "    float falls = (1.0 - k * k) * (1.0 - k * k) / (1.0 + 12.0 * k * k), faces = clamp(dot(n, way / max(d, 0.001)) * 0.8 + 0.2, 0.0, 1.0) * there[i >> 2][i & 3];\n"
    "    if (falls * faces < 0.004) continue;\n"
    "    lit.rgb += lamp_colors[i].rgb * falls * faces * (1.0 - hidden(from, way * 0.85, reach * 0.15, turn, 10));\n"
    "  }\n"
         // the lamps that the game has lit its polygons with: what they are told, less where something is before them
    "  for (int i = 0; i < 4; ++i) {\n"
    "    vec3 way = bulbs[i].xyz - p; float reach = bulbs[i].w, d = length(way), k = d / max(reach, 0.001); if (reach <= 0.0 || k >= 1.0) continue;\n"
    "    float leans = clamp(dot(n, way / max(d, 0.001)), 0.0, 1.0), much = (1.0 - k * k) * (1.0 - k * k) * leans * bulb_ways[i].y; if (much < 0.004) continue;\n"
    "    lit.a *= 1.0 - 0.75 * smoothstep(0.0, 0.3, much) * in_shadow(from - bulbs[i].xyz, reach, bulb_ways[i].x, float(i), turn, 1.0 - leans);\n"
    "  }\n"
    "  if (sun.w <= 0.0) return;\n"
         // what the sun sees is in its light: looked at in a few places around, for soft sides
    "  float faces = dot(n, sun.xyz), dark = 0.0; vec4 q = vec4(p + n * length(vec2(length(across), length(down))) * 0.5, 1.0); vec3 m = vec3(dot(sun_map[0], q), dot(sun_map[1], q), dot(sun_map[2], q)) * 0.5 + 0.5;\n"
    "  float rim = max(abs(m.x - 0.5), abs(m.y - 0.5)) * 2.0;\n"
    "  if (rim < 1.0 && m.z < 1.0 && faces > 0.0) {\n"
    "    for (int i = 0; i < 12; ++i) {\n"
    "      float a = (turn + float(i) * 0.381966) * 6.2831853; vec2 o = vec2(cos(a), sin(a)) * sqrt((float(i) + 0.5) / 12.0) * 2.5 / vec2(textureSize(sun_sees, 0));\n"
    "      dark += texture(sun_sees, m.xy + o).r < m.z - 0.0012 - 0.002 * (1.0 - faces) ? 1.0 / 12.0 : 0.0;\n"
    "    }\n"
    "    dark *= 1.0 - smoothstep(0.8, 1.0, rim);\n"
    "  }\n"
    "  if (faces > 0.0) dark = max(dark, hidden(from, sun.xyz * p.z * 0.10, p.z * 0.05, turn, 10));\n"
    "  float turned = smoothstep(-0.30, 0.45, faces), sunny = turned * (1.0 - dark);\n"        // (the back of a thing is lit by the sky)
    "  lit.a *= 1.0 - sun.w * (0.16 * (1.0 - turned) + 0.36 * dark * turned); lit.rgb += sun.w * (sunny * vec3(0.048, 0.038, 0.020) + (1.0 - sunny) * vec3(0.004, 0.008, 0.016));\n"
    "}\n";

/* What the air shows between the eye and the things: around a lamp, in the light of the sun that goes past what is before it, and the color
   of the sky, more and more with the distance. color: what it adds; alpha: what is left of the thing */
static const char       air_fragment[] = VERSION
    "uniform sampler2D one, sun_sees; uniform vec2 size; uniform vec4 lamp_places[16], lamp_colors[16], view, sun, haze, sun_map[3]; uniform int lamps; in vec2 at; flat in vec4 there[4], places[16]; out vec4 air;\n"
    "void main() {\n"
    "  float z = texture(one, at).r; vec3 ray = vec3(at * view.zw - view.xy, 1.0); float stretch = length(ray), end = z > 0.0 ? z * stretch : 1.0e9; ray /= stretch; air = vec4(0.0, 0.0, 0.0, 1.0);\n"
         // a lamp: all the light that comes from the way of the look, up to the thing it ends on
    "  for (int i = 0; i < lamps; ++i) {\n"
    "    float seen = there[i >> 2][i & 3], reach = places[i].w; if (seen <= 0.0) continue; float along = dot(places[i].xyz, ray), side = length(places[i].xyz - ray * along) / reach; if (side >= 1.0) continue;\n"
    "    float wide = sqrt(side * side + 0.01), much = (atan((min(end, along + reach) - along) / reach / wide) + atan(min(along, reach) / reach / wide)) / wide; air.rgb += lamp_colors[i].rgb * seen * max(much, 0.0) * (1.0 - side) * (1.0 - side) * 0.010;\n"
    "  }\n"
    "  if (z <= 0.0 || sun.w <= 0.0) return;\n"
    "  float turn = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715)))), lit = 0.0, dark = 0.0, there_is = 0.0;\n"
    "  for (int i = 0; i < 16; ++i) {\n"
    "    vec4 p = vec4(ray * end * (float(i) + turn) / 16.0, 1.0); vec3 m = vec3(dot(sun_map[0], p), dot(sun_map[1], p), dot(sun_map[2], p)) * 0.5 + 0.5; if (any(lessThan(m, vec3(0.0))) || any(greaterThan(m, vec3(1.0)))) continue;\n"
    "    there_is += 1.0; if (textureLod(sun_sees, m.xy, 0.0).r < m.z - 0.002) dark += 1.0; else lit += 1.0;\n"
    "  }\n"
         // the same everywhere, it is only a veil: what is seen is the shadows in it
    "  float toward = max(dot(ray, sun.xyz), 0.0), shaft = there_is > 0.0 ? lit / 16.0 * smoothstep(0.0, 0.25, dark / there_is) : 0.0; air.rgb += vec3(1.0, 0.93, 0.78) * shaft * sun.w * (0.05 + 0.20 * toward * toward * toward);\n"
    "  float k = z * haze.w, much = (1.0 - exp(-k * sqrt(k))) * 0.45 * sun.w; air.a = 1.0 - much; air.rgb += haze.rgb * much;\n"
    "}\n";

/* The light: what is bright, made smaller and smaller, then bigger again with all the sizes together */
static const char       bright_fragment[] = VERSION
    "uniform sampler2D one, two; in vec2 at; out vec4 light;\n"
    "void main() {\n"
    "  vec4 c = texture(one, at), own = texture(two, at); float most = max(c.r, max(c.g, c.b)), least = min(c.r, min(c.g, c.b));\n"
    "  float over = max(most - 0.72, 0.0) / 0.28; over *= over * (0.10 + 0.90 * (most - least) / max(most, 0.001)) * c.a * smoothstep(0.7, 1.0, own.a);\n"
    "  light = vec4(c.rgb * over * 0.7 + own.rgb * 1.6, 1.0);\n"
    "}\n";
static const char       smaller_fragment[] = VERSION
    "uniform sampler2D one; uniform vec2 size; in vec2 at; out vec4 light;\n"
    "vec4 g(float x, float y) { return texture(one, at + vec2(x, y) / size); }\n"
    "void main() { light = g(0.0, 0.0) * 0.25 + (g(-1.0, -1.0) + g(1.0, -1.0) + g(-1.0, 1.0) + g(1.0, 1.0)) * 0.125 + (g(-2.0, 0.0) + g(2.0, 0.0) + g(0.0, -2.0) + g(0.0, 2.0)) * 0.0625; }\n";
static const char       bigger_fragment[] = VERSION
    "uniform sampler2D one, two; uniform vec2 size; in vec2 at; out vec4 light;\n"
    "vec4 g(float x, float y) { return texture(one, at + vec2(x, y) / size); }\n"
    "void main() { light = texture(two, at) + (g(0.0, 0.0) * 4.0 + (g(-1.0, 0.0) + g(1.0, 0.0) + g(0.0, -1.0) + g(0.0, 1.0)) * 2.0 + g(-1.0, -1.0) + g(1.0, -1.0) + g(-1.0, 1.0) + g(1.0, 1.0)) / 16.0; }\n";

/* All together. The light also falls on what is around it; a color never goes over the most: it gets there softly */
static const char       last_fragment[] = VERSION
    "uniform sampler2D one, two, three, four, airs; uniform float glows, shadows, lights, sharp, clear; uniform vec4 spot; uniform int kind; in vec2 at; out vec4 color;\n"
         // the 3D only: a letter keeps its colors. Never beyond the colors around
    "vec3 sharper(vec3 own) {\n"
    "  vec2 o = sharp / vec2(textureSize(one, 0)); vec3 a = texture(one, at + vec2(o.x, 0.0)).rgb, b = texture(one, at - vec2(o.x, 0.0)).rgb, d = texture(one, at + vec2(0.0, o.y)).rgb, e = texture(one, at - vec2(0.0, o.y)).rgb;\n"
    "  vec3 low = min(own, min(min(a, b), min(d, e))), high = max(own, max(max(a, b), max(d, e))); return clamp(own + (own - (a + b + d + e) * 0.25) * 0.9, low, high);\n"
    "}\n"
    "vec3 graded(vec3 c) {\n"
    "  float y = dot(c, vec3(0.299, 0.587, 0.114)); vec3 bent = c * c * (3.0 - 2.0 * c); vec2 side = at * 2.0 - 1.0;\n"
    "  if (kind == 1) return clamp(mix(vec3(y), mix(c, bent, 0.25), 1.22), 0.0, 1.0);\n"
    "  if (kind == 2) return clamp(mix(c, bent, 0.15) * vec3(1.06, 1.00, 0.88) + vec3(0.010, 0.004, 0.0), 0.0, 1.0);\n"
    "  if (kind == 3) return clamp((mix(c, bent, 0.35) * mix(vec3(0.90, 1.00, 1.10), vec3(1.08, 1.00, 0.90), smoothstep(0.1, 0.8, y))) * (1.0 - 0.22 * dot(side, side) * 0.5), 0.0, 1.0);\n"
    "  return c;\n"
    "}\n"
    "void main() {\n"
    "  vec4 c = texelFetch(one, ivec2(gl_FragCoord.xy), 0); if (sharp > 0.0) c.rgb = mix(c.rgb, sharper(c.rgb), c.a); vec3 light = texture(three, at).rgb * glows;\n"
    "  vec2 dark = texture(two, at).rg; c.rgb *= mix(1.0, dark.r, shadows * c.a) * (1.0 - dark.g * shadows);\n"
    "  vec4 lit = mix(vec4(0.0, 0.0, 0.0, 1.0), texture(four, at), lights * c.a); c.rgb *= lit.a;\n"
    "  vec3 halo = light * 0.42, fall = c.rgb * light * 1.1 * c.a + (c.rgb * 3.0 + 0.10) * lit.rgb;\n"
    "  c.rgb = c.rgb + (1.0 - c.rgb) * (1.0 - exp(-(halo + fall)));\n"
    "  if (clear < 1.0) { vec4 air = texture(airs, at); c.rgb = c.rgb * mix(1.0, air.a, c.a) + (1.0 - c.rgb) * (1.0 - exp(-air.rgb)); }\n"
         // the rays of the sun: what is between a dot and it lets them go through, or not
    "  if (spot.z > 0.0) {\n"
    "    vec2 way = (spot.xy - at) * 0.9 / 24.0; float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), sum = 0.0, far = length((spot.xy - at) * vec2(spot.w, 1.0));\n"
    "    for (int i = 0; i < 24; ++i) { vec2 p = at + way * (float(i) + turn); sum += any(lessThan(p, vec2(0.0))) || any(greaterThan(p, vec2(1.0))) ? 0.6 : 1.0 - texture(one, p).a; }\n"
    "    float rays = sum / 24.0; rays *= rays; c.rgb += (1.0 - c.rgb) * vec3(1.0, 0.92, 0.74) * rays * (exp(-far * 3.2) * 0.34 + exp(-far * 16.0) * 0.5) * spot.z;\n"
    "  }\n"
    "  color = vec4(graded(c.rgb), 1.0);\n"
    "}\n";

/* The light antialiasing: few samples in a picture, but each picture has them at another place, and goes on from the one before. A surface is
   found there by its distance and by how the camera has moved; what goes with the camera (the car of the player) is where it was.
   What isn't near the colors around the dot is another thing: it is brought back to them. What moves keeps less of the pictures before: each
   time that they are read at another place, they lose some of their details */
static const char       steady_fragment[] = VERSION
    "uniform sampler2D one, two, three, four; uniform vec2 size; uniform vec4 view, path[4]; uniform int kind; layout(location = 0) out vec4 color; layout(location = 1) out vec4 kept;\n"
    "vec3 apart(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25))); }\n"
    "vec3 together(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }\n"
         // a curve through 4 dots each way, not a straight line: the picture isn't blurred each time that it is read
    "vec3 before(vec2 at) {\n"
    "  vec2 p = at * size, c = floor(p - 0.5) + 0.5, f = p - c, a = f * (-0.5 + f * (1.0 - 0.5 * f)), b = 1.0 + f * f * (-2.5 + 1.5 * f), d = f * (0.5 + f * (2.0 - 1.5 * f)), e = f * f * (-0.5 + 0.5 * f), m = b + d;\n"
    "  vec2 l = (c - 1.0) / size, n = (c + d / m) / size, r = (c + 2.0) / size;\n"
    "  vec4 sum = vec4(textureLod(two, vec2(n.x, l.y), 0.0).rgb, 1.0) * m.x * a.y + vec4(textureLod(two, vec2(l.x, n.y), 0.0).rgb, 1.0) * a.x * m.y + vec4(textureLod(two, n, 0.0).rgb, 1.0) * m.x * m.y\n"
    "    + vec4(textureLod(two, vec2(r.x, n.y), 0.0).rgb, 1.0) * e.x * m.y + vec4(textureLod(two, vec2(n.x, r.y), 0.0).rgb, 1.0) * m.x * e.y;\n"
    "  return max(sum.rgb / sum.a, 0.0);\n"
    "}\n"
    "vec3 brought(vec3 c, vec3 middle, vec3 room, out float moved) { vec3 d = c - middle, u = abs(d / max(room, vec3(0.002))); float most = max(u.x, max(u.y, u.z)); moved = most; return most > 1.0 ? middle + d / most : c; }\n"
    "void main() {\n"
    "  ivec2 p = ivec2(gl_FragCoord.xy), most = ivec2(size) - 1; vec3 own = texelFetch(one, p, 0).rgb, sum = vec3(0.0), squares = vec3(0.0); float far = 1e9, bare = 1.0;\n"
    "  color = kept = vec4(own, 1.0); if (kind == 0) return;\n"
    "  for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {\n"
    "    ivec2 q = clamp(p + ivec2(i, j), ivec2(0), most); vec3 c = apart(texelFetch(one, q, 0).rgb); sum += c; squares += c * c;\n"
    "    float d = texelFetch(three, q, 0).r; if (d > 0.0 && d < far) far = d; bare = min(bare, texelFetch(four, q, 0).a);\n"
    "  }\n"
    "  if (bare > 0.999) return;\n"
    "  vec2 at = gl_FragCoord.xy / size, there = at; vec3 middle = sum / 9.0, room = sqrt(max(squares / 9.0 - middle * middle, vec3(0.0))) * 1.1, mine = apart(own);\n"
    "  if (far < 1e8) { vec3 v = vec3(at * view.zw - view.xy, 1.0) * far / 512.0; v = v.x * path[0].xyz + v.y * path[1].xyz + v.z * path[2].xyz + path[3].xyz; there = v.z > 0.0 ? (v.xy / v.z + view.xy) / view.zw : vec2(-1.0); }\n"
    "  float off = 1e9, same; vec3 was = vec3(0.0), stay = brought(apart(before(at)), middle, room, same);\n"
    "  if (all(greaterThan(there, vec2(0.0))) && all(lessThan(there, vec2(1.0)))) was = brought(apart(before(there)), middle, room, off);\n"
    "  if (off > max(same, 1.0) * 1.5) was = stay;\n"
    "  float moving = clamp(length((there - at) * size) * 0.5, 0.0, 1.0), fresh = mix(0.1, 0.4, moving), wa = (1.0 - fresh) / (1.0 + was.x), wb = fresh / (1.0 + mine.x); vec3 c = clamp(together((was * wa + mine * wb) / (wa + wb)), 0.0, 1.0);\n"
    "  color = kept = vec4(c, 1.0);\n"
    "}\n";

typedef struct { GLuint name; GLint size, shake, details, adding, path, quads, lit, even, shades, bands, shifted, penumbra, classes, kind, fine, eyes, of_bytes, text_on, text_priority, text_place, lines, layered, layer_priority, layer_part, under_part, layer_more, scale, inside, samples, dots, priority, glows, shadows, smooth_screens, lamp_places, lamp_colors, view, sun, lamps, lights, ground, maps, soft, sun_map, sharp, spot, sky, water, water_across, water_time, lamp, face, bulbs, bulb_ways, inner, haze, clear; } program;
static program          drawing, drawing_plain, sun_drawing, lamp_drawing, joining, mending, hollow, calm, lighting, airing, wetting, bright, smaller, bigger, last, steady, writing;

static SDL_Window       *behind = NULL;         // (OpenGL asks for a window: never shown)
static SDL_GLContext    context = NULL;
static char             name[128] = "";
static GLint            most_samples = 1;
static bool             lost = false, can_light = false;
static char             refused[512] = "";      // what the card said

static void             refuse(const char *says)
{
    if (says != refused)
        snprintf(refused, sizeof(refused), "%s", says);
    pc_config_note("OpenGL: a program is refused", refused);
}

/*
** The making of the programs, most of the time that a game takes to start. The card's maker works on several at once if they are all
** asked for before the first one is waited for; what comes out is kept on the disk for the next times
*/
#define MOST_PROGRAMS   PC_CARD_PROGRAMS
#define KEPT_FILES      16              // several cards, several versions of the engine: the oldest ones are written over
#define KEPT_MARK       0x4A4F5043u
#define MOST_KEPT       (16 << 20)      // bytes of a program
typedef struct { unsigned int mark, hash, format, length, sum; } kept_header;
static struct { PFNGLGETPROGRAMBINARYPROC get; PFNGLPROGRAMBINARYPROC put; PFNGLPROGRAMPARAMETERIPROC ask; } binary;
static struct { program *p; GLuint vertex, fragment; unsigned int hash; bool kept; } asked_for[MOST_PROGRAMS];
static int              asked_count = 0;
static unsigned int     card_hash = 0;

/* (FNV-1a) */
static unsigned int     hash_of(unsigned int hash, const void *data, size_t size)
{
    const unsigned char *from = data;

    while (size-- > 0)
        hash = (hash ^ *from++) * 16777619u;
    return hash;
}

static void             open_binaries(void)
{
    void                (APIENTRY *many)(GLuint) = NULL;
    GLint               formats = 0;

    card_hash = 2166136261u;
    for (GLenum i = GL_VENDOR; i <= GL_VERSION; ++i)
    {
        const char * const text = (const char *)gl.GetString(i);

        card_hash = hash_of(card_hash, text, text != NULL ? strlen(text) : 0);
    }
    if (SDL_GL_ExtensionSupported("GL_KHR_parallel_shader_compile"))
        many = (void (APIENTRY *)(GLuint))SDL_GL_GetProcAddress("glMaxShaderCompilerThreadsKHR");
    if (many != NULL)
        many(~0u);              // (as many as its maker likes)
    if (!SDL_GL_ExtensionSupported("GL_ARB_get_program_binary"))
        return;
    gl.GetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &formats);
    binary.get = (PFNGLGETPROGRAMBINARYPROC)SDL_GL_GetProcAddress("glGetProgramBinary");
    binary.put = (PFNGLPROGRAMBINARYPROC)SDL_GL_GetProcAddress("glProgramBinary");
    binary.ask = (PFNGLPROGRAMPARAMETERIPROC)SDL_GL_GetProcAddress("glProgramParameteri");
    if (formats <= 0 || binary.put == NULL || binary.ask == NULL)
        binary.get = NULL;
}

static FILE             *kept_file(int number, unsigned int hash, const char *mode)
{
    char                path[PC_PATH], *folder = SDL_GetPrefPath("Jo Engine", "Graphics card");
    int                 length;

    if (folder == NULL)
        return NULL;
    length = snprintf(path, sizeof(path), "%sprogram_%02d_%02u.bin", folder, number, hash % KEPT_FILES);
    SDL_free(folder);
    return length < 0 || length >= (int)sizeof(path) ? NULL : pc_file_open(path, mode);
}

static bool             read_kept(int number, unsigned int hash, GLuint name)
{
    FILE * const        f = binary.get != NULL ? kept_file(number, hash, "rb") : NULL;
    kept_header         h;
    void                *data = NULL;
    GLint               good = 0;

    if (f == NULL)
        return false;
    if (fread(&h, sizeof(h), 1, f) == 1 && h.mark == KEPT_MARK && h.hash == hash && h.length > 0 && h.length <= MOST_KEPT && (data = SDL_malloc(h.length)) != NULL &&
        fread(data, 1, h.length, f) == h.length && hash_of(hash, data, h.length) == h.sum)
    {
        binary.put(name, h.format, data, (GLsizei)h.length);
        gl.GetProgramiv(name, GL_LINK_STATUS, &good);
        while (gl.GetError() != GL_NO_ERROR)
            ;
    }
    SDL_free(data);
    fclose(f);
    return good != 0;
}

static void             keep_program(int number, unsigned int hash, GLuint name)
{
    kept_header         h = {KEPT_MARK, hash, 0, 0, 0};
    GLint               size = 0;
    GLenum              format = 0;
    void                *data;
    FILE                *f;

    if (binary.get == NULL)
        return;
    gl.GetProgramiv(name, GL_PROGRAM_BINARY_LENGTH, &size);
    if (size <= 0 || size > MOST_KEPT || (data = SDL_malloc((size_t)size)) == NULL)
        return;
    binary.get(name, size, &size, &format, data);
    h.format = format;
    h.length = (unsigned int)size;
    h.sum = hash_of(hash, data, h.length);
    if (gl.GetError() == GL_NO_ERROR && size > 0 && (f = kept_file(number, hash, "wb")) != NULL)
    {
        fwrite(&h, sizeof(h), 1, f);
        fwrite(data, 1, h.length, f);
        fclose(f);
    }
    SDL_free(data);
}

static GLuint           shader(GLenum kind, const char *text)
{
    const GLuint        s = gl.CreateShader(kind);

    gl.ShaderSource(s, 1, &text, NULL);
    gl.CompileShader(s);
    return s;
}

static bool             is_refused(GLuint s)
{
    GLint               good = 0;
    char                says[512];

    gl.GetShaderiv(s, GL_COMPILE_STATUS, &good);
    if (good)
        return false;
    gl.GetShaderInfoLog(s, sizeof(says), NULL, says);
    refuse(says);
    return true;
}

static void             ask_program(program *p, const char *vertex, const char *fragment)
{
    const int           n = asked_count++;
    const unsigned int  hash = hash_of(hash_of(card_hash, vertex, strlen(vertex)), fragment, strlen(fragment));

    p->name = gl.CreateProgram();
    asked_for[n].p = p;
    asked_for[n].hash = hash;
    asked_for[n].kept = read_kept(n, hash, p->name);
    if (asked_for[n].kept)
        return;
    if (binary.get != NULL)
        binary.ask(p->name, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
    asked_for[n].vertex = shader(GL_VERTEX_SHADER, vertex);
    asked_for[n].fragment = shader(GL_FRAGMENT_SHADER, fragment);
    gl.AttachShader(p->name, asked_for[n].vertex);
    gl.AttachShader(p->name, asked_for[n].fragment);
    gl.LinkProgram(p->name);
}

static bool             take_program(int n)
{
    program * const     p = asked_for[n].p;
    GLint               good = asked_for[n].kept;

    if (!good)
        gl.GetProgramiv(p->name, GL_LINK_STATUS, &good);
    if (!good)
    {
        if (is_refused(asked_for[n].vertex) || is_refused(asked_for[n].fragment))
            return false;
        gl.GetProgramInfoLog(p->name, sizeof(refused), NULL, refused);
        refuse(refused);
        return false;
    }
    if (!asked_for[n].kept)
        keep_program(n, asked_for[n].hash, p->name);
    pc_splash_program_made();
    gl.UseProgram(p->name);
    for (int i = 0; i < UNITS; ++i)
        gl.Uniform1i(gl.GetUniformLocation(p->name, unit_names[i]), i);
#define PLACE_OF(X) p->X = gl.GetUniformLocation(p->name, #X)
    PLACE_OF(size); PLACE_OF(shake); PLACE_OF(path); PLACE_OF(quads); PLACE_OF(lit); PLACE_OF(even); PLACE_OF(shades); PLACE_OF(bands); PLACE_OF(shifted); PLACE_OF(penumbra); PLACE_OF(classes); PLACE_OF(kind); PLACE_OF(fine); PLACE_OF(eyes); PLACE_OF(of_bytes); PLACE_OF(text_on); PLACE_OF(text_priority); PLACE_OF(text_place); PLACE_OF(lines); PLACE_OF(layered); PLACE_OF(layer_priority); PLACE_OF(layer_part); PLACE_OF(under_part); PLACE_OF(layer_more); PLACE_OF(scale); PLACE_OF(inside); PLACE_OF(samples); PLACE_OF(dots); PLACE_OF(priority);
    PLACE_OF(glows); PLACE_OF(shadows); PLACE_OF(smooth_screens); PLACE_OF(details); PLACE_OF(adding);
    PLACE_OF(lamp_places); PLACE_OF(lamp_colors); PLACE_OF(view); PLACE_OF(sun); PLACE_OF(lamps); PLACE_OF(lights);
    PLACE_OF(ground); PLACE_OF(maps); PLACE_OF(soft); PLACE_OF(sun_map); PLACE_OF(sharp); PLACE_OF(spot); PLACE_OF(sky); PLACE_OF(water); PLACE_OF(water_across); PLACE_OF(water_time); PLACE_OF(lamp); PLACE_OF(face); PLACE_OF(bulbs); PLACE_OF(bulb_ways); PLACE_OF(inner); PLACE_OF(haze); PLACE_OF(clear);
    return true;
}

static bool             get_functions(void)
{
    bool                all = true;

#define GET(TYPE, NAME) all &= (gl.NAME = (TYPE)SDL_GL_GetProcAddress("gl" #NAME)) != NULL;
#define GET_FIRST(TYPE, NAME, ARGUMENTS) all &= (gl.NAME = (TYPE (APIENTRY *) ARGUMENTS)SDL_GL_GetProcAddress("gl" #NAME)) != NULL;
    FUNCTIONS(GET)
    FIRST_FUNCTIONS(GET_FIRST)
    return all;
}

static GLuint           texture(int unit, GLenum kind)
{
    GLuint              t;

    gl.GenTextures(1, &t);
    gl.ActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    gl.BindTexture(kind, t);
    if (kind != GL_TEXTURE_2D_MULTISAMPLE)
    {
        gl.TexParameteri(kind, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.TexParameteri(kind, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.TexParameteri(kind, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.TexParameteri(kind, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    return t;
}

static GLuint           memory, palette, places, seen;     // of the screen that turns
static GLuint           letters;        // the shapes of the letters of a text, then its cells
static GLuint           atlas, sorted_order, vram, commands, numbers, empty, shifts, change, shape, nothing, corners, order;

static void             make_letters(void)
{
    static unsigned char all[TEXT_ROWS][LETTERS_WIDTH][4];

    for (int code = PC_FIRST_GLYPH; code <= PC_COPYRIGHT; ++code)
        for (int i = 0; i < PC_TEXT_LETTER_SIDE * PC_TEXT_LETTER_SIDE; ++i)
        {
            const int   at = code - LETTERS_FIRST;
            const char  dot = pc_text_letters[code - PC_FIRST_GLYPH][i];

            all[at / LETTERS_IN_A_ROW * PC_TEXT_LETTER_SIDE + i / PC_TEXT_LETTER_SIDE][at % LETTERS_IN_A_ROW * PC_TEXT_LETTER_SIDE + i % PC_TEXT_LETTER_SIDE][0] =
                (unsigned char)(((dot == PC_LETTER_OTHER ? '\\' : dot) - PC_LETTER_FIRST) * 255 / PC_LETTER_LEVELS);
        }
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, LETTERS_WIDTH, TEXT_ROWS, 0, GL_RGBA, GL_UNSIGNED_BYTE, all);
}

static bool             open_card(void)
{
    static const char * const slow[] = {"llvmpipe", "softpipe", "SwiftShader", "GDI Generic", "Basic Render"};    // (a processor that plays the card)
    const char          *it;
    int                 needed, kept = 0;

    if (SDL_WasInit(SDL_INIT_VIDEO) == 0 && SDL_InitSubSystem(SDL_INIT_VIDEO) != 0)
        return false;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    behind = SDL_CreateWindow(pc_title, 0, 0, 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (behind == NULL || (context = SDL_GL_CreateContext(behind)) == NULL || !get_functions())
        return false;
    it = (const char *)gl.GetString(GL_RENDERER);
    snprintf(name, sizeof(name), "%s", it != NULL ? it : "?");
    for (size_t i = 0; pc_set.drawing == PC_BY_AUTO && i < SDL_arraysize(slow); ++i)
        if (strstr(name, slow[i]) != NULL)
            return false;
    gl.GetIntegerv(GL_MAX_COLOR_TEXTURE_SAMPLES, &most_samples);
    pc_start_done("OpenGL");
    open_binaries();
    ask_program(&drawing, draw_vertex, draw_fragment);
    ask_program(&drawing_plain, draw_vertex, plain_fragment);
    ask_program(&joining, whole_vertex, join_fragment);
    ask_program(&mending, whole_vertex, mend_fragment);
    ask_program(&wetting, whole_vertex, wet_fragment);
    ask_program(&hollow, whole_vertex, hollow_fragment);
    ask_program(&calm, whole_vertex, calm_fragment);
    ask_program(&bright, whole_vertex, bright_fragment);
    ask_program(&smaller, whole_vertex, smaller_fragment);
    ask_program(&bigger, whole_vertex, bigger_fragment);
    ask_program(&last, whole_vertex, last_fragment);
    ask_program(&steady, whole_vertex, steady_fragment);
    ask_program(&writing, whole_vertex, write_fragment);
    needed = asked_count;
    ask_program(&lighting, lamps_vertex, lamps_fragment);
    ask_program(&airing, lamps_vertex, air_fragment);
    ask_program(&sun_drawing, sun_vertex, shadow_fragment);
    ask_program(&lamp_drawing, lamp_vertex, shadow_fragment);
    can_light = true;
    for (int n = 0; n < asked_count; ++n)
        if (!take_program(n))
        {
            if (n < needed)
                return false;
            can_light = false;      // (the rest goes on without it)
        }
    for (int n = 0; n < asked_count; ++n)
        kept += asked_for[n].kept;
    pc_start_done(kept == asked_count ? "programs kept" : "programs made");
    vram = texture(VRAM, GL_TEXTURE_2D);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RG8UI, VRAM_WIDTH, VRAM_HEIGHT, 0, GL_RG_INTEGER, GL_UNSIGNED_BYTE, NULL);
    atlas = texture(ATLAS, GL_TEXTURE_2D);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, PC_ATLAS_SIDE, PC_ATLAS_SIDE, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, NULL);
    commands = texture(COMMANDS, GL_TEXTURE_2D);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32I, COMMANDS_WIDTH, COMMANDS_HEIGHT, 0, GL_RGBA_INTEGER, GL_INT, NULL);
    numbers = texture(NUMBERS, GL_TEXTURE_2D);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_R32UI, NUMBERS_SIDE, NUMBERS_SIDE, 0, GL_RED_INTEGER, GL_UNSIGNED_INT, NULL);
    empty = texture(EMPTY, GL_TEXTURE_2D);
    shifts = texture(SHIFTS, GL_TEXTURE_2D);
    change = texture(CHANGE, GL_TEXTURE_2D_ARRAY);
    memory = texture(MEMORY, GL_TEXTURE_2D);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RG8UI, VRAM_WIDTH, VRAM_HEIGHT, 0, GL_RG_INTEGER, GL_UNSIGNED_BYTE, NULL);
    palette = texture(PALETTE, GL_TEXTURE_2D);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_R32UI, PALETTE_WIDTH, 1, 0, GL_RED_INTEGER, GL_UNSIGNED_INT, NULL);
    letters = texture(LETTERS, GL_TEXTURE_2D);
    make_letters();
    places = texture(PLACES, GL_TEXTURE_2D);
    seen = texture(SEEN, GL_TEXTURE_2D);
    gl.GenVertexArrays(1, &nothing);
    gl.GenVertexArrays(1, &shape);
    gl.BindVertexArray(shape);
    gl.GenBuffers(1, &corners);
    gl.GenBuffers(1, &order);
    gl.GenBuffers(1, &sorted_order);
    gl.BindBuffer(GL_ARRAY_BUFFER, corners);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, order);
#define FIELD(PLACE, COUNT, NAME) \
    gl.EnableVertexAttribArray(PLACE); \
    gl.VertexAttribPointer(PLACE, COUNT, GL_FLOAT, GL_FALSE, sizeof(pc_card_vertex), (const void *)offsetof(pc_card_vertex, NAME))
    FIELD(0, 3, x);
    FIELD(1, 2, u);
    FIELD(2, 3, shade);
    FIELD(3, 1, command);
    gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    return gl.GetError() == GL_NO_ERROR;
}

/* (another context can be the one of the window's drawing) */
static bool             take(void)
{
    if (!lost && SDL_GL_GetCurrentContext() != context)
        lost = SDL_GL_MakeCurrent(behind, context) != 0;
    return !lost;
}

_Bool                   pc_card_there(void)
{
    static int          there = -1;

    if (pc_set.drawing == PC_BY_PROCESSOR || lost || (pc_set.drawing == PC_BY_AUTO && pc_device_script()) || !pc_shot_near())
        return false;                   // (a hidden run: the pictures are to be the same on all the computers)
    if (there < 0)
    {
        there = open_card();
        fprintf(stderr, there ? "PC: drawn by the graphics card: %s\n" : "PC: drawn by the processor (the graphics card can't: %s)\n", name);
        if (!there)
        {
            pc_config_note("OpenGL can't be used, the processor draws", name);
            lost = true;
        }
    }
    return there == 1 && !lost;
}

/* (without its maker's words: "GeForce RTX 4070") */
const char              *pc_card_name(void)
{
    const char * const  after = strncmp(name, "NVIDIA ", 7) == 0 ? name + 7 : name;

    return after;
}

/*
** How long the card takes for each part of its work: told when the program closes, for who looks for what is slow
*/
typedef enum { STEP_START, STEP_OPAQUE, STEP_MIXED, STEP_SUN, STEP_JOIN, STEP_MEND, STEP_CORNERS, STEP_LAMPS, STEP_GLOW, STEP_LAST, STEPS } card_step;
#define STAMPS          512         // on their way: many pictures, the card has made the oldest one for long
#define FIRST_ONES      8           // pictures: the card makes its programs ready
#define ONE_IN          16          // pictures: to ask the time makes the processor wait a little
static struct { bool on; GLuint names[STAMPS]; unsigned char steps[STAMPS]; unsigned int count, pictures, all_pictures; Uint64 before; double all[STEPS]; } stamps;

static void             read_stamp(unsigned int at)
{
    Uint64              when = 0;

    gl.GetQueryObjectui64v(stamps.names[at], GL_QUERY_RESULT, &when);
    if (stamps.steps[at] != STEP_START)
        stamps.all[stamps.steps[at]] += (double)(when - stamps.before) / 1000000;
    stamps.before = when;
}

static void             step_done(card_step step)
{
    const unsigned int  at = stamps.count % STAMPS;

    if (step == STEP_START)
        stamps.on = stamps.all_pictures >= FIRST_ONES && (stamps.all_pictures % ONE_IN == 0 || pc_device_script());
    stamps.all_pictures += step == STEP_LAST;
    if (!stamps.on)
        return;
    if (stamps.names[0] == 0)
        gl.GenQueries(STAMPS, stamps.names);
    if (stamps.count++ >= STAMPS)
        read_stamp(at);
    stamps.steps[at] = (unsigned char)step;
    stamps.pictures += step == STEP_LAST;
    gl.QueryCounter(stamps.names[at], GL_TIMESTAMP);
}

/* In ms, for a picture that it has made. Empty: none */
const char              *pc_card_times(void)
{
    static const char * const names[STEPS] = {"", "opaque", "mixed", "sun", "join", "mend", "corners", "lamps", "glow", "last"};
    static char         text[256];
    int                 length = 0;

    text[0] = 0;
    if (stamps.pictures == 0 || !take())
        return text;
    for (unsigned int i = stamps.count > STAMPS ? stamps.count - STAMPS : 0; i < stamps.count; ++i)
        read_stamp(i % STAMPS);
    stamps.count = 0;
    for (int i = STEP_START + 1; i < STEPS; ++i)
        length += snprintf(text + length, sizeof(text) - (size_t)length, "%s%s %.2f", length > 0 ? ", " : "", names[i], stamps.all[i] / stamps.pictures);
    return text;
}

/*
** The pictures drawn in
*/
#define FRAMES          (PC_FIRST_BETWEEN + PC_MOST_BETWEEN)
#define LEVELS          6           // of the light, each half of the one before
#define LAYER_TARGETS   2           // color, number
typedef struct { GLuint name, textures[TARGETS], layer, layer_textures[LAYER_TARGETS]; bool layered, has_layer; GLuint sun_sees[PC_VIEWS], sun_frames[PC_VIEWS], lamps_see[PC_VIEWS], lamps_frames[PC_VIEWS]; bool lit; int width, height, samples, asked; bool eyes; unsigned int serial; pc_card_lights lights, parts[PC_VIEWS]; int part_count, scene; float pose[4][3]; } frame;       // serial: of what is drawn in it. parts: what lights each view, lights: the first one
static frame            frames[FRAMES];
static struct { GLuint name; int width, height, samples; } sorter;     // which quad is the last one drawn at a sample. For all the frames: drawn one after the other
typedef struct { GLuint name, textures[TARGETS]; int width, height; } canvas;
static unsigned int     picture_number = 0, shown_steady = 0;   // the pictures made, the last one that goes on from the one before
static canvas           joined, mended, wetted, dark[2], lit[2], airs[2], lights[LEVELS], back[LEVELS], result, steadied[2];
static const canvas     *shown = &result;       // the last picture
static const GLenum     attached[TARGETS] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3, GL_COLOR_ATTACHMENT4};

static bool             frame_room(frame *f, int width, int height, int samples)
{
    static const GLenum formats[TARGETS] = {GL_RGBA8, GL_RG8, GL_RGBA8, GL_R32F, GL_RGBA8};

    if (f->width == width && f->height == height && f->asked == samples)
        return true;
    if (f->name == 0)
    {
        gl.GenFramebuffers(1, &f->name);
        for (int i = 0; i < TARGETS; ++i)
            f->textures[i] = texture(COLOR + i, GL_TEXTURE_2D_MULTISAMPLE);
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, f->name);
    f->samples = samples < most_samples ? samples : most_samples;
    for (int i = 0; i < TARGETS; ++i)
    {
        gl.ActiveTexture(GL_TEXTURE0 + COLOR + (GLenum)i);
        gl.BindTexture(GL_TEXTURE_2D_MULTISAMPLE, f->textures[i]);
        gl.TexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, f->samples, formats[i], width, height, GL_TRUE);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, attached[i], GL_TEXTURE_2D_MULTISAMPLE, f->textures[i], 0);
    }
    if (sorter.name == 0)
        gl.GenRenderbuffers(1, &sorter.name);
    gl.BindRenderbuffer(GL_RENDERBUFFER, sorter.name);
    if (sorter.width != width || sorter.height != height || sorter.samples != f->samples)
        gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, f->samples, GL_DEPTH_COMPONENT24, width, height);
    sorter.width = width;
    sorter.height = height;
    sorter.samples = f->samples;
    gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sorter.name);
    gl.DrawBuffers(TARGETS, attached);
    f->layered = false;
    f->width = width;
    f->height = height;
    f->asked = samples;
    return gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

/* The transparency layer of a frame: made when a game has one, as fine as the frame */
static bool             layer_room(frame *f)
{
    static const GLenum formats[LAYER_TARGETS] = {GL_RGBA8, GL_RG8};

    if (f->layer == 0)
    {
        gl.GenFramebuffers(1, &f->layer);
        for (int i = 0; i < LAYER_TARGETS; ++i)
            f->layer_textures[i] = texture(LAYER_COLOR + i, GL_TEXTURE_2D_MULTISAMPLE);
        f->layered = false;
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, f->layer);
    if (f->layered)
        return true;
    for (int i = 0; i < LAYER_TARGETS; ++i)
    {
        gl.ActiveTexture(GL_TEXTURE0 + LAYER_COLOR + (GLenum)i);
        gl.BindTexture(GL_TEXTURE_2D_MULTISAMPLE, f->layer_textures[i]);
        gl.TexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, f->samples, formats[i], f->width, f->height, GL_TRUE);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, attached[i], GL_TEXTURE_2D_MULTISAMPLE, f->layer_textures[i], 0);
    }
    gl.DrawBuffers(LAYER_TARGETS, attached);
    f->layered = gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    return f->layered;
}

static bool             canvas_room(canvas *c, int width, int height, int count, const GLenum formats[])
{
    if (c->width == width && c->height == height)
        return true;
    if (c->name == 0)
    {
        gl.GenFramebuffers(1, &c->name);
        for (int i = 0; i < count; ++i)
            c->textures[i] = texture(ONE, GL_TEXTURE_2D);
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, c->name);
    gl.ActiveTexture(GL_TEXTURE0 + ONE);
    for (int i = 0; i < count; ++i)
    {
        gl.BindTexture(GL_TEXTURE_2D, c->textures[i]);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, formats[i] == GL_R32F ? GL_NEAREST : GL_LINEAR);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, formats[i] == GL_R32F ? GL_NEAREST : GL_LINEAR);
        gl.TexImage2D(GL_TEXTURE_2D, 0, (GLint)formats[i], width, height, 0, GL_RGBA, GL_FLOAT, NULL);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, attached[i], GL_TEXTURE_2D, c->textures[i], 0);
    }
    gl.DrawBuffers(count, attached);
    c->width = width;
    c->height = height;
    return gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

/* The samples of the setting: 1, 4, 8 (as the card has them), or 4 in 4 times more dots */
#define MORE_DOTS       16

/* 0: the dots of the Saturn, 1: their outlines rounded, 2: finer() */
static int              screens_smoothed(void) { return !pc_set.smooth_textures ? 0 : pc_set.fine_2d ? 2 : 1; }

#define LIGHT_SAMPLES   2

static void             samples_of(int samples, int *inside, int *each)
{
    static const int    counts[] = {1, 4, 8, MORE_DOTS};

    *inside = !pc_set.light_antialiasing && counts[samples - 1] == MORE_DOTS ? 2 : 1;
    *each = pc_set.light_antialiasing ? LIGHT_SAMPLES : counts[samples - 1] / (*inside * *inside);
}

static void             fail(void)
{
    snprintf(refused, sizeof(refused), "error %X", gl.GetError());
    pc_config_note("OpenGL: the card fails, the processor draws", refused);
    lost = true;
}

/*
** The frame of the VDP1
*/
#define SUN_SIDE        2048
#define SHARP_REACH     0.4f        // of a dot of the Saturn

/* What is new in pc_atlas.c */
static void             send_atlas(void)
{
    const pc_atlas_part *parts;
    const int           count = pc_atlas_parts(&parts);

    if (count == 0)
        return;
    gl.ActiveTexture(GL_TEXTURE0 + ATLAS);
    gl.PixelStorei(GL_UNPACK_ROW_LENGTH, PC_ATLAS_SIDE);
    for (int i = 0; i < count; ++i)
        gl.TexSubImage2D(GL_TEXTURE_2D, 0, parts[i].x, parts[i].y, parts[i].width, parts[i].height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, parts[i].pixels);
    gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

/* The corners of the quads from the first one, then from the last one: its 2 triangles too */
#define QUAD_CORNERS    6
static int              ordered = 0;            // quads

static void             make_order(int quads)
{
    static const GLuint corners_of[QUAD_CORNERS] = {0, 1, 3, 0, 3, 2}, backward[QUAD_CORNERS] = {0, 3, 2, 0, 1, 3};
    GLuint              *all;
    size_t              size;

    if (quads <= ordered)
        return;
    ordered = quads * 2;
    size = (size_t)ordered * QUAD_CORNERS * sizeof(*all);
    all = SDL_malloc(2 * size);
    if (all == NULL)
        exit(1);
    for (int i = 0; i < ordered; ++i)
        for (int k = 0; k < QUAD_CORNERS; ++k)
        {
            all[i * QUAD_CORNERS + k] = (GLuint)i * 4 + corners_of[k];
            all[(2 * ordered - 1 - i) * QUAD_CORNERS + k] = (GLuint)i * 4 + backward[k];
        }
    gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(2 * size), all, GL_STATIC_DRAW);
    SDL_free(all);
}

static void             draw_quads(const pc_card_batch *b, bool from_last)
{
    const size_t        first = (size_t)(from_last ? 2 * ordered - b->first - b->quads : b->first);

    gl.DrawElements(GL_TRIANGLES, b->quads * QUAD_CORNERS, GL_UNSIGNED_INT, (const void *)(first * QUAD_CORNERS * sizeof(GLuint)));
}

/* What the sun sees of the frame, for its shadows: its polygons that aren't transparent, by how near they are to it */
static void             see_from_sun(frame *f, const pc_card_list *list, int part)
{
    static const GLenum none[1] = {GL_NONE};
    static const float  farthest = 1;
    const pc_card_lights * const l = &list->lights[part];
    const float         view[4] = {l->middle[0] / l->focal, l->middle[1] / l->focal, (float)pc_mode.width / l->focal, (float)pc_mode.height / l->focal};

    if (f->sun_sees[part] == 0)
    {
        f->sun_sees[part] = texture(SUN_SEES, GL_TEXTURE_2D);
        gl.TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SUN_SIDE, SUN_SIDE, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
        gl.GenFramebuffers(1, &f->sun_frames[part]);
        gl.BindFramebuffer(GL_FRAMEBUFFER, f->sun_frames[part]);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, f->sun_sees[part], 0);
        gl.DrawBuffers(1, none);
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, f->sun_frames[part]);
    gl.Viewport(0, 0, SUN_SIDE, SUN_SIDE);
    gl.ClearBufferfv(GL_DEPTH, 0, &farthest);
    gl.Enable(GL_DEPTH_TEST);
    gl.UseProgram(sun_drawing.name);
    gl.Uniform2f(sun_drawing.size, (float)pc_mode.width, (float)pc_mode.height);
    gl.Uniform4fv(sun_drawing.view, 1, view);
    gl.Uniform4fv(sun_drawing.inner, 1, (const float [4]){(float)l->in[0], (float)l->in[1], (float)l->in[2], (float)l->in[3]});
    gl.Uniform4fv(sun_drawing.sun_map, 3, l->sun_map[0]);
    for (int i = 0; i < list->batch_count; ++i)
        if (list->batches[i].kind == PC_CARD_REPLACE && !list->batches[i].layer && !list->batches[i].before)
            draw_quads(&list->batches[i], false);
    gl.Disable(GL_DEPTH_TEST);
}

#define LAMP_WAYS       6
#define LAMP_SIDE       384

static void             see_from_lamps(frame *f, const pc_card_list *list, int part)
{
    static const GLenum none[1] = {GL_NONE};
    static const float  farthest = 1;
    const pc_card_lights * const l = &list->lights[part];
    const float         view[4] = {l->middle[0] / l->focal, l->middle[1] / l->focal, (float)pc_mode.width / l->focal, (float)pc_mode.height / l->focal};

    if (l->bulb_count == 0)
        return;
    if (f->lamps_see[part] == 0)
    {
        f->lamps_see[part] = texture(LAMPS_SEE, GL_TEXTURE_2D);
        gl.TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, LAMP_SIDE * LAMP_WAYS, LAMP_SIDE * PC_BULBS, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
        gl.GenFramebuffers(1, &f->lamps_frames[part]);
        gl.BindFramebuffer(GL_FRAMEBUFFER, f->lamps_frames[part]);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, f->lamps_see[part], 0);
        gl.DrawBuffers(1, none);
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, f->lamps_frames[part]);
    gl.ClearBufferfv(GL_DEPTH, 0, &farthest);
    gl.Enable(GL_DEPTH_TEST);
    gl.UseProgram(lamp_drawing.name);
    gl.Uniform2f(lamp_drawing.size, (float)pc_mode.width, (float)pc_mode.height);
    gl.Uniform4fv(lamp_drawing.view, 1, view);
    gl.Uniform4fv(lamp_drawing.inner, 1, (const float [4]){(float)l->in[0], (float)l->in[1], (float)l->in[2], (float)l->in[3]});
    for (int i = 0; i < l->bulb_count; ++i)
        for (int way = 0; way < LAMP_WAYS; ++way)
        {
            gl.Viewport(way * LAMP_SIDE, i * LAMP_SIDE, LAMP_SIDE, LAMP_SIDE);
            gl.Uniform4fv(lamp_drawing.lamp, 1, (const float [4]){l->bulbs[i].place[0], l->bulbs[i].place[1], l->bulbs[i].place[2], l->bulbs[i].reach});
            gl.Uniform4fv(lamp_drawing.face, 1, (const float [4]){(float)(way / 2), way % 2 == 0 ? 1.0f : -1.0f, l->bulbs[i].inside, 0});
            for (int k = 0; k < list->batch_count; ++k)
                if (list->batches[k].kind == PC_CARD_REPLACE && !list->batches[k].layer && !list->batches[k].before)
                    draw_quads(&list->batches[k], false);
        }
    gl.Disable(GL_DEPTH_TEST);
}

/* What each kind changes, and how: the mix is half and half where there is RGB (its alpha: 0.5), or nothing of what was there */
static void             prepare(pc_card_kind kind, int seen)
{
    const bool          replaces = kind == PC_CARD_REPLACE, half = kind == PC_CARD_HALF, shadow = kind == PC_CARD_SHADOW;
    const bool          writes[TARGETS] = {replaces || half || shadow, replaces || half || kind == PC_CARD_MARK, replaces || kind == PC_CARD_VEIL,
                                           replaces || kind == PC_CARD_DEPTH, replaces || half || (kind == PC_CARD_VEIL && !pc_no_light)};

    for (GLuint i = 0; i < TARGETS; ++i)
    {
        const int       only = seen != 0 && (i == 0 || i == TARGETS - 1) ? seen : 7;    // (the color, and what tells who drew it)

        gl.ColorMaski(i, writes[i] && (only & 1), writes[i] && (only & 2), writes[i] && (only & 4), writes[i] && !(shadow && i == 0));
    }
    if (half || shadow)
        gl.Enablei(GL_BLEND, 0);
    else
        gl.Disablei(GL_BLEND, 0);
    /* (2 veils at the same place, 2 puffs of smoke: the one that covers most) */
    gl.BlendEquation(kind == PC_CARD_VEIL ? GL_MAX : GL_FUNC_ADD);
    if (kind == PC_CARD_VEIL)
        gl.Enablei(GL_BLEND, VEIL - COLOR), gl.Enablei(GL_BLEND, LIGHT - COLOR);
    else
        gl.Disablei(GL_BLEND, VEIL - COLOR), gl.Disablei(GL_BLEND, LIGHT - COLOR);
    if (half)
        gl.BlendFuncSeparate(GL_ONE_MINUS_DST_ALPHA, GL_DST_ALPHA, GL_ONE, GL_ZERO);
    if (shadow)         // (where there is no RGB, there is no color)
        gl.BlendFuncSeparate(GL_ZERO, GL_DST_ALPHA, GL_ZERO, GL_ONE);
    if (kind == PC_CARD_MARK)
        gl.Enable(GL_COLOR_LOGIC_OP);
    else
        gl.Disable(GL_COLOR_LOGIC_OP);
    gl.Uniform1i(drawing.kind, (GLint)kind);
}

/* The VDP1 has no depths: the last polygon drawn hides the others, and most of the work goes under it. The same picture is made without:
   the opaque ones from the last to the first, each sample keeping the first that comes, then what is mixed in its own order, where nothing
   opaque has come after it. The eyes of the glasses share the colors of a dot: as the VDP1 then */
static bool             can_sort(const pc_card_list *list)
{
    for (int i = 0; i < list->batch_count; ++i)
        if (list->batches[i].seen != 0 || (i > 0 && list->batches[i].first < list->batches[i - 1].first))
            return false;
    return !pc_no_light;
}

static bool             is_plain(const pc_card_command *c)
{
    const unsigned int  flags = c->texture[2] >> 16;

    if (!(flags & PC_CARD_TEXTURED))
        return (flags & ~(unsigned int)(PLAIN_FLAGS | PC_CARD_ROUNDED)) == 0;
    return (flags & PC_CARD_DECODED) && (flags & ~(unsigned int)PLAIN_FLAGS) == 0;
}

/* The corners of the opaque quads, from the last one: the ones of plain_fragment, then the others. Their depths tell which one is seen, in any
   order */
static GLuint           *sorted_corners = NULL;

static void             sort_opaque(const pc_card_list *list, int of[2])       // of: how many corners of each, the plain ones are of[1]
{
    static const GLuint backward[QUAD_CORNERS] = {0, 3, 2, 0, 1, 3};
    static size_t       room = 0;
    const size_t        needed = (size_t)list->vertex_count / 4 * QUAD_CORNERS;
    GLuint              *to;

    if (needed > room)
    {
        room = needed * 2;
        sorted_corners = SDL_realloc(sorted_corners, room * sizeof(*sorted_corners));
        if (sorted_corners == NULL)
            exit(1);
    }
    to = sorted_corners;
    for (int plain = 1; plain >= 0; --plain)
    {
        const GLuint * const from = to;

        for (int i = list->batch_count - 1; i >= 0; --i)
        {
            const pc_card_batch * const b = &list->batches[i];

            for (int q = b->first + b->quads - 1; b->kind == PC_CARD_REPLACE && !b->layer && q >= b->first; --q)
                for (int k = 0; k < QUAD_CORNERS && is_plain(&list->commands[(int)(list->vertices[q * 4].command + 0.5f)]) == plain; ++k)
                    *to++ = (GLuint)q * 4 + backward[k];
        }
        of[plain] = (int)(to - from);
    }
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, sorted_order);
    gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)(of[0] + of[1]) * sizeof(*sorted_corners)), sorted_corners, GL_STREAM_DRAW);
}

static void             draw_opaque(const pc_card_list *list)
{
    static const float  nothing_yet = 0;
    int                 of[2];

    gl.DepthMask(GL_TRUE);
    gl.ClearBufferfv(GL_DEPTH, 0, &nothing_yet);
    gl.Enable(GL_DEPTH_TEST);
    gl.DepthFunc(GL_GREATER);
    prepare(PC_CARD_REPLACE, 0);
    gl.ColorMaski(VEIL - COLOR, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);        // (nothing yet, and an opaque one leaves nothing there)
    gl.ColorMaski(LIGHT - COLOR, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    sort_opaque(list, of);
    gl.UseProgram(drawing_plain.name);
    gl.DrawElements(GL_TRIANGLES, of[1], GL_UNSIGNED_INT, NULL);
    gl.UseProgram(drawing.name);
    gl.DrawElements(GL_TRIANGLES, of[0], GL_UNSIGNED_INT, (const void *)((size_t)of[1] * sizeof(GLuint)));
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, order);
    gl.DepthMask(GL_FALSE);
}

/* What the card has already isn't sent again: the frames between two are made of the same textures */
#define VRAM_LINE       (VRAM_WIDTH * VRAM_TEXEL)

static void             send_vram(void)
{
    static unsigned char had[VRAM_LINE * VRAM_HEIGHT];
    static bool         sent = false;
    int                 first = 0, last = VRAM_HEIGHT - 1;

    while (sent && first <= last && memcmp(had + first * VRAM_LINE, PC_VDP1_VRAM + first * VRAM_LINE, VRAM_LINE) == 0)
        ++first;
    while (sent && last > first && memcmp(had + last * VRAM_LINE, PC_VDP1_VRAM + last * VRAM_LINE, VRAM_LINE) == 0)
        --last;
    sent = true;
    if (first > last)
        return;
    memcpy(had + first * VRAM_LINE, PC_VDP1_VRAM + first * VRAM_LINE, (size_t)(last + 1 - first) * VRAM_LINE);
    gl.ActiveTexture(GL_TEXTURE0 + VRAM);
    gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, first, VRAM_WIDTH, last + 1 - first, GL_RG_INTEGER, GL_UNSIGNED_BYTE, had + first * VRAM_LINE);
}

/* A card with little memory, or that takes fewer samples than it says: fewer of them, rather than the processor */
static bool             room_for(frame *f, int dots, int *inside, int *each)
{
    static int          most_inside = 2, most_each = 8;

    for (;;)
    {
        *inside = *inside < most_inside ? *inside : most_inside;
        *each = *each < most_each ? *each : most_each;
        while (gl.GetError() != GL_NO_ERROR)
            ;
        if (frame_room(f, pc_mode.width * dots * *inside, pc_mode.height * dots * *inside, *each) && gl.GetError() == GL_NO_ERROR)
            return true;
        f->width = 0;
        if (most_inside > 1)
            most_inside = 1;
        else if (*each > 1)
            most_each = *each / 2;
        else
            return false;
        pc_config_note("OpenGL", "no room on the card for so many samples: fewer of them");
    }
}

#define SHAKES          16              // places of the samples, then the same ones again

/* A number between 0 and 1, far from those before it (Halton) */
static float            part_of(unsigned int n, unsigned int base)
{
    float               out = 0, step = 1;

    for (; n > 0; n /= base)
    {
        step /= (float)base;
        out += step * (float)(n % base);
    }
    return out;
}

void                    pc_card_pose(int number, int scene, const float pose[4][3])
{
    frames[number].scene = scene;
    memcpy(frames[number].pose, pose, sizeof(frames[number].pose));
}

void                    pc_card_draw(int number, const pc_card_list *list)
{
    static const float  zero[4] = {0, 0, 0, 0};
    static unsigned int serial = 0;
    frame * const       f = &frames[number];
    int                 samples, inside, each, rows;
    const bool          sorted = can_sort(list);
    bool                adds;
    const int           dots = pc_vdp2_scale(&samples);

    if (!take())
        return;
    samples_of(samples, &inside, &each);
    if (!room_for(f, dots, &inside, &each))
    {
        fail();
        return;
    }
    f->serial = ++serial;
    step_done(STEP_START);
    f->has_layer = false;
    f->lights = *list->lights;
    f->part_count = list->light_count;
    memcpy(f->parts, list->lights, (size_t)list->light_count * sizeof(*list->lights));
    gl.BindFramebuffer(GL_FRAMEBUFFER, f->name);
    gl.Viewport(0, 0, f->width, f->height);
    for (GLuint i = 0; i < TARGETS; ++i)
    {
        gl.ColorMaski(i, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl.ClearBufferfv(GL_COLOR, (GLint)i, zero);
    }
    if (list->command_count == 0)
        return;
    send_vram();
    send_atlas();
    gl.ActiveTexture(GL_TEXTURE0 + COMMANDS);
    {
        static pc_card_command  whole[COMMANDS_WIDTH * COMMANDS_HEIGHT / 4];    // (whole lines of the texture)
        const int               most = (int)SDL_arraysize(whole), count = list->command_count < most ? list->command_count : most;

        for (int i = 0; i < count; ++i)
            whole[i] = list->commands[i];
        rows = (count * 4 + COMMANDS_WIDTH - 1) / COMMANDS_WIDTH;
        gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, COMMANDS_WIDTH, rows, GL_RGBA_INTEGER, GL_INT, whole);
    }
    gl.BindVertexArray(shape);
    gl.BindBuffer(GL_ARRAY_BUFFER, corners);
    gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)list->vertex_count * sizeof(*list->vertices)), list->vertices, GL_STREAM_DRAW);
    make_order(list->vertex_count / 4);
    for (const program *p = &drawing_plain; p != NULL; p = p == &drawing ? NULL : &drawing)     // (the last one is the one in use)
    {
        gl.UseProgram(p->name);
        gl.Uniform2f(p->size, (float)pc_mode.width, (float)pc_mode.height);
        gl.Uniform1f(p->quads, (float)(list->vertex_count / 4 + 1));
        gl.Uniform1i(p->fine, pc_set.smooth_colors);
        gl.Uniform1i(p->smooth_screens, screens_smoothed());
        gl.Uniform1i(p->details, pc_set.detailed_textures);
        gl.Uniform1i(p->adding, 0);
        if (pc_set.light_antialiasing)
            gl.Uniform2f(p->shake, (part_of(serial % SHAKES + 1, 2) - 0.5f) / (float)dots, (part_of(serial % SHAKES + 1, 3) - 0.5f) / (float)dots);
        else
            gl.Uniform2f(p->shake, 0, 0);
        gl.Uniform1i(p->of_bytes, list->bytes);
        gl.Uniform4fv(p->water, 1, f->lights.water);
        gl.Uniform4fv(p->view, 1, (const float [4]){f->lights.middle[0] / f->lights.focal, f->lights.middle[1] / f->lights.focal, (float)pc_mode.width / f->lights.focal, (float)pc_mode.height / f->lights.focal});
        gl.Uniform1i(p->samples, f->samples);
        gl.Uniform1i(p->eyes, pc_no_light);
        gl.Uniform1f(p->scale, (float)(dots * inside));
    }
    f->eyes = pc_no_light;
    gl.LogicOp(GL_OR);
    for (GLenum i = 0; i < 4; ++i)
        gl.Enable(GL_CLIP_DISTANCE0 + i);
    if (sorted)
        draw_opaque(list);
    step_done(STEP_OPAQUE);
    f->lit = !sorted;
    adds = pc_set.smooth_mesh && !pc_no_light && pc_vdp2_layer_adds();
    for (int i = 0; i < 2 * list->batch_count; ++i)         // the screen, then the layer
    {
        const pc_card_batch * const b = &list->batches[i % list->batch_count];

        if (b->layer != (i >= list->batch_count) || (sorted && !b->layer && b->kind == PC_CARD_REPLACE))
            continue;
        if (b->layer && !f->has_layer)
        {
            if (!layer_room(f))
                break;
            f->has_layer = true;
            gl.Disable(GL_DEPTH_TEST);
            for (GLuint k = 0; k < LAYER_TARGETS; ++k)
            {
                gl.ColorMaski(k, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
                gl.ClearBufferfv(GL_COLOR, (GLint)k, zero);
            }
        }
        prepare(b->kind, b->seen);
        if (b->layer && adds)
        {
            gl.Uniform1i(drawing.adding, 1);
            if (b->kind == PC_CARD_REPLACE)
            {
                gl.Enablei(GL_BLEND, 0);
                gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            }
        }
        f->lit = f->lit || !b->layer;
        draw_quads(b, false);
        if (b->kind != PC_CARD_HALF || b->layer)
            continue;
        prepare(PC_CARD_DEPTH, 0);         // (a color is mixed, a depth is not: apart)
        draw_quads(b, false);
    }
    for (GLenum i = 0; i < 4; ++i)
        gl.Disable(GL_CLIP_DISTANCE0 + i);
    gl.Disable(GL_DEPTH_TEST);
    gl.DepthMask(GL_TRUE);
    gl.DepthFunc(GL_LESS);
    gl.Disable(GL_COLOR_LOGIC_OP);
    gl.Disablei(GL_BLEND, 0);
    gl.Disablei(GL_BLEND, VEIL - COLOR);
    gl.Disablei(GL_BLEND, LIGHT - COLOR);
    gl.BlendEquation(GL_FUNC_ADD);
    for (GLuint i = 0; i < TARGETS; ++i)
        gl.ColorMaski(i, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    step_done(STEP_MIXED);
    for (int i = 0; can_light && pc_set.lights && pc_set.precise_3d && !pc_set.wireframe && i < list->light_count; ++i)
    {
        if (list->lights[i].day > 0)
            see_from_sun(f, list, i);
        see_from_lamps(f, list, i);
    }
    step_done(STEP_SUN);
    gl.Flush();             // (it draws from now, while the processor goes on)
}

/*
** The picture
*/
static void             bind(int unit, GLenum kind, GLuint t)
{
    gl.ActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    gl.BindTexture(kind, t);
}

/* A program for each dot of a canvas, from textures. size: of the first one */
static void             paint(const canvas *to, const program *p, GLuint one, GLuint two, int width, int height)
{
    gl.BindFramebuffer(GL_FRAMEBUFFER, to->name);
    gl.Viewport(0, 0, to->width, to->height);
    gl.UseProgram(p->name);
    gl.Uniform2f(p->size, (float)width, (float)height);
    bind(ONE, GL_TEXTURE_2D, one);
    bind(TWO, GL_TEXTURE_2D, two);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
}

/* What the card has already isn't sent again: most of it is the same from a picture to the next */
static bool             same(void *had, const void *now, size_t size)
{
    if (memcmp(had, now, size) == 0)
        return true;
    memcpy(had, now, size);
    return false;
}

/* true: something is new */
static bool             send_screens(const pc_card_screens *s)
{
    static pc_card_screens *all = NULL;
    static int          width = 0, height = 0;
    const size_t        dots = (size_t)(pc_mode.width * pc_mode.height);
    const bool          whole = width != pc_mode.width || height != pc_mode.height;
    bool                new = whole;

    if (s->same && !whole)
        return false;
    if (all == NULL && (all = SDL_calloc(1, sizeof(*all))) == NULL)
        exit(1);
#define had             (*all)
    bind(NUMBERS, GL_TEXTURE_2D, numbers);
    if (!same(had.numbers, s->numbers, sizeof(had.numbers)) || whole)
    {
        gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, NUMBERS_SIDE, NUMBERS_SIDE, GL_RED_INTEGER, GL_UNSIGNED_INT, s->numbers);
        new = true;
    }
    bind(EMPTY, GL_TEXTURE_2D, empty);
    if (whole)
    {
        width = pc_mode.width;
        height = pc_mode.height;
        gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, NULL);
        bind(SHIFTS, GL_TEXTURE_2D, shifts);
        gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        bind(CHANGE, GL_TEXTURE_2D_ARRAY, change);
        gl.TexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA16_SNORM, width, height, PC_CLASSES + 1, 0, GL_RGBA, GL_SHORT, NULL);
        bind(PLACES, GL_TEXTURE_2D, places);
        gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, width, height, 0, GL_RGBA, GL_FLOAT, NULL);
        bind(SEEN, GL_TEXTURE_2D, seen);
        gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16_SNORM, width, height, 0, GL_RGBA, GL_SHORT, NULL);
        bind(EMPTY, GL_TEXTURE_2D, empty);
    }
    if (had.text.on != s->text.on || (s->text.on && !same(&had.text, &s->text, sizeof(had.text))))
    {
        had.text.on = s->text.on;
        if (s->text.on)
        {
            bind(LETTERS, GL_TEXTURE_2D, letters);
            gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, LETTERS_HEIGHT, PC_TEXT_COLUMNS, PC_TEXT_LAYERS * PC_TEXT_LINES, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, s->text.cells);
            gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, SHADES_AT, PC_TEXT_SHADE_ROWS, PC_TEXT_SHADES, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, s->text.shades);
            bind(EMPTY, GL_TEXTURE_2D, empty);
        }
        new = true;
    }
    if (had.ground != s->ground || !same(had.maps, s->maps, sizeof(had.maps)))
        new = true;
    had.ground = s->ground;
    if (s->ground)
    {
        static unsigned char had_memory[VRAM_WIDTH * VRAM_TEXEL * VRAM_HEIGHT];

        if (!same(had_memory, PC_VDP2_VRAM, sizeof(had_memory)) || whole)
        {
            bind(MEMORY, GL_TEXTURE_2D, memory);
            gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, VRAM_WIDTH, VRAM_HEIGHT, GL_RG_INTEGER, GL_UNSIGNED_BYTE, had_memory);
            new = true;
        }
        if (!same(had.colors, s->colors, sizeof(had.colors)) || whole)
        {
            bind(PALETTE, GL_TEXTURE_2D, palette);
            gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, PALETTE_WIDTH, 1, GL_RED_INTEGER, GL_UNSIGNED_INT, s->colors);
            new = true;
        }
        if (!same(had.places, s->places, dots * sizeof(had.places[0])) || whole)
        {
            bind(PLACES, GL_TEXTURE_2D, places);
            gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_FLOAT, s->places);
            new = true;
        }
        if (!same(had.seen, s->seen, dots * sizeof(had.seen[0])) || whole)
        {
            bind(SEEN, GL_TEXTURE_2D, seen);
            gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_SHORT, s->seen);
            new = true;
        }
        bind(EMPTY, GL_TEXTURE_2D, empty);
    }
    if (!same(had.empty, s->empty, dots * sizeof(had.empty[0])) || whole)
    {
        gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, s->empty);
        new = true;
    }
    if (s->shifted && (!same(had.shifts, s->shifts, dots * sizeof(had.shifts[0])) || whole))
    {
        bind(SHIFTS, GL_TEXTURE_2D, shifts);
        gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, s->shifts);
        new = true;
    }
    if (had.shifted != s->shifted || had.turned != s->turned)
        new = true;
    had.shifted = s->shifted;
    had.turned = s->turned;
    if (had.even != s->even || !same(had.classes, s->classes, sizeof(had.classes)))
        new = true;
    had.even = s->even;
    if (s->even)
        return new;
    bind(CHANGE, GL_TEXTURE_2D_ARRAY, change);
    for (int c = 0; c <= PC_CLASSES; ++c)
        if ((c == PC_CLASSES || s->used[c]) && (!same(had.change[c], s->change[c], dots * sizeof(had.change[c][0])) || whole))
        {
            gl.TexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, c, width, height, 1, GL_RGBA, GL_SHORT, s->change[c]);
            new = true;
        }
    return new;
}
#undef had

/* The picture comes back to the memory. Asked for and taken at once, the processor waits for all the work of the card. When that is long,
   it is taken at the next VBLANK instead: the card draws while the game goes on */
#define LONG_WORK       8.0             // ms
#define SHORT_WORK      4.0
static GLuint           on_the_way = 0;
static size_t           coming = 0;             // bytes, 0: none

static void             take_picture(unsigned int *picture)
{
    if (coming == 0)
        return;
    gl.BindBuffer(GL_PIXEL_PACK_BUFFER, on_the_way);
    gl.GetBufferSubData(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)coming, picture);
    gl.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    coming = 0;
}

static bool             can_wait(void)
{
    static bool         waits = false;
    static double       usual = 0;

    usual += (pc_drawing_time - usual) * 0.05;
    waits = usual > LONG_WORK || (waits && usual > SHORT_WORK);
    return waits && !pc_menu_open && !pc_device_script();
}

/* The window draws with the card too: the picture stays there, nobody waits for it */
static bool             with_window = false, on_card = false;   // on_card: the last picture hasn't come back to the memory
static int              picture_width = 0, picture_height = 0;

void                    pc_card_open_window(void (*open)(void))
{
    if (!pc_card_there() || !take())
        return;
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
    open();
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
}

/* The text of the last picture, put as it is shown */
typedef struct { bool on; float place[4], lines; } written;
static written          text;
static canvas           with_text;

/* The last picture with its text, in a picture of width x height. between: the dots of the picture don't show, if it is bigger */
static void             write_on(GLuint to, int width, int height, bool between)
{
    const canvas        c = {.name = to, .width = width, .height = height};
    const bool          same_size = width == picture_width && height == picture_height;
    const GLint         how = between && !same_size ? GL_LINEAR : GL_NEAREST;

    gl.UseProgram(writing.name);
    gl.BindVertexArray(nothing);
    gl.Uniform1i(writing.kind, how == GL_LINEAR);
    gl.Uniform1i(writing.text_on, text.on);
    gl.Uniform1f(writing.lines, text.lines);
    gl.Uniform4fv(writing.text_place, 1, text.place);
    bind(LETTERS, GL_TEXTURE_2D, letters);
    paint(&c, &writing, shown->textures[0], joined.textures[4], width, height);
}

/* The same, to go to the memory */
static const canvas     *for_memory(void)
{
    static const GLenum format[] = {GL_RGBA8};

    if (!text.on || !canvas_room(&with_text, picture_width, picture_height, 1, format))
        return shown;
    write_on(with_text.name, picture_width, picture_height, false);
    return &with_text;
}

/* texture: one of the window's. false: the card hasn't got it, the pictures go through the memory */
bool                    pc_card_can_show(GLuint in)
{
    with_window = in != 0 && context != NULL && take() && gl.IsTexture(in);
    return with_window;
}

void                    pc_card_finish(void)
{
    if (with_window)
        gl.Finish();
}

/* The last picture, in a texture of the window, of width x height. false: it is in the memory */
bool                    pc_card_show(GLuint in, int width, int height)
{
    static GLuint       to = 0;

    if (!on_card || !take())
        return false;
    if (to == 0)
        gl.GenFramebuffers(1, &to);
    gl.BindFramebuffer(GL_FRAMEBUFFER, to);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, in, 0);
    write_on(to, width, height, pc_set.screen != PC_SHARP);
    gl.Flush();
    return true;
}

static void             read_picture(unsigned int *picture)
{
    gl.BindFramebuffer(GL_FRAMEBUFFER, for_memory()->name);
    gl.ReadPixels(0, 0, picture_width, picture_height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, picture);
}

/* For a file */
void                    pc_card_bring(unsigned int *picture)
{
    if (on_card && take())
        read_picture(picture);
}

/* The processor is never more than a picture before the card: what is on the screen would be late on the gamepad */
static void             stay_near(void)
{
    static const Uint64 longest = 1000000000;       // ns
    static GLsync       last = NULL;
    const double        started = pc_milliseconds();

    if (last != NULL)
    {
        gl.ClientWaitSync(last, GL_SYNC_FLUSH_COMMANDS_BIT, longest);
        gl.DeleteSync(last);
    }
    last = gl.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    pc_part_done(PC_PART_WAIT, started);
}

/* What the last picture was made of: the same again, it is still there (a game often makes an image for 2 VBLANKs) */
typedef struct { unsigned int serial; int dots, layer_priority; float priority[PC_CLASSES + 1], layer[5]; pc_settings set; } made_of;
static made_of          last_made;
static bool             made = false;

void                    pc_card_forget(void)
{
    made = false;
    on_card = false;
    coming = 0;
}

static void             light_up(const program *p, const pc_card_lights *l, GLuint sun_sees, GLuint lamps_see)
{
    float               places[PC_LAMPS][4], colors[PC_LAMPS][4], bulbs[PC_BULBS][4], ways[PC_BULBS][4];
    const float         view[4] = {l->middle[0] / l->focal, l->middle[1] / l->focal, (float)pc_mode.width / l->focal, (float)pc_mode.height / l->focal};
    const float         sun[4] = {l->sun[0], l->sun[1], l->sun[2], l->day};

    for (int i = 0; i < PC_BULBS; ++i)
    {
        const pc_card_bulb * const b = &l->bulbs[i];

        memcpy(bulbs[i], (const float [4]){b->place[0], b->place[1], b->place[2], i < l->bulb_count ? b->reach : 0}, sizeof(bulbs[i]));
        memcpy(ways[i], (const float [4]){b->inside, b->part, 0, 0}, sizeof(ways[i]));
    }
    for (int i = 0; i < l->count; ++i)
    {
        for (int k = 0; k < 3; ++k)
            places[i][k] = l->lamps[i].place[k], colors[i][k] = l->lamps[i].color[k];
        places[i][3] = l->lamps[i].reach;
        colors[i][3] = 1;
    }
    gl.UseProgram(p->name);
    gl.Uniform1i(p->lamps, l->count);
    if (l->count > 0)
    {
        gl.Uniform4fv(p->lamp_places, l->count, places[0]);
        gl.Uniform4fv(p->lamp_colors, l->count, colors[0]);
    }
    gl.Uniform4fv(p->bulbs, PC_BULBS, bulbs[0]);
    gl.Uniform4fv(p->bulb_ways, PC_BULBS, ways[0]);
    gl.Uniform4fv(p->view, 1, view);
    gl.Uniform4fv(p->sun, 1, sun);
    gl.Uniform4fv(p->sun_map, 3, l->sun_map[0]);
    gl.Uniform4fv(p->haze, 1, l->haze);
    bind(SUN_SEES, GL_TEXTURE_2D, sun_sees);
    bind(LAMPS_SEE, GL_TEXTURE_2D, lamps_see);
}

static bool             is_lit(const frame *f)
{
    for (int i = 0; i < f->part_count; ++i)
        if (f->parts[i].count > 0 || f->parts[i].bulb_count > 0 || f->parts[i].day > 0)
            return true;
    return false;
}

/* The views of a split screen one after the other, each in its place */
static void             light_parts(const program *p, const frame *f, const canvas *to, GLuint depths)
{
    const float         wide = (float)to->width / (float)pc_mode.width, high = (float)to->height / (float)pc_mode.height;

    gl.BindFramebuffer(GL_FRAMEBUFFER, to->name);
    gl.ClearBufferfv(GL_COLOR, 0, (const float [4]){0, 0, 0, 1});
    if (f->part_count > 1)
        gl.Enable(GL_SCISSOR_TEST);
    for (int i = 0; i < f->part_count; ++i)
    {
        const pc_card_lights * const l = &f->parts[i];

        gl.Scissor((int)((float)l->in[0] * wide), (int)((float)l->in[1] * high), (int)ceilf((float)(l->in[2] - l->in[0]) * wide), (int)ceilf((float)(l->in[3] - l->in[1]) * high));
        light_up(p, l, f->sun_sees[i], f->lamps_see[i]);
        paint(to, p, depths, 0, to->width, to->height);
    }
    gl.Disable(GL_SCISSOR_TEST);
}

/* false: it can't any more */
/* From the picture before (see steady_fragment) */
static void             make_steady(const frame *f, int width, int height, bool goes_on)
{
    static const GLenum formats[] = {GL_RGBA8, GL_RGBA16F};
    static int          at = 0, scene = 0;
    static float        pose[4][3];
    const canvas        *old = &steadied[at];
    float               path[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 0}}, way[4][3];

    goes_on = goes_on && old->width == width && old->height == height && shown_steady + 1 == picture_number;
    if (goes_on && scene == f->scene && pc_between_poses(f->pose, pose, way))
        for (int i = 0; i < 4; ++i)
            memcpy(path[i], way[i], sizeof(way[i]));
    else if (scene != f->scene)
        goes_on = false;
    at ^= 1;
    if (!canvas_room(&steadied[at], width, height, 2, formats))
        return;
    gl.UseProgram(steady.name);
    gl.Uniform1i(steady.kind, goes_on);
    gl.Uniform4fv(steady.path, 4, path[0]);
    gl.Uniform4fv(steady.view, 1, (const float [4]){f->lights.middle[0] / f->lights.focal, f->lights.middle[1] / f->lights.focal, (float)pc_mode.width / f->lights.focal, (float)pc_mode.height / f->lights.focal});
    bind(THREE, GL_TEXTURE_2D, mended.textures[1]);
    bind(FOUR, GL_TEXTURE_2D, joined.textures[3]);
    paint(&steadied[at], &steady, result.textures[0], old->textures[1], width, height);
    shown = &steadied[at];
    shown_steady = picture_number;
    scene = f->scene;
    memcpy(pose, f->pose, sizeof(pose));
}

_Bool                   pc_card_picture(int number, const pc_card_screens *s, unsigned int *picture, int dots)
{
    static const GLenum of_joined[] = {GL_RGBA8, GL_R32F, GL_RGBA16F, GL_RGBA8, GL_RGBA8}, of_dark[] = {GL_RG8}, of_light[] = {GL_RGBA16F}, of_result[] = {GL_RGBA8};
    const frame * const f = &frames[number];
    const int           width = pc_mode.width * dots, height = pc_mode.height * dots;
    const bool          shadows = pc_set.soft_shadows && pc_set.precise_3d && !f->eyes && !pc_set.wireframe;
    const bool          lamps = can_light && !f->eyes && pc_set.lights && pc_set.precise_3d && !pc_set.wireframe && is_lit(f);
    const bool          wet = !f->eyes && f->lights.water[3] > 0, airy = lamps && pc_set.air, glows = pc_set.glow && !f->eyes && !pc_set.wireframe;
    GLuint              seen;
    float               priority[PC_CLASSES + 1] = {0};
    made_of             now;
    static int          made_width = 0;
    bool                made_before, newer;
    double              started;
    bool                room;

    if (!take() || f->name == 0 || f->width % pc_mode.width != 0)
        return false;
    room = canvas_room(&joined, width, height, (int)SDL_arraysize(of_joined), of_joined) && canvas_room(&mended, width, height, 2, of_joined) && (!wet || canvas_room(&wetted, width, height, 1, of_result)) && canvas_room(&result, width, height, 1, of_result);
    for (int i = 0; i < 2; ++i)
        room = room && canvas_room(&dark[i], (width + 1) / 2, (height + 1) / 2, 1, of_dark) && canvas_room(&lit[i], (width + 1) / 2, (height + 1) / 2, 1, of_light) && (!airy || canvas_room(&airs[i], (width + 1) / 2, (height + 1) / 2, 1, of_light));
    for (int i = 0; i < LEVELS; ++i)
        room = room && canvas_room(&lights[i], width >> (i + 1), height >> (i + 1), 1, of_light) &&
               canvas_room(&back[i], width >> (i + 1), height >> (i + 1), 1, of_light);
    if (!room)
    {
        fail();
        return false;
    }
    memset(&now, 0, sizeof(now));
    now.serial = f->serial;
    now.dots = dots;
    now.layer_priority = s->layered ? s->layer_priority : 0;
    memcpy(now.layer, (const float [5]){s->layer_part, s->under_part, s->layer_more[0], s->layer_more[1], s->layer_more[2]}, sizeof(now.layer));
    memcpy(&now.set, &pc_set, sizeof(now.set));
    for (int c = 0; c < PC_CLASSES; ++c)
        now.priority[c] = priority[c] = s->priority[c];
    started = pc_milliseconds();
    newer = send_screens(s);
    pc_part_done(PC_PART_SEND, started);
    if (!newer && made && memcmp(&now, &last_made, sizeof(now)) == 0)
    {
        take_picture(picture);
        return true;
    }
    /* (another size: nothing of the last picture can stand for this one) */
    made_before = made && last_made.dots == now.dots && made_width == width;
    made_width = width;
    last_made = now;
    made = true;
    ++picture_number;
    step_done(STEP_START);
    gl.BindVertexArray(nothing);
    for (int i = 0; i < TARGETS; ++i)
        bind(COLOR + i, GL_TEXTURE_2D_MULTISAMPLE, f->textures[i]);
    gl.UseProgram(joining.name);
    gl.Uniform1i(joining.dots, dots);
    gl.Uniform1i(joining.eyes, f->eyes);
    gl.Uniform1i(joining.lit, f->lit);
    gl.Uniform1i(joining.even, s->even);
    gl.Uniform1i(joining.bands, pc_set.smooth_colors);
    gl.Uniform1i(joining.shades, shadows && f->lit);
    gl.Uniform4fv(joining.classes, PC_CLASSES + 1, &s->classes[0].priority);
    gl.Uniform1i(joining.shifted, s->shifted);
    gl.Uniform4fv(joining.water, 1, wet ? f->lights.water : (const float [4]){0});
    gl.Uniform4fv(joining.water_across, 2, f->lights.water_across[0]);
    gl.Uniform1f(joining.water_time, f->lights.water_time);
    gl.Uniform4fv(joining.sky, 3, s->turned ? (const float [12]){0} : f->lights.sky[0]);
    gl.Uniform4fv(joining.view, 1, (const float [4]){f->lights.middle[0] / f->lights.focal, f->lights.middle[1] / f->lights.focal, (float)pc_mode.width / f->lights.focal, (float)pc_mode.height / f->lights.focal});
    gl.Uniform1i(joining.inside, f->width / width > 0 ? f->width / width : 1);
    gl.Uniform1i(joining.samples, f->samples);
    gl.Uniform1fv(joining.priority, PC_CLASSES + 1, priority);
    gl.Uniform1i(joining.smooth_screens, screens_smoothed());
    gl.Uniform1i(joining.soft, pc_set.smooth_textures);
    gl.Uniform1i(joining.ground, s->ground);
    gl.Uniform1i(joining.text_on, s->text.on);
    gl.Uniform1f(joining.text_priority, (float)s->text.priority);
    text = (written){s->text.on, {s->text.left, s->text.top, s->text.wide, s->text.high}, (float)pc_mode.height};
    gl.Uniform1i(joining.layered, f->has_layer && s->layered);
    if (f->has_layer)
    {
        for (int i = 0; i < LAYER_TARGETS; ++i)
            bind(LAYER_COLOR + i, GL_TEXTURE_2D_MULTISAMPLE, f->layer_textures[i]);
        gl.Uniform1f(joining.layer_priority, (float)s->layer_priority);
        gl.Uniform1f(joining.layer_part, s->layer_part);
        gl.Uniform1f(joining.under_part, s->under_part);
        gl.Uniform4fv(joining.layer_more, 1, (const float [4]){s->layer_more[0], s->layer_more[1], s->layer_more[2], 0});
    }
    gl.Uniform1iv(joining.maps, 2 * MAP_NUMBERS, (const GLint *)s->maps);
    paint(&joined, &joining, 0, 0, width, height);
    step_done(STEP_JOIN);
    gl.UseProgram(mending.name);
    gl.Uniform1i(mending.dots, pc_set.wireframe ? 0 : dots);        // (nothing to mend between two wires)
    bind(THREE, GL_TEXTURE_2D, joined.textures[1]);
    paint(&mended, &mending, joined.textures[0], joined.textures[3], width, height);
    seen = mended.textures[0];
    if (wet)
    {
        gl.UseProgram(wetting.name);
        gl.Uniform4fv(wetting.water, 1, f->lights.water);
        gl.Uniform4fv(wetting.water_across, 2, f->lights.water_across[0]);
        gl.Uniform1f(wetting.water_time, f->lights.water_time);
        gl.Uniform4fv(wetting.view, 1, (const float [4]){f->lights.middle[0] / f->lights.focal, f->lights.middle[1] / f->lights.focal, (float)pc_mode.width / f->lights.focal, (float)pc_mode.height / f->lights.focal});
        gl.Uniform4fv(wetting.sun, 1, (const float [4]){f->lights.sun[0], f->lights.sun[1], f->lights.sun[2], lamps ? f->lights.day : 0});
        bind(THREE, GL_TEXTURE_2D, mended.textures[1]);
        bind(FOUR, GL_TEXTURE_2D, joined.textures[4]);
        paint(&wetted, &wetting, seen, joined.textures[3], width, height);
        seen = wetted.textures[0];
    }
    step_done(STEP_MEND);
    if (shadows)
    {
        gl.UseProgram(hollow.name);
        gl.Uniform1f(hollow.penumbra, f->lit ? f->lights.penumbra : 0);
        paint(&dark[0], &hollow, mended.textures[1], joined.textures[4], pc_mode.width, pc_mode.height);
        paint(&dark[1], &calm, dark[0].textures[0], mended.textures[1], dark[0].width, dark[0].height);
    }
    step_done(STEP_CORNERS);
    if (lamps)
    {
        light_parts(&lighting, f, &lit[0], mended.textures[1]);
        paint(&lit[1], &calm, lit[0].textures[0], mended.textures[1], lit[0].width, lit[0].height);
        if (airy)
        {
            light_parts(&airing, f, &airs[0], mended.textures[1]);
            paint(&airs[1], &calm, airs[0].textures[0], mended.textures[1], airs[0].width, airs[0].height);
        }
    }
    step_done(STEP_LAMPS);
    if (glows)
    {
        paint(&lights[0], &bright, seen, joined.textures[2], width, height);
        for (int i = 1; i < LEVELS; ++i)
            paint(&lights[i], &smaller, lights[i - 1].textures[0], 0, lights[i - 1].width, lights[i - 1].height);
        paint(&back[LEVELS - 2], &bigger, lights[LEVELS - 1].textures[0], lights[LEVELS - 2].textures[0], lights[LEVELS - 1].width, lights[LEVELS - 1].height);
        for (int i = LEVELS - 3; i >= 0; --i)
            paint(&back[i], &bigger, back[i + 1].textures[0], lights[i].textures[0], back[i + 1].width, back[i + 1].height);
    }
    step_done(STEP_GLOW);
    gl.UseProgram(last.name);
    gl.Uniform1f(last.glows, glows ? 1 : 0);
    gl.Uniform1f(last.sharp, pc_set.sharp_details && !f->eyes && !pc_set.wireframe ? (float)dots * SHARP_REACH : 0);
    gl.Uniform4fv(last.spot, 1, (const float [4]){f->lights.spot[0], f->lights.spot[1], lamps ? f->lights.spot[2] * f->lights.day : 0, (float)width / (float)height});
    gl.Uniform1i(last.kind, f->eyes ? 0 : pc_set.colors);
    gl.Uniform1f(last.shadows, shadows ? 1 : 0);
    gl.Uniform1f(last.lights, lamps ? 1 : 0);
    gl.Uniform1f(last.clear, airy ? 0 : 1);
    bind(AIRS, GL_TEXTURE_2D, airy ? airs[1].textures[0] : 0);
    bind(FOUR, GL_TEXTURE_2D, lit[1].textures[0]);
    bind(THREE, GL_TEXTURE_2D, back[0].textures[0]);
    paint(&result, &last, seen, dark[1].textures[0], width, height);
    shown = &result;
    if (pc_set.light_antialiasing && pc_set.antialiasing > 1 && !f->eyes)
        make_steady(f, width, height, made_before);
    step_done(STEP_LAST);
    picture_width = width;
    picture_height = height;
    on_card = with_window;
    if (with_window)
    {
        coming = 0;
        stay_near();
        if (stamps.all_pictures % ONE_IN != 0 || gl.GetError() == GL_NO_ERROR)
            return true;
        fail();
        return false;
    }
    if (made_before && can_wait())
    {
        const size_t    size = (size_t)(width * height) * sizeof(*picture);
        static size_t   had = 0;

        if (coming == size)
            take_picture(picture);
        gl.BindFramebuffer(GL_FRAMEBUFFER, for_memory()->name);
        if (on_the_way == 0)
            gl.GenBuffers(1, &on_the_way);
        gl.BindBuffer(GL_PIXEL_PACK_BUFFER, on_the_way);
        if (had != size)
            gl.BufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)size, NULL, GL_STREAM_READ);
        had = coming = size;
        gl.ReadPixels(0, 0, width, height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, NULL);
        gl.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        gl.Flush();
    }
    else
    {
        coming = 0;
        read_picture(picture);
    }
    if (gl.GetError() == GL_NO_ERROR)
        return true;
    fail();
    return false;
}
