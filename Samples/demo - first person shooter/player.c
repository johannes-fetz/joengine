/*
** Jo Sega Saturn Engine
** Copyright (c) 2012-2026, Johannes Fetz (johannesfetz@gmail.com)
** All rights reserved.
**
** Redistribution and use in source and binary forms, with or without
** modification, are permitted provided that the following conditions are met:
**     * Redistributions of source code must retain the above copyright
**       notice, this list of conditions and the following disclaimer.
**     * Redistributions in binary form must reproduce the above copyright
**       notice, this list of conditions and the following disclaimer in the
**       documentation and/or other materials provided with the distribution.
**     * Neither the name of the Johannes Fetz nor the
**       names of its contributors may be used to endorse or promote products
**       derived from this software without specific prior written permission.
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
** ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL Johannes Fetz BE LIABLE FOR ANY
** DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
** (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
** LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
** ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
** (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
** SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

/*
** The agent: the controls and the movement
**
** - D-pad: forward / backward, turn (the turn speeds up over a few frames: a smooth start like an analog stick)
** - Analog stick (3D pad in analog mode, mission stick), when plugged in: forward / backward and turn, proportional; in the
**   aiming mode it moves the crosshair. The D-pad keeps the priority
** - L / R: step to the side. L + R held: the aiming mode (the agent stands still, the D-pad moves the crosshair; near the
**   edges of the screen the view turns)
** - C: crouch / stand up (a toggle)
** - B: open the door in front of the agent
** - The walls are the boxes of the cells (jo_cells_is_walkable()), the closed doors and the solid entities block the agent;
**   he slides along the walls (the move is tried along X then along Z)
** - Gravity: the agent falls when the floor is below his feet (the drop from the duct)
*/

#include "demo.h"

/** @brief Dead zone of the analog stick (0 to 127) and the full deflection of a control (the D-pad gives it) */
# define STICK_DEAD_ZONE                (12)
# define STICK_FULL                     (127)

/** @brief Speed of the turn now (degrees per frame x 256) and the fraction of a degree of the yaw (x 256: at 60 frames
 *  per second a frame turns about one degree, the fraction matters) */
static int                      turn_speed = 0;
static int                      yaw_fraction = 0;
/** @brief Phase of the walk (degrees) and the amount of the walk (0 to 65536), smoothed */
static int                      walk_phase = 0;
static jo_fixed                 walk_amount = 0;
/** @brief The agent on the floors of the cells: his fall (the drop from the duct: no move on the ground in the air, he falls
 *  straight down through the hole), see jo_cells_walker_move() */
static jo_cells_walker          walker = {.radius = PLAYER_RADIUS, .step = PLAYER_STEP};
static bool                     c_was_down = false;
static bool                     was_in_duct = false;
static bool                     b_was_down = false;
static int                      turn_delta = 0;

void                            player_init(void)
{
    turn_speed = 0;
    walk_phase = 0;
    walk_amount = 0;
    walker.fall_speed = 0;
}

jo_fixed                        player_bob(void)
{
    return (jo_sin(walk_phase));
}

jo_fixed                        player_walk_amount(void)
{
    return (walk_amount);
}

int                             player_turn_delta(void)
{
    return (turn_delta);
}

/** @brief Check if the agent is in a duct: a cell narrower than DUCT_WIDTH, over the floor of the rooms (he crawls in it) */
bool                            player_in_duct(void)
{
    const jo_cell               *cell;
    int                         index;

    index = jo_cells_find(player_x, player_y, player_z, PLAYER_STEP);
    if (index < 0)
        return (false);
    cell = jo_cells_get(index);
    // (over the floor of the rooms: the end of the duct over its hole is a narrow cell too, the agent falls from it)
    return (cell->floor0 < 0 && (cell->x1 - cell->x0 <= DUCT_WIDTH || cell->z1 - cell->z0 <= DUCT_WIDTH));
}

/** @brief The closed doors and the solid entities at a position (the walls: see jo_cells_walker_move()) */
static bool                     is_free(const jo_cells_walker * const w, const jo_fixed x, const jo_fixed z)
{
    // (a door that starts to close on him in the doorway: he can leave it, the door opens again, see doors.c)
    if ((doors_block(x, z, PLAYER_RADIUS) && !doors_block(w->position.x, w->position.z, PLAYER_RADIUS)) ||
        doors_panel_block(x, z, PLAYER_RADIUS, w->position.x, w->position.z))
        return (false);
    if (jo_entities_is_blocked_at(x, w->position.y, z, PLAYER_RADIUS, crouched ? EYE_HEIGHT_CROUCHED : EYE_HEIGHT, JO_NULL))
        return (false);
    return (true);
}

void                            player_update(void)
{
    bool                        up;
    bool                        down;
    bool                        left;
    bool                        right;
    bool                        l;
    bool                        r;
    bool                        c;
    bool                        b;
    int                         forward;
    int                         side;
    int                         speed;
    int                         turn;
    jo_fixed                    dx;
    jo_fixed                    dz;
    jo_fixed                    target_amount;
    int                         previous_yaw;
    int                         stick_x;
    int                         stick_y;

    up = jo_is_pad1_key_pressed(JO_KEY_UP);
    down = jo_is_pad1_key_pressed(JO_KEY_DOWN);
    left = jo_is_pad1_key_pressed(JO_KEY_LEFT);
    right = jo_is_pad1_key_pressed(JO_KEY_RIGHT);
    l = jo_is_pad1_key_pressed(JO_KEY_L);
    r = jo_is_pad1_key_pressed(JO_KEY_R);
    c = jo_is_pad1_key_pressed(JO_KEY_C);
    b = jo_is_pad1_key_pressed(JO_KEY_B);
    stick_x = jo_get_input_stick(0, JoAxis1, STICK_DEAD_ZONE);
    stick_y = jo_get_input_stick(0, JoAxis2, STICK_DEAD_ZONE);
    previous_yaw = yaw;
    // Crouch (a toggle); in a duct (a narrow cell), the agent crawls
    if (c && !c_was_down)
        crouched = !crouched;
    c_was_down = c;
    if (player_in_duct())
    {
        crouched = true;
        was_in_duct = true;
    }
    else if (was_in_duct)
    {
        // Out of the duct (the drop into the washroom): the agent stands up
        crouched = false;
        was_in_duct = false;
    }
    // B pressed: the door in front of the agent; with no door there, the reload of the weapon
    if (b && !b_was_down && !doors_use())
        weapon_request_reload();
    b_was_down = b;
    // The aiming mode: L + R held
    aiming = l && r;
    forward = 0;
    side = 0;
    turn = 0;
    if (aiming)
    {
        // The D-pad moves the crosshair; at the edges of the screen, the view turns
        if (left)
            aim_x -= AIM_CURSOR_SPEED / GAME_FPS;
        if (right)
            aim_x += AIM_CURSOR_SPEED / GAME_FPS;
        if (up)
            aim_y -= AIM_CURSOR_SPEED / GAME_FPS;
        if (down)
            aim_y += AIM_CURSOR_SPEED / GAME_FPS;
        if (!left && !right)
            aim_x += stick_x * (AIM_CURSOR_SPEED / GAME_FPS) / STICK_FULL;
        if (!up && !down)
            aim_y += stick_y * (AIM_CURSOR_SPEED / GAME_FPS) / STICK_FULL;
        if (aim_x < -AIM_CURSOR_EDGE_X)
        {
            yaw -= (-AIM_CURSOR_EDGE_X - aim_x) / 2;
            aim_x = -AIM_CURSOR_EDGE_X;
        }
        else if (aim_x > AIM_CURSOR_EDGE_X)
        {
            yaw += (aim_x - AIM_CURSOR_EDGE_X) / 2;
            aim_x = AIM_CURSOR_EDGE_X;
        }
        if (aim_y < -AIM_CURSOR_EDGE_Y)
        {
            pitch -= (-AIM_CURSOR_EDGE_Y - aim_y) / 2;
            aim_y = -AIM_CURSOR_EDGE_Y;
        }
        else if (aim_y > AIM_CURSOR_EDGE_Y)
        {
            pitch += (aim_y - AIM_CURSOR_EDGE_Y) / 2;
            aim_y = AIM_CURSOR_EDGE_Y;
        }
        turn_speed = 0;
    }
    else
    {
        // The crosshair comes back to the center, the view levels
        aim_x -= aim_x * 10 / GAME_FPS;
        aim_y -= aim_y * 10 / GAME_FPS;
        if (pitch != 0 && (frame_counter % (GAME_FPS / 30)) == 0)
            pitch -= JO_MAX(1, JO_ABS(pitch) / 6) * (pitch > 0 ? 1 : -1);
        if (up)
            forward = STICK_FULL;
        else if (down)
            forward = -STICK_FULL;
        else
            forward = -stick_y;
        if (l && !r)
            side = -STICK_FULL;
        else if (r && !l)
            side = STICK_FULL;
        if (left)
            turn = -1;
        else if (right)
            turn = 1;
        // The turn speeds up over a few frames
        if (turn != 0)
            turn_speed = JO_MIN(turn_speed + (TURN_SPEED * 256 / GAME_FPS) / TURN_RAMP_FRAMES, TURN_SPEED * 256 / GAME_FPS);
        else
            turn_speed = JO_MAX(turn_speed - (TURN_SPEED * 256 / GAME_FPS) / 2, 0);
        if (turn != 0)
            yaw_fraction += turn * turn_speed;
        else if (stick_x != 0)
        {
            turn_speed = 0;
            yaw_fraction += stick_x * (TURN_SPEED * 256 / GAME_FPS) / STICK_FULL;
        }
        else if (turn_speed > 0)
            yaw_fraction += (turn_delta > 0 ? 1 : -1) * turn_speed;
        yaw += yaw_fraction / 256;
        yaw_fraction %= 256;
    }
    yaw = (yaw % 360 + 360) % 360;
    pitch = JO_MAX(-60, JO_MIN(60, pitch));
    turn_delta = yaw - previous_yaw;
    if (turn_delta > 180)
        turn_delta -= 360;
    else if (turn_delta < -180)
        turn_delta += 360;
    // The move: forward along the view, sideways
    speed = WALK_SPEED;
    if (crouched)
        speed = speed * CROUCH_SPEED_PERCENT / 100;
    dx = 0;
    dz = 0;
    if (forward != 0)
    {
        dx += jo_sin(yaw) * speed / GAME_FPS * forward / STICK_FULL;
        dz += jo_cos(yaw) * speed / GAME_FPS * forward / STICK_FULL;
    }
    if (side != 0)
    {
        speed = crouched ? STRAFE_SPEED * CROUCH_SPEED_PERCENT / 100 : STRAFE_SPEED;
        dx += jo_cos(yaw) * speed / GAME_FPS * side / STICK_FULL;
        dz -= jo_sin(yaw) * speed / GAME_FPS * side / STICK_FULL;
    }
    // (he slides along the walls; gravity: the floor of the cell under his feet, the drop from the duct)
    walker.position.x = player_x;
    walker.position.y = player_y;
    walker.position.z = player_z;
    jo_cells_walker_move(&walker, dx, dz, is_free);
    jo_cells_walker_fall(&walker, GRAVITY, FALL_MAX_SPEED, GAME_FPS);
    player_x = walker.position.x;
    player_y = walker.position.y;
    player_z = walker.position.z;
    // The bob of the walk
    target_amount = JO_MAX(JO_ABS(forward), JO_ABS(side)) * JO_FIXED_1 / STICK_FULL;
    walk_amount += (target_amount - walk_amount) * 8 / GAME_FPS;
    if (walk_amount > JO_FIXED_1 / 20)
        walk_phase = (walk_phase + jo_fixed2int(walk_amount * 270) / GAME_FPS) % 360;
}

/*
** END OF FILE
*/
