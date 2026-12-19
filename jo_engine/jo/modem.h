/*
** Jo Sega Saturn Engine
** Copyright (c) 2012-2025, Johannes Fetz (johannesfetz@gmail.com)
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

/** @file modem.h
 *  @author Rudger, Farkus, port by Slinga (with Claude)
 *
 *  @brief Saturn modem (NetLink or Sega Saturn Modem): dial, answer, send and receive
 *
 *  @warning Not tested with an actual phone line: only tested with the NetLink USB tunnel.
 *  @bug Answering a call (jo_modem_answer()) has not been tested on hardware or in an emulator.
 *
 *  Everything but jo_modem_detect() and jo_modem_init() returns right away. Call jo_modem_update() once per frame
 *  (e.g. jo_core_add_callback(jo_modem_update)): it does the work and moves the data.
 *
 *  @code
 *  if (!jo_modem_init())
 *      return; // no modem
 *  jo_core_add_callback(jo_modem_update);
 *  jo_modem_dial("5551234", 60 * 60, false);
 *  ...
 *  if (jo_modem_get_status() == JO_MODEM_STATUS_CONNECTED)
 *      jo_modem_send(data, size);
 *  @endcode
 *
 *  For AT commands, the UART or other modem features, see jo/modem_hw.h.
 */

#ifndef __JO_MODEM_H__
# define __JO_MODEM_H__

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Modem status */
typedef enum
{
    /** @brief No modem, or jo_modem_init() not called or failed */
    JO_MODEM_STATUS_NOT_PRESENT = 0,
    /** @brief Ready: no call */
    JO_MODEM_STATUS_IDLE,
    /** @brief jo_modem_dial() running */
    JO_MODEM_STATUS_DIALING,
    /** @brief jo_modem_answer() running: waiting for the phone to ring, then answering */
    JO_MODEM_STATUS_WAITING_FOR_CALL,
    /** @brief In a call: jo_modem_send() and jo_modem_recv() carry the data */
    JO_MODEM_STATUS_CONNECTED,
    /** @brief jo_modem_hangup() running */
    JO_MODEM_STATUS_HANGING_UP
}                                   jo_modem_status;

/** @brief Why the last call failed or ended (see jo_modem_get_error()) */
typedef enum
{
    JO_MODEM_ERROR_NONE = 0,
    /** @brief No modem found, or it doesn't answer */
    JO_MODEM_ERROR_NO_MODEM,
    /** @brief The other line is busy */
    JO_MODEM_ERROR_BUSY,
    /** @brief Nobody answered */
    JO_MODEM_ERROR_NO_ANSWER,
    /** @brief No dial tone (phone line not plugged in?). Never when jo_modem_dial() ignores the dial tone */
    JO_MODEM_ERROR_NO_DIALTONE,
    /** @brief The call didn't connect (no carrier from the other modem) */
    JO_MODEM_ERROR_NO_CARRIER,
    /** @brief The call dropped while connected */
    JO_MODEM_ERROR_CARRIER_LOST,
    /** @brief The timeout given to jo_modem_dial() or jo_modem_answer() ran out */
    JO_MODEM_ERROR_TIMEOUT,
    /** @brief The modem refused to dial (too soon after failed attempts, or number blacklisted) */
    JO_MODEM_ERROR_REFUSED,
    /** @brief jo_modem_cancel() (or jo_modem_hangup() before the call connected) */
    JO_MODEM_ERROR_CANCELLED,
    /** @brief Any other modem error */
    JO_MODEM_ERROR_OTHER
}                                   jo_modem_error;

/** @brief Power the modem on and check that it's there, without setting it up
 *  @return true if a modem is plugged in
 *  @remarks Blocking: about 0.75 seconds, with or without a modem. Restarts the modem, so it drops any call.
 *           Optional: use it to know whether there's a modem (e.g. to grey out an "Online" menu) before calling
 *           jo_modem_init(). The status stays JO_MODEM_STATUS_NOT_PRESENT until jo_modem_init().
 */
bool                                jo_modem_detect(void);

/** @brief Find the modem, power it on and set it up
 *  @return false if there is no modem (status JO_MODEM_STATUS_NOT_PRESENT)
 *  @remarks Blocking: about 2 seconds (about 0.75 s if there is no modem). Restarts the modem, so it drops any call.
 *           Calls jo_modem_detect() itself, unless it was just called and found the modem.
 */
bool                                jo_modem_init(void);

/** @brief Do the modem's work: call it once per frame
 *  @remarks Moves data between the modem and the send and receive buffers, advances dialing, answering and
 *           hanging up, and notices when the call drops
 */
void                                jo_modem_update(void);

/** @brief Start dialing (only when the status is JO_MODEM_STATUS_IDLE)
 *  @param number Phone number (digits)
 *  @param timeout_frames Give up after this many frames (60 per second in NTSC, 50 in PAL);
 *         0: the modem's own limit (50 s)
 *  @param ignore_dial_tone true: dial after a few seconds even without a dial tone (ATX3), for lines with no real
 *                          dial tone such as a DreamPi or a PC bridge. false: dial only after a dial tone, else fail
 *                          with JO_MODEM_ERROR_NO_DIALTONE (ATX4)
 *  @return false if the modem isn't idle or the number is too long
 */
bool                                jo_modem_dial(const char * const number, const unsigned int timeout_frames, const bool ignore_dial_tone);

/** @brief Wait for an incoming call and answer it (only when the status is JO_MODEM_STATUS_IDLE)
 *  @param timeout_frames Give up if the phone doesn't ring within this many frames; 0: wait until jo_modem_cancel()
 *  @return false if the modem isn't idle
 *  @warning Untested: answering a call has not been tried on hardware or in an emulator
 */
bool                                jo_modem_answer(const unsigned int timeout_frames);

/** @brief Hang up. Before the call connects, the same as jo_modem_cancel(). */
void                                jo_modem_hangup(void);

/** @brief Stop a jo_modem_dial() or jo_modem_answer() that's still running
 *  (the status goes back to JO_MODEM_STATUS_IDLE)
 */
void                                jo_modem_cancel(void);

/** @brief Current status */
jo_modem_status                     jo_modem_get_status(void);

/** @brief Why the last call failed or ended (JO_MODEM_ERROR_NONE while it goes well) */
jo_modem_error                      jo_modem_get_error(void);

/** @brief Queue data to send (only while JO_MODEM_STATUS_CONNECTED)
 *  @return Bytes queued: less than size when the send buffer is full
 */
int                                 jo_modem_send(const void * const data, const int size);

/** @brief Take the data received so far
 *  @return Bytes copied into buffer (0 if none)
 */
int                                 jo_modem_recv(void * const buffer, const int max_size);

/** @brief Bytes queued by jo_modem_send() that are not sent yet */
int                                 jo_modem_send_pending(void);

/** @brief Bytes received and waiting for jo_modem_recv() */
int                                 jo_modem_recv_available(void);

#ifdef __cplusplus
}
#endif

#endif /* !__JO_MODEM_H__ */

/*
** END OF FILE
*/
