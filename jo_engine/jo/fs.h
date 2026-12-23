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
/** @file fs.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine File System function prototypes
 *  @bug No known bugs.
 */

#ifndef __JO_FS_H__
# define __JO_FS_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/*
** The names of the files and of the directories of the CD: 12 characters at most ("LEVEL1.BIN", the dot included), the
** case ignored ("level1.bin" finds LEVEL1.BIN). A longer name in cd/ is never found: the build warns about it
*/

/*
** MACROS
*/
/** @brief Specify the root directory (on the CD) for jo_fs_read_file(), jo_map_load_from_file(), etc. */
# define JO_ROOT_DIR				((const char *)0)
/** @brief Specify the current directory (on the CD) for jo_fs_read_file(), jo_map_load_from_file(), etc. */
# define JO_CURRENT_DIR				((const char *)0)
/** @brief Specify the parent directory for jo_fs_read_file(), jo_map_load_from_file(), etc. */
# define JO_PARENT_DIR				("..")

/*
** TYPEDEFS
*/
/** @brief Function prototype for () */
typedef void                                (*jo_fs_async_read_callback)(char *contents, int length, int optional_token);

/** @brief Change the current directory (equivalent of Unix cd command)
 *  @param sub_dir Sub directory name (use JO_PARENT_DIR for parent directory)
 *  @return true if the directory is the current one, false if not found or not read (the current directory is kept)
 */
bool                                        jo_fs_cd(const char *const sub_dir);

/** @brief Check if a file is in the current directory of the CD (no error printed when it is not: an optional file)
 *  @param filename File name (example: "LEVEL.BIN")
 *  @return true if the file exists
 */
bool                                        jo_fs_file_exists(const char *const filename);

/** @brief Most characters of a name of a file or of a directory of the CD ("LEVEL1.BIN": 12, the dot included) */
# define JO_FS_MAX_FILENAME_LENGTH                  (12)

/** @brief An entry of the current directory of the CD (see jo_fs_get_dir_entry()) */
typedef struct
{
    /** @brief Name, terminated (without the version ";1" of the CD, and without the dot of a name without extension) */
    char                                    name[JO_FS_MAX_FILENAME_LENGTH + 1];
    /** @brief Size in bytes (the size of its records for a directory) */
    unsigned int                            size;
    /** @brief true for a directory ("." and ".." included) */
    bool                                    is_directory;
}                                           jo_fs_dir_entry_info;

/** @brief Count the entries of the current directory of the CD (see jo_fs_cd())
 *  @return Count of the entries, "." and ".." included (0 when the CD can't be read)
 *  @remarks At most JO_FS_MAX_FILES entries: the next ones of a bigger directory are not counted (set JO_FS_MAX_FILES in
 *  the makefile above the count of the files of the directory)
 *  @remarks No read of the CD: the directory was read by jo_fs_cd() (or at the start, for the root directory)
 */
int                                         jo_fs_get_dir_entry_count(void);

/** @brief An entry of the current directory of the CD, in the order of the CD (the names sorted, as ISO 9660 stores them)
 *  @param index Entry from 0 to jo_fs_get_dir_entry_count() - 1 (0 and 1 are "." and "..")
 *  @param info Output: the name, the size and whether it is a directory
 *  @return false if index is out of the directory
 *  @code
 *  jo_fs_dir_entry_info info;
 *  jo_fs_cd("SAVES");
 *  for (int i = 0; jo_fs_get_dir_entry(i, &info); ++i)
 *      if (!info.is_directory)
 *          jo_printf(0, i, "%s %d", info.name, info.size);
 *  jo_fs_cd(JO_PARENT_DIR);
 *  @endcode
 *  @remarks The entries change with jo_fs_cd(): read them before going to another directory
 */
bool                                        jo_fs_get_dir_entry(const int index, jo_fs_dir_entry_info * const info);

/** @brief Read a file on the CD
 *  @param filename Filename (upper case and shorter as possible like "A.TXT")
 *  @param sub_dir Sub directory name (use JO_ROOT_DIR if the file is on the root directory)
 *  @param len return the file length
 *  @return The stream
 */
char*                                       jo_fs_read_file_in_dir(const char *const filename, const char *const sub_dir, int *len);

/** @brief Read a file on the CD and put the contents to "buf"
 *  @param filename Filename (upper case and shorter as possible like "A.TXT")
 *  @param buf Output buffer: the file length + 1 byte at least (a null character is written after the contents)
 *  @param len return the file length
 *  @return The stream
 *  @remarks A compressed file ("JOLZ" first: Compiler/COMMON/jo_lz.py -f) is read decompressed: len is the size of its
 *  data, buf must hold it (+ 1). Fewer sectors read: a file of 40 % of its size loads about 2.5 times faster (the CPU
 *  decompresses about 1 MB per second, while the drive reads the next sectors)
 */
char                                        *jo_fs_read_file_ptr(const char *const filename, void *buf, int *len);

/** @brief Statistics of the files read by jo_fs_read_file_ptr() (the time of a loading: the CD or the CPU)
 *  @param vblanks Time spent reading (VBLANK count), JO_NULL: not wanted
 *  @param bytes Bytes read
 *  @param files Files read
 *  @param reset The counts start again from 0
 */
void                                        jo_fs_get_read_stats(unsigned int * const vblanks, unsigned int * const bytes,
                                                                 unsigned int * const files, const bool reset);

/** @brief Read a file on the CD
 *  @param filename Filename (upper case and shorter as possible like "A.TXT")
 *  @param len return the file length
 *  @return The stream
 */
static  __jo_force_inline char*             jo_fs_read_file(const char *const filename, int *len)
{
    return (jo_fs_read_file_ptr(filename, 0, len));
}

/** @brief Read a file on the CD asynchronously and put the contents to "buf"
 *  @param filename Filename (upper case and shorter as possible like "A.TXT")
 *  @param callback Callback called when the file is loaded
 *  @param optional_token User value to identify the file
 *  @param buf Output buffer: the file length + 1 byte at least (a null character is written after the contents)
 *  @return true if succeed
 *  @remarks A compressed file (see jo_fs_read_file_ptr()) is read as it is on the CD (not decompressed)
 *  @remarks The frames do not wait for the drive: each one takes the sectors already read (8 at most). The music
 *  (jo_audio_play_music()) goes on: it has the drive first when its buffer needs it. The files are read one after the other
 */
bool                                        jo_fs_read_file_async_ptr(const char *const filename, jo_fs_async_read_callback callback, int optional_token, void *buf);

/** @brief Bytes of a sector of the CD (the parts of jo_fs_read_part_async_ptr() start on one) */
# define JO_SECTOR_SIZE                     (2048)

/** @brief Read a part of a file on the CD asynchronously (a pack of the pieces of a big world: the piece of a place read
 *  when the player comes near, without a file of its own for each piece), like jo_fs_read_file_async_ptr()
 *  @param filename Filename (upper case and shorter as possible like "A.TXT")
 *  @param sector First sector of the part (2048 bytes each from the start of the file: a part starts on a sector)
 *  @param size Bytes of the part (its end cut at the end of the file)
 *  @param callback Callback called when the part is read (its contents, its length)
 *  @param optional_token User value to identify the part
 *  @param buf Output buffer: size + 1 bytes at least (the part and a null character after it, like
 *  jo_fs_read_file_async_ptr()), 4 bytes aligned
 *  @return false if the file is not found, the part is beyond its end, or too many reads are waiting
 *  @remarks Parts read one after the other near on the disc cost no seek: the drive reads ahead (keep the parts of
 *  nearby places together in the file)
 */
bool                                        jo_fs_read_part_async_ptr(const char *const filename, const unsigned int sector, const unsigned int size,
                                                                      jo_fs_async_read_callback callback, int optional_token, void *buf);

/** @brief Wait for the end of the reads of jo_fs_read_file_async() (their callbacks called, the files they start too)
 *  @remarks The music (jo_audio_play_music()) goes on meanwhile
 */
void                                        jo_fs_wait_background_jobs(void);

/** @brief Read a file on the CD asynchronously
 *  @param filename Filename (upper case and shorter as possible like "A.TXT")
 *  @param callback Callback called when the file is loaded
 *  @param optional_token User value to identify the file
 *  @return true if succeed
 */
static  __jo_force_inline bool              jo_fs_read_file_async(const char *const filename, jo_fs_async_read_callback callback, int optional_token)
{
    return (jo_fs_read_file_async_ptr(filename, callback, optional_token, 0));
}

/** @brief Open a file
 *  @param file Pointer to an allocated jo_file struct
 *  @param filename Filename (upper case and shorter as possible like "A.TXT")
 *  @return true if succeed
 *  @remarks A compressed file ("JOLZ" first, see jo_fs_read_file_ptr()) is read decompressed by jo_fs_read_next_bytes()
 *  and jo_fs_seek_forward() (file->size: the size of its data; 4 KB more of memory while it is open)
 */
bool                                        jo_fs_open(jo_file * const file, const char *const filename);

/** @brief Close a file
 *  @param file Pointer to an allocated and valid jo_file struct
 */
void                                        jo_fs_close(jo_file * const file);

/** @brief Set the size of the read buffer of the files opened by jo_fs_open()
 *  @param count Number of sectors (2048 bytes) read at once by jo_fs_read_next_bytes() (1 by default)
 *  @remarks Only the files opened after this call use the new size
 *  @remarks A file read in many small pieces (the models of a level read one at a time): a bigger buffer calls the CD
 *  less often (16 sectors: each call of the CD reads 32 KB)
 *  @remarks A stream read a piece per frame (a video, a music): keep 1. The whole sectors of a read go straight to the
 *  output anyway; a bigger buffer makes one frame in several pay the transfer of the whole buffer (measured with a video
 *  of 9 KB per frame: 16 sectors made one frame in 4 about 6 ms longer)
 */
void                                        jo_fs_set_read_sector_count(const int count);

/** @brief Get the size of the read buffer of the files opened by jo_fs_open() (see jo_fs_set_read_sector_count()): a
 *  loader that changes it for its file puts it back after jo_fs_open()
 *  @return Number of sectors (2048 bytes)
 */
int                                         jo_fs_get_read_sector_count(void);

/** @brief Read bytes from a file
 *  @param file Pointer to an allocated and valid jo_file struct
 *  @param buffer Pointer to an allocated buffer (length >= nbytes)
 *  @param nbytes number of bytes to read
 *  @return Number of bytes read (<= 0 means EOF)
 *  @remarks The whole sectors of a big read go straight to the buffer (not through the read buffer of the file: no copy,
 *  and the DMA when the buffer is 4 bytes aligned)
 */
int                                         jo_fs_read_next_bytes(jo_file * const file, char *buffer, unsigned int nbytes);

/** @brief Read bytes from a file without waiting for the drive: only the bytes already read by the CD drive (it reads
 *  ahead while the game runs: a stream read a piece per frame never stops the game)
 *  @param file Pointer to an allocated and valid jo_file struct (not compressed: see jo_fs_open())
 *  @param buffer Pointer to an allocated buffer (length >= nbytes)
 *  @param nbytes Number of bytes wanted
 *  @return Number of bytes read now (0: none yet, call it again later; fewer than nbytes: the rest later), -1 if the read
 *  failed or the file is compressed
 *  @remarks The same position as jo_fs_read_next_bytes(): both can read the same file
 */
int                                         jo_fs_read_available(jo_file * const file, void * const buffer, unsigned int nbytes);

/** @brief Read bytes from a file: all of them
 *  @param file Pointer to an allocated and valid jo_file struct
 *  @param buffer Pointer to an allocated buffer (length >= nbytes)
 *  @param nbytes Number of bytes to read
 *  @return false if the file ends before or if the read failed
 */
static  __jo_force_inline bool              jo_fs_read_exact(jo_file * const file, void * const buffer, const unsigned int nbytes)
{
    return (jo_fs_read_next_bytes(file, (char *)buffer, nbytes) == (int)nbytes);
}

/** @brief Seek forward from current position of a file
 *  @param file Pointer to an allocated and valid jo_file struct
 *  @param nbytes number of bytes to skip
 *  @return true if succeed
 */
bool                                        jo_fs_seek_forward(jo_file * const file, unsigned int nbytes);

/*
** Records read ahead (a stream: a video, the data of a level that moves)
*/

/** @brief Most records read ahead in a jo_fs_records */
# define JO_FS_RECORDS_MAX                          (32)

/** @brief A file of records read ahead in a ring (see jo_fs_records_open()). A record: its size (32 bits, big endian,
 *  these 4 bytes included), then its data. The records are read in a ring of the game while it runs, without waiting
 *  for the drive (only the bytes the drive has already read), and taken in order */
typedef struct
{
    jo_file                 file;
    bool                    open;
    bool                    ended;              // The end of the file is reached (or a read failed)
    unsigned char           *ring;
    unsigned int            ring_size;
    unsigned int            head;               // After the last record read
    unsigned int            first;              // The oldest record in records[]
    unsigned int            count;              // Records read, not taken yet
    unsigned int            offset[JO_FS_RECORDS_MAX];
    unsigned int            size[JO_FS_RECORDS_MAX];
    unsigned int            total;              // Records read since the open
    // The record being read: its size (0: not read yet), the bytes of its size, its place (0xFFFFFFFF: not chosen yet), its
    // bytes read
    unsigned int            pending_size;
    unsigned int            pending_size_bytes;
    unsigned char           pending_head[4];
    unsigned int            pending_at;
    unsigned int            pending_got;
}                           jo_fs_records;

/** @brief Open a file of records (see jo_fs_records)
 *  @param records The state of the reads (kept until jo_fs_records_close())
 *  @param filename Filename
 *  @param ring Memory of the records (4 bytes aligned; the low work RAM is fine: 1 MB the CPUs rarely use otherwise)
 *  @param ring_size Its size: twice the biggest record at least
 *  @return false if the file can't be opened
 *  @remarks A header before the records: jo_fs_read_exact(&records->file, ...) after this call, before the first
 *  jo_fs_records_read()
 *  @remarks A stream reads a piece at each frame: jo_fs_set_read_sector_count(1) before (the default)
 */
bool                                        jo_fs_records_open(jo_fs_records * const records, const char * const filename,
                                                               void * const ring, const unsigned int ring_size);

/** @brief Read the next record in the ring (a part of it if the drive didn't read the rest yet: the next calls go on)
 *  @param records The records
 *  @param ahead The records in the ring at most (JO_FS_RECORDS_MAX at most): nothing is read with ahead records waiting
 *  @param wait true: wait for the drive (the start of a stream), false: only the bytes already read (a frame never waits)
 *  @return true if a whole record was added (call it again for the next one), false otherwise: no room in the ring, the
 *  limit ahead, the end of the file (see jo_fs_records_ended()), or a record not complete yet
 *  @remarks A record is never cut by the end of the ring: it starts again at its start (a record is one block of memory)
 *  @remarks While the game works on the oldest record (jo_fs_records_first(), then jo_fs_records_take()), the next ones
 *  can be read: the place of a record is kept until it is taken
 */
bool                                        jo_fs_records_read(jo_fs_records * const records, const int ahead, const bool wait);

/** @brief The oldest record read (its size field first)
 *  @param records The records
 *  @param size Its size (the 4 bytes of the size included), JO_NULL: not wanted
 *  @return The record (in the ring, 4 bytes aligned: its 32 bits fields can be read in place), JO_NULL if none is read yet
 */
const unsigned char                         *jo_fs_records_first(const jo_fs_records * const records, unsigned int * const size);

/** @brief The oldest record is done: its place in the ring is free for the next ones
 *  @param records The records
 */
void                                        jo_fs_records_take(jo_fs_records * const records);

/** @brief Records read and not taken yet
 *  @param records The records
 *  @return Count
 */
static  __jo_force_inline int               jo_fs_records_count(const jo_fs_records * const records)
{
    return ((int)records->count);
}

/** @brief The end of the file was reached (no more record will be read)
 *  @param records The records
 *  @return true at the end
 */
static  __jo_force_inline bool              jo_fs_records_ended(const jo_fs_records * const records)
{
    return (records->ended);
}

/** @brief Close the file (the records in the ring are lost)
 *  @param records The records
 */
void                                        jo_fs_records_close(jo_fs_records * const records);

/** @brief Drive status: the drive is paused */
# define JO_CD_DRIVE_PAUSE                          (0x01)
/** @brief Drive status: the drive is playing (audio or data) */
# define JO_CD_DRIVE_PLAY                           (0x03)

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_FS_H__ */

/*
** END OF FILE
*/
