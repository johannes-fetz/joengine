/*
** Jo Sega Saturn Engine
** Copyright (c) 2012-2020, Johannes Fetz (johannesfetz@gmail.com)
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
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AN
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
#include <jo/jo.h>
#include <jo/modem.h>

/*============================================================================
 * Dial-up modem demo (high level API: jo/modem.h)
 *
 * At boot jo_modem_detect() only checks that the modem is there. A: set the modem up (jo_modem_init()),
 * then A: dial CONNECT_DIAL_NUMBER, B: cancel, hold START: hang up. While connected every button sends a
 * character, and a heartbeat character goes out every 255 frames.
 *============================================================================*/

// 1 to test dialing in Yabause, 0 for real hardware.
// Yabause's NetLink reads "*127,0,0,1*19023" as "connect to 127.0.0.1 port 19023": run "nc -l 19023" first.
#define DIAL_YABAUSE_TEST       0

#if DIAL_YABAUSE_TEST
#define CONNECT_DIAL_NUMBER     "*127,0,0,1*19023"
#else
#define CONNECT_DIAL_NUMBER     "199411"
#endif
#define DIAL_TIMEOUT_FRAMES     (3 * 60 * 60)   // give up after three minutes
#define DIAL_IGNORE_DIAL_TONE   (true)      // a DreamPi or PC bridge gives no real dial tone
#define HANGUP_HOLD_FRAMES      60          // hold START this long (a second) to hang up

// heartbeat message to send periodically (shown newest first, so stored reversed)
static const char g_heartbeat[] = "LOOC si sihT "; // "This is COOL"
static unsigned int g_heartbeat_counter = 0;

static unsigned char g_recv_buf[16] = {0};
static unsigned char g_send_buf[16] = {0};

static unsigned int g_frame = 0;
static unsigned int g_modem_sprite_id = 0;
static unsigned int g_x_sprite_id = 0;

static bool g_modem_detected = false;
static unsigned int g_start_held = 0;       // frames START has been held (hang-up)
static jo_modem_status g_last_status = JO_MODEM_STATUS_NOT_PRESENT;

// DEBUG: frames the last jo_modem_dial() spent dialing
static unsigned int g_dial_frames = 0;
static bool g_dial_started = false;

static bool g_init_tried = false;           // A pressed at least once: jo_modem_init() set the error
static bool g_init_pending = false;         // A pressed: "Setting up the modem..." is shown, then jo_modem_init() runs
static unsigned int g_init_request_frame = 0;

// prepend a single character to the beginning of an array
static void prepend_array(unsigned char* array, unsigned int array_size, unsigned char val)
{
    unsigned int i;

    // shift right by one, last byte first (the areas overlap)
    for (i = array_size - 1; i > 0; i--)
    {
        array[i] = array[i - 1];
    }

    array[0] = val;
}

// convert controller button presses to letters
static char convert_button_to_char(void)
{
    if (jo_is_input_key_down(0, JO_KEY_RIGHT))
        return 'r';

    if (jo_is_input_key_down(0, JO_KEY_LEFT))
        return 'l';

    if (jo_is_input_key_down(0, JO_KEY_DOWN))
        return 'd';

    if (jo_is_input_key_down(0, JO_KEY_UP))
        return 'u';

    if (jo_is_input_key_down(0, JO_KEY_START))
        return 'S';

    if (jo_is_input_key_down(0, JO_KEY_A))
        return 'A';

    if (jo_is_input_key_down(0, JO_KEY_B))
        return 'B';

    if (jo_is_input_key_down(0, JO_KEY_C))
        return 'C';

    if (jo_is_input_key_down(0, JO_KEY_X))
        return 'X';

    if (jo_is_input_key_down(0, JO_KEY_Y))
        return 'Y';

    if (jo_is_input_key_down(0, JO_KEY_Z))
        return 'Z';

    if (jo_is_input_key_down(0, JO_KEY_L))
        return 'L';

    if (jo_is_input_key_down(0, JO_KEY_R))
        return 'R';

    return 0;
}

// modem status codes to text
static const char* status_text(jo_modem_status status)
{
    switch (status)
    {
        case JO_MODEM_STATUS_NOT_PRESENT:
            return "No modem";
        case JO_MODEM_STATUS_IDLE:
            return "Ready";
        case JO_MODEM_STATUS_DIALING:
            return "Dialing " CONNECT_DIAL_NUMBER "...";
        case JO_MODEM_STATUS_CONNECTED:
            return "Connected";
        case JO_MODEM_STATUS_HANGING_UP:
            return "Hanging up...";
        default:
            return "?";
    }
}

// modem error codes to text
static const char* error_text(jo_modem_error error)
{
    switch (error)
    {
        case JO_MODEM_ERROR_NONE:
            return "";
        case JO_MODEM_ERROR_NO_MODEM:
            return "no modem";
        case JO_MODEM_ERROR_BUSY:
            return "busy";
        case JO_MODEM_ERROR_NO_ANSWER:
            return "no answer";
        case JO_MODEM_ERROR_NO_DIALTONE:
            return "no dial tone";
        case JO_MODEM_ERROR_NO_CARRIER:
            return "no carrier";
        case JO_MODEM_ERROR_CARRIER_LOST:
            return "call dropped";
        case JO_MODEM_ERROR_TIMEOUT:
            return "timeout";
        case JO_MODEM_ERROR_REFUSED:
            return "refused";
        case JO_MODEM_ERROR_CANCELLED:
            return "cancelled";
        default:
            return "error";
    }
}

// erase the text rows under the status line (19-26), which differ for each status
static void clear_status_rows(void)
{
    int row;

    for (row = 19; row <= 26; row++)
    {
        jo_printf(1, row, "%-38s", "");
    }
}

// draw to the screen callback
static void my_draw(void)
{
    jo_modem_status status = jo_modem_get_status();
    unsigned int i;

    jo_printf(11, 2, "Dial-Up Modem Demo");

    // draw the modem image
    jo_sprite_change_sprite_scale(1.5);
    jo_sprite_draw3D(g_modem_sprite_id, 0, -40, 500);

    if (!g_modem_detected)
    {
        // draw the red X if the modem is not detected
        jo_sprite_draw3D(g_x_sprite_id, 0, -40, 500);
    }

    jo_sprite_restore_sprite_scale();

    // clear the screen if we have a new status
    if (status != g_last_status)
    {
        clear_status_rows();
        g_last_status = status;
    }

    // Modem status and error
    if (status == JO_MODEM_STATUS_NOT_PRESENT && g_modem_detected)
    {
        // jo_modem_detect() leaves the error at "no modem" until jo_modem_init() has run
        jo_printf(1, 18, "%-22.22s %-15.15s", "Modem found", g_init_tried ? error_text(jo_modem_get_error()) : "");
    }
    else if (status == JO_MODEM_STATUS_NOT_PRESENT)
    {
        // the error would only say "no modem" again
        jo_printf(1, 18, "%-22.22s %-15.15s", status_text(status), "");
    }
    else
    {
        jo_printf(1, 18, "%-22.22s %-15.15s", status_text(status), error_text(jo_modem_get_error()));
    }

    switch (status)
    {
        case JO_MODEM_STATUS_NOT_PRESENT:
            if (g_init_pending)
            {
                jo_printf(1, 19, "%-38s", "Setting up the modem...");
            }
            else if (g_modem_detected)
            {
                jo_printf(1, 19, "%-38s", "A: set up the modem");
            }

            break;
        case JO_MODEM_STATUS_IDLE:
            jo_printf(1, 19, "A: dial");
            break;
        case JO_MODEM_STATUS_DIALING:
            jo_printf(1, 19, "B: cancel");
            break;
        case JO_MODEM_STATUS_CONNECTED:
            jo_printf(1, 19, "Hold START: hang up");

            jo_printf(1, 20, "Send:");
            for (i = 0; i < sizeof(g_send_buf); i++)
            {
                jo_printf(7 + (i * 2), 20, "%c", g_send_buf[i] ? g_send_buf[i] : ' ');
            }

            jo_printf(1, 22, "Recv:");
            for (i = 0; i < sizeof(g_recv_buf); i++)
            {
                jo_printf(7 + (i * 2), 22, "%c", g_recv_buf[i] ? g_recv_buf[i] : ' ');
            }

            jo_printf(1, 24, "Press buttons to send data");
            jo_printf(1, 25, "Sends \"This is COOL\" char periodically");
            jo_printf(1, 26, "Not sent yet: %4d", jo_modem_send_pending());
            break;
        default:
            break;
    }

    // DEBUG: frames spent dialing, at 60 frames a second
    if (g_dial_started)
    {
        jo_printf(1, 28, "DEBUG dial frames: %6u (%u s)", g_dial_frames, g_dial_frames / 60);
    }
}

// wrapper function for sending a character
static void send_char(unsigned char c)
{
    if (jo_modem_send(&c, 1) == 1)
    {
        prepend_array(g_send_buf, sizeof(g_send_buf), c);
    }
}

// gamepad input callback
static void my_gamepad(void)
{
    unsigned char c;

    switch (jo_modem_get_status())
    {
        case JO_MODEM_STATUS_NOT_PRESENT:
            if (!g_modem_detected)
            {
                break;
            }

            if (g_init_pending)
            {
                // "Setting up the modem..." has been on screen for a frame: jo_modem_init() blocks about 1 s,
                // longer if the modem doesn't answer
                if (g_frame - g_init_request_frame >= 2)
                {
                    jo_modem_init();
                    g_init_tried = true;
                    g_init_pending = false;
                }
            }
            else if (jo_is_input_key_down(0, JO_KEY_A))
            {
                // show "Setting up the modem..." first, then set the modem up
                g_init_pending = true;
                g_init_request_frame = g_frame;
            }

            break;

        case JO_MODEM_STATUS_IDLE:
            if (jo_is_input_key_down(0, JO_KEY_A))
            {
                // user wants to dial
                if (jo_modem_dial(CONNECT_DIAL_NUMBER, DIAL_TIMEOUT_FRAMES, DIAL_IGNORE_DIAL_TONE))
                {
                    // a new call: forget what the last one sent and received
                    jo_memset(g_send_buf, 0, sizeof(g_send_buf));
                    jo_memset(g_recv_buf, 0, sizeof(g_recv_buf));
                    g_heartbeat_counter = 0;

                    // DEBUG: start counting dial frames
                    g_dial_frames = 0;
                    g_dial_started = true;
                }
            }
            break;

        case JO_MODEM_STATUS_DIALING:
            if (jo_is_input_key_down(0, JO_KEY_B))
            {
                // user is cancelling a dial
                jo_modem_cancel();
            }

            break;

        case JO_MODEM_STATUS_CONNECTED:
            // every button sends data, so hanging up is START held for a second (a tap still sends 'S')
            if (!jo_is_input_key_pressed(0, JO_KEY_START))
            {
                g_start_held = 0;
            }
            else if (++g_start_held >= HANGUP_HOLD_FRAMES)
            {
                g_start_held = 0;
                jo_modem_hangup();
                break;
            }

            if (jo_is_input_available(0) && (c = (unsigned char)convert_button_to_char()) != 0)
            {
                send_char(c);
            }

            break;

        default:
            break;
    }
}

// heartbeat: one character of "This is COOL" every 256 frames
static void my_heartbeat(void)
{
    if (jo_modem_get_status() != JO_MODEM_STATUS_CONNECTED)
    {
        return;
    }

    if ((g_frame & 255) != 0)
    {
        return;
    }

    send_char((unsigned char)g_heartbeat[g_heartbeat_counter]);

    if (++g_heartbeat_counter >= sizeof(g_heartbeat) - 1)
    {
        g_heartbeat_counter = 0;
    }
}

// everything received since the last frame
static void my_recv(void)
{
    unsigned char data[32];
    int count;
    int i;

    count = jo_modem_recv(data, sizeof(data));
    for (i = 0; i < count; i++)
    {
        prepend_array(g_recv_buf, sizeof(g_recv_buf), data[i]);
    }
}

static void my_frame_counter(void)
{
    g_frame++;

    // DEBUG: jo_modem_dial() only starts the dial, jo_modem_update() runs it,
    // so count the frames the status stays DIALING (until it connects, fails or is cancelled)
    if (jo_modem_get_status() == JO_MODEM_STATUS_DIALING)
    {
        g_dial_frames++;
    }
}

void jo_main(void)
{
    jo_core_init(JO_COLOR_Black);

    g_modem_sprite_id = jo_sprite_add_tga(JO_ROOT_DIR, "MODEM.TGA", JO_COLOR_Green);
    g_x_sprite_id = jo_sprite_add_tga(JO_ROOT_DIR, "X.TGA", JO_COLOR_Black);

    //
    // Note:  Not tested with an actual phone line: only tested with the NetLink USB tunnel.
    // When using a the Netlink USB tunnel listen with: "nc -l 19023"
    //

    // Using the modem (jo/modem.h):
    // 1. Call jo_modem_detect() to know whether there's a modem
    // 2. Register jo_modem_update() as a callback, so the modem's work runs
    //    once per frame.
    // 3. Call jo_modem_init() to set it up. Calling jo_modem_init() too
    //    quickly after boot seems to fail
    // 4. Dial with jo_modem_dial(). The status becomes
    //    JO_MODEM_STATUS_CONNECTED once the call connects.
    // 5. Exchange data with jo_modem_send() and jo_modem_recv()
    // 6. End the call with jo_modem_hangup()



    // 1. find the modem (blocks about 0.75 s, no AT command); A sets it up with jo_modem_init()
    g_modem_detected = jo_modem_detect();

    // 2. the modem's work, once per frame
    jo_core_add_callback(jo_modem_update);

    // 3. to 5. dial and hang up from the gamepad, send and receive while connected
    jo_core_add_callback(my_draw);
    jo_core_add_callback(my_gamepad);
    jo_core_add_callback(my_heartbeat);
    jo_core_add_callback(my_recv);
    jo_core_add_callback(my_frame_counter);

    jo_core_run();
}

/*
** END OF FILE
*/
