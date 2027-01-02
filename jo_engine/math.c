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
** INCLUDES
*/
#include <stdbool.h>
#include "jo/conf.h"
#include "jo/types.h"
#include "jo/sega_saturn.h"
#include "jo/smpc.h"
#include "jo/time.h"
#include "jo/core.h"
#include "jo/tools.h"
#include "jo/math.h"
#include "internal/tools.h"

/*
** Sinus table: sin(x) for x in [0, pi/2] (1024 steps, Q16.16)
** jo_sin_angle(), jo_cos_angle() and jo_sincos_angle() are inlined (see math.h)
*/
const jo_fixed                  __jo_sin_table[1025] =
{
    0x00000, 0x00065, 0x000C9, 0x0012E, 0x00192, 0x001F7, 0x0025B, 0x002C0,
    0x00324, 0x00389, 0x003ED, 0x00452, 0x004B6, 0x0051B, 0x0057F, 0x005E4,
    0x00648, 0x006AD, 0x00711, 0x00776, 0x007DA, 0x0083F, 0x008A3, 0x00908,
    0x0096C, 0x009D1, 0x00A35, 0x00A9A, 0x00AFE, 0x00B62, 0x00BC7, 0x00C2B,
    0x00C90, 0x00CF4, 0x00D59, 0x00DBD, 0x00E21, 0x00E86, 0x00EEA, 0x00F4E,
    0x00FB3, 0x01017, 0x0107B, 0x010E0, 0x01144, 0x011A8, 0x0120D, 0x01271,
    0x012D5, 0x01339, 0x0139E, 0x01402, 0x01466, 0x014CA, 0x0152E, 0x01593,
    0x015F7, 0x0165B, 0x016BF, 0x01723, 0x01787, 0x017EB, 0x01850, 0x018B4,
    0x01918, 0x0197C, 0x019E0, 0x01A44, 0x01AA8, 0x01B0C, 0x01B70, 0x01BD4,
    0x01C38, 0x01C9B, 0x01CFF, 0x01D63, 0x01DC7, 0x01E2B, 0x01E8F, 0x01EF3,
    0x01F56, 0x01FBA, 0x0201E, 0x02082, 0x020E5, 0x02149, 0x021AD, 0x02210,
    0x02274, 0x022D7, 0x0233B, 0x0239F, 0x02402, 0x02466, 0x024C9, 0x0252D,
    0x02590, 0x025F4, 0x02657, 0x026BA, 0x0271E, 0x02781, 0x027E4, 0x02848,
    0x028AB, 0x0290E, 0x02971, 0x029D5, 0x02A38, 0x02A9B, 0x02AFE, 0x02B61,
    0x02BC4, 0x02C27, 0x02C8A, 0x02CED, 0x02D50, 0x02DB3, 0x02E16, 0x02E79,
    0x02EDC, 0x02F3F, 0x02FA1, 0x03004, 0x03067, 0x030CA, 0x0312C, 0x0318F,
    0x031F1, 0x03254, 0x032B7, 0x03319, 0x0337C, 0x033DE, 0x03440, 0x034A3,
    0x03505, 0x03568, 0x035CA, 0x0362C, 0x0368E, 0x036F1, 0x03753, 0x037B5,
    0x03817, 0x03879, 0x038DB, 0x0393D, 0x0399F, 0x03A01, 0x03A63, 0x03AC5,
    0x03B27, 0x03B88, 0x03BEA, 0x03C4C, 0x03CAE, 0x03D0F, 0x03D71, 0x03DD2,
    0x03E34, 0x03E95, 0x03EF7, 0x03F58, 0x03FBA, 0x0401B, 0x0407C, 0x040DE,
    0x0413F, 0x041A0, 0x04201, 0x04262, 0x042C3, 0x04324, 0x04385, 0x043E6,
    0x04447, 0x044A8, 0x04509, 0x0456A, 0x045CB, 0x0462B, 0x0468C, 0x046EC,
    0x0474D, 0x047AE, 0x0480E, 0x0486F, 0x048CF, 0x0492F, 0x04990, 0x049F0,
    0x04A50, 0x04AB0, 0x04B10, 0x04B71, 0x04BD1, 0x04C31, 0x04C90, 0x04CF0,
    0x04D50, 0x04DB0, 0x04E10, 0x04E70, 0x04ECF, 0x04F2F, 0x04F8E, 0x04FEE,
    0x0504D, 0x050AD, 0x0510C, 0x0516C, 0x051CB, 0x0522A, 0x05289, 0x052E8,
    0x05348, 0x053A7, 0x05406, 0x05464, 0x054C3, 0x05522, 0x05581, 0x055E0,
    0x0563E, 0x0569D, 0x056FC, 0x0575A, 0x057B9, 0x05817, 0x05875, 0x058D4,
    0x05932, 0x05990, 0x059EE, 0x05A4C, 0x05AAA, 0x05B08, 0x05B66, 0x05BC4,
    0x05C22, 0x05C80, 0x05CDE, 0x05D3B, 0x05D99, 0x05DF6, 0x05E54, 0x05EB1,
    0x05F0F, 0x05F6C, 0x05FC9, 0x06026, 0x06084, 0x060E1, 0x0613E, 0x0619B,
    0x061F8, 0x06254, 0x062B1, 0x0630E, 0x0636B, 0x063C7, 0x06424, 0x06480,
    0x064DD, 0x06539, 0x06595, 0x065F2, 0x0664E, 0x066AA, 0x06706, 0x06762,
    0x067BE, 0x0681A, 0x06876, 0x068D1, 0x0692D, 0x06989, 0x069E4, 0x06A40,
    0x06A9B, 0x06AF6, 0x06B52, 0x06BAD, 0x06C08, 0x06C63, 0x06CBE, 0x06D19,
    0x06D74, 0x06DCF, 0x06E2A, 0x06E85, 0x06EDF, 0x06F3A, 0x06F94, 0x06FEF,
    0x07049, 0x070A3, 0x070FE, 0x07158, 0x071B2, 0x0720C, 0x07266, 0x072C0,
    0x0731A, 0x07373, 0x073CD, 0x07427, 0x07480, 0x074DA, 0x07533, 0x0758D,
    0x075E6, 0x0763F, 0x07698, 0x076F1, 0x0774A, 0x077A3, 0x077FC, 0x07855,
    0x078AD, 0x07906, 0x0795F, 0x079B7, 0x07A10, 0x07A68, 0x07AC0, 0x07B18,
    0x07B70, 0x07BC8, 0x07C20, 0x07C78, 0x07CD0, 0x07D28, 0x07D7F, 0x07DD7,
    0x07E2F, 0x07E86, 0x07EDD, 0x07F35, 0x07F8C, 0x07FE3, 0x0803A, 0x08091,
    0x080E8, 0x0813F, 0x08195, 0x081EC, 0x08243, 0x08299, 0x082F0, 0x08346,
    0x0839C, 0x083F2, 0x08449, 0x0849F, 0x084F5, 0x0854A, 0x085A0, 0x085F6,
    0x0864C, 0x086A1, 0x086F7, 0x0874C, 0x087A1, 0x087F6, 0x0884C, 0x088A1,
    0x088F6, 0x0894A, 0x0899F, 0x089F4, 0x08A49, 0x08A9D, 0x08AF2, 0x08B46,
    0x08B9A, 0x08BEF, 0x08C43, 0x08C97, 0x08CEB, 0x08D3F, 0x08D93, 0x08DE6,
    0x08E3A, 0x08E8D, 0x08EE1, 0x08F34, 0x08F88, 0x08FDB, 0x0902E, 0x09081,
    0x090D4, 0x09127, 0x09179, 0x091CC, 0x0921F, 0x09271, 0x092C4, 0x09316,
    0x09368, 0x093BA, 0x0940C, 0x0945E, 0x094B0, 0x09502, 0x09554, 0x095A5,
    0x095F7, 0x09648, 0x0969A, 0x096EB, 0x0973C, 0x0978D, 0x097DE, 0x0982F,
    0x09880, 0x098D0, 0x09921, 0x09972, 0x099C2, 0x09A12, 0x09A63, 0x09AB3,
    0x09B03, 0x09B53, 0x09BA3, 0x09BF2, 0x09C42, 0x09C92, 0x09CE1, 0x09D31,
    0x09D80, 0x09DCF, 0x09E1E, 0x09E6D, 0x09EBC, 0x09F0B, 0x09F5A, 0x09FA8,
    0x09FF7, 0x0A045, 0x0A094, 0x0A0E2, 0x0A130, 0x0A17E, 0x0A1CC, 0x0A21A,
    0x0A268, 0x0A2B5, 0x0A303, 0x0A350, 0x0A39E, 0x0A3EB, 0x0A438, 0x0A485,
    0x0A4D2, 0x0A51F, 0x0A56C, 0x0A5B8, 0x0A605, 0x0A652, 0x0A69E, 0x0A6EA,
    0x0A736, 0x0A782, 0x0A7CE, 0x0A81A, 0x0A866, 0x0A8B2, 0x0A8FD, 0x0A949,
    0x0A994, 0x0A9DF, 0x0AA2A, 0x0AA76, 0x0AAC1, 0x0AB0B, 0x0AB56, 0x0ABA1,
    0x0ABEB, 0x0AC36, 0x0AC80, 0x0ACCA, 0x0AD14, 0x0AD5E, 0x0ADA8, 0x0ADF2,
    0x0AE3C, 0x0AE85, 0x0AECF, 0x0AF18, 0x0AF62, 0x0AFAB, 0x0AFF4, 0x0B03D,
    0x0B086, 0x0B0CE, 0x0B117, 0x0B160, 0x0B1A8, 0x0B1F0, 0x0B239, 0x0B281,
    0x0B2C9, 0x0B311, 0x0B358, 0x0B3A0, 0x0B3E8, 0x0B42F, 0x0B477, 0x0B4BE,
    0x0B505, 0x0B54C, 0x0B593, 0x0B5DA, 0x0B620, 0x0B667, 0x0B6AD, 0x0B6F4,
    0x0B73A, 0x0B780, 0x0B7C6, 0x0B80C, 0x0B852, 0x0B898, 0x0B8DD, 0x0B923,
    0x0B968, 0x0B9AE, 0x0B9F3, 0x0BA38, 0x0BA7D, 0x0BAC1, 0x0BB06, 0x0BB4B,
    0x0BB8F, 0x0BBD4, 0x0BC18, 0x0BC5C, 0x0BCA0, 0x0BCE4, 0x0BD28, 0x0BD6B,
    0x0BDAF, 0x0BDF2, 0x0BE36, 0x0BE79, 0x0BEBC, 0x0BEFF, 0x0BF42, 0x0BF85,
    0x0BFC7, 0x0C00A, 0x0C04C, 0x0C08F, 0x0C0D1, 0x0C113, 0x0C155, 0x0C197,
    0x0C1D8, 0x0C21A, 0x0C25C, 0x0C29D, 0x0C2DE, 0x0C31F, 0x0C360, 0x0C3A1,
    0x0C3E2, 0x0C423, 0x0C463, 0x0C4A4, 0x0C4E4, 0x0C524, 0x0C564, 0x0C5A4,
    0x0C5E4, 0x0C624, 0x0C663, 0x0C6A3, 0x0C6E2, 0x0C721, 0x0C761, 0x0C7A0,
    0x0C7DE, 0x0C81D, 0x0C85C, 0x0C89A, 0x0C8D9, 0x0C917, 0x0C955, 0x0C993,
    0x0C9D1, 0x0CA0F, 0x0CA4D, 0x0CA8A, 0x0CAC7, 0x0CB05, 0x0CB42, 0x0CB7F,
    0x0CBBC, 0x0CBF9, 0x0CC35, 0x0CC72, 0x0CCAE, 0x0CCEB, 0x0CD27, 0x0CD63,
    0x0CD9F, 0x0CDDB, 0x0CE17, 0x0CE52, 0x0CE8E, 0x0CEC9, 0x0CF04, 0x0CF3F,
    0x0CF7A, 0x0CFB5, 0x0CFF0, 0x0D02A, 0x0D065, 0x0D09F, 0x0D0D9, 0x0D113,
    0x0D14D, 0x0D187, 0x0D1C1, 0x0D1FA, 0x0D234, 0x0D26D, 0x0D2A6, 0x0D2DF,
    0x0D318, 0x0D351, 0x0D38A, 0x0D3C2, 0x0D3FB, 0x0D433, 0x0D46B, 0x0D4A3,
    0x0D4DB, 0x0D513, 0x0D54B, 0x0D582, 0x0D5BA, 0x0D5F1, 0x0D628, 0x0D65F,
    0x0D696, 0x0D6CD, 0x0D703, 0x0D73A, 0x0D770, 0x0D7A6, 0x0D7DC, 0x0D812,
    0x0D848, 0x0D87E, 0x0D8B4, 0x0D8E9, 0x0D91E, 0x0D954, 0x0D989, 0x0D9BE,
    0x0D9F2, 0x0DA27, 0x0DA5C, 0x0DA90, 0x0DAC4, 0x0DAF8, 0x0DB2C, 0x0DB60,
    0x0DB94, 0x0DBC8, 0x0DBFB, 0x0DC2F, 0x0DC62, 0x0DC95, 0x0DCC8, 0x0DCFB,
    0x0DD2D, 0x0DD60, 0x0DD92, 0x0DDC5, 0x0DDF7, 0x0DE29, 0x0DE5B, 0x0DE8C,
    0x0DEBE, 0x0DEF0, 0x0DF21, 0x0DF52, 0x0DF83, 0x0DFB4, 0x0DFE5, 0x0E016,
    0x0E046, 0x0E077, 0x0E0A7, 0x0E0D7, 0x0E107, 0x0E137, 0x0E167, 0x0E196,
    0x0E1C6, 0x0E1F5, 0x0E224, 0x0E253, 0x0E282, 0x0E2B1, 0x0E2DF, 0x0E30E,
    0x0E33C, 0x0E36B, 0x0E399, 0x0E3C7, 0x0E3F4, 0x0E422, 0x0E450, 0x0E47D,
    0x0E4AA, 0x0E4D7, 0x0E504, 0x0E531, 0x0E55E, 0x0E58B, 0x0E5B7, 0x0E5E3,
    0x0E610, 0x0E63C, 0x0E667, 0x0E693, 0x0E6BF, 0x0E6EA, 0x0E716, 0x0E741,
    0x0E76C, 0x0E797, 0x0E7C2, 0x0E7EC, 0x0E817, 0x0E841, 0x0E86B, 0x0E895,
    0x0E8BF, 0x0E8E9, 0x0E913, 0x0E93C, 0x0E966, 0x0E98F, 0x0E9B8, 0x0E9E1,
    0x0EA0A, 0x0EA32, 0x0EA5B, 0x0EA83, 0x0EAAB, 0x0EAD4, 0x0EAFC, 0x0EB23,
    0x0EB4B, 0x0EB73, 0x0EB9A, 0x0EBC1, 0x0EBE8, 0x0EC0F, 0x0EC36, 0x0EC5D,
    0x0EC83, 0x0ECAA, 0x0ECD0, 0x0ECF6, 0x0ED1C, 0x0ED42, 0x0ED68, 0x0ED8D,
    0x0EDB3, 0x0EDD8, 0x0EDFD, 0x0EE22, 0x0EE47, 0x0EE6B, 0x0EE90, 0x0EEB4,
    0x0EED9, 0x0EEFD, 0x0EF21, 0x0EF45, 0x0EF68, 0x0EF8C, 0x0EFAF, 0x0EFD2,
    0x0EFF5, 0x0F018, 0x0F03B, 0x0F05E, 0x0F080, 0x0F0A3, 0x0F0C5, 0x0F0E7,
    0x0F109, 0x0F12B, 0x0F14C, 0x0F16E, 0x0F18F, 0x0F1B1, 0x0F1D2, 0x0F1F3,
    0x0F213, 0x0F234, 0x0F254, 0x0F275, 0x0F295, 0x0F2B5, 0x0F2D5, 0x0F2F5,
    0x0F314, 0x0F334, 0x0F353, 0x0F372, 0x0F391, 0x0F3B0, 0x0F3CF, 0x0F3ED,
    0x0F40C, 0x0F42A, 0x0F448, 0x0F466, 0x0F484, 0x0F4A2, 0x0F4BF, 0x0F4DD,
    0x0F4FA, 0x0F517, 0x0F534, 0x0F551, 0x0F56E, 0x0F58A, 0x0F5A6, 0x0F5C3,
    0x0F5DF, 0x0F5FB, 0x0F616, 0x0F632, 0x0F64E, 0x0F669, 0x0F684, 0x0F69F,
    0x0F6BA, 0x0F6D5, 0x0F6EF, 0x0F70A, 0x0F724, 0x0F73E, 0x0F758, 0x0F772,
    0x0F78C, 0x0F7A5, 0x0F7BF, 0x0F7D8, 0x0F7F1, 0x0F80A, 0x0F823, 0x0F83B,
    0x0F854, 0x0F86C, 0x0F885, 0x0F89D, 0x0F8B4, 0x0F8CC, 0x0F8E4, 0x0F8FB,
    0x0F913, 0x0F92A, 0x0F941, 0x0F958, 0x0F96E, 0x0F985, 0x0F99B, 0x0F9B2,
    0x0F9C8, 0x0F9DE, 0x0F9F3, 0x0FA09, 0x0FA1F, 0x0FA34, 0x0FA49, 0x0FA5E,
    0x0FA73, 0x0FA88, 0x0FA9C, 0x0FAB1, 0x0FAC5, 0x0FAD9, 0x0FAED, 0x0FB01,
    0x0FB15, 0x0FB28, 0x0FB3C, 0x0FB4F, 0x0FB62, 0x0FB75, 0x0FB88, 0x0FB9A,
    0x0FBAD, 0x0FBBF, 0x0FBD1, 0x0FBE3, 0x0FBF5, 0x0FC07, 0x0FC18, 0x0FC2A,
    0x0FC3B, 0x0FC4C, 0x0FC5D, 0x0FC6E, 0x0FC7F, 0x0FC8F, 0x0FCA0, 0x0FCB0,
    0x0FCC0, 0x0FCD0, 0x0FCDF, 0x0FCEF, 0x0FCFE, 0x0FD0E, 0x0FD1D, 0x0FD2C,
    0x0FD3B, 0x0FD49, 0x0FD58, 0x0FD66, 0x0FD74, 0x0FD83, 0x0FD90, 0x0FD9E,
    0x0FDAC, 0x0FDB9, 0x0FDC7, 0x0FDD4, 0x0FDE1, 0x0FDEE, 0x0FDFA, 0x0FE07,
    0x0FE13, 0x0FE1F, 0x0FE2B, 0x0FE37, 0x0FE43, 0x0FE4F, 0x0FE5A, 0x0FE66,
    0x0FE71, 0x0FE7C, 0x0FE87, 0x0FE91, 0x0FE9C, 0x0FEA6, 0x0FEB0, 0x0FEBA,
    0x0FEC4, 0x0FECE, 0x0FED8, 0x0FEE1, 0x0FEEB, 0x0FEF4, 0x0FEFD, 0x0FF06,
    0x0FF0E, 0x0FF17, 0x0FF1F, 0x0FF28, 0x0FF30, 0x0FF38, 0x0FF3F, 0x0FF47,
    0x0FF4E, 0x0FF56, 0x0FF5D, 0x0FF64, 0x0FF6B, 0x0FF71, 0x0FF78, 0x0FF7E,
    0x0FF85, 0x0FF8B, 0x0FF91, 0x0FF96, 0x0FF9C, 0x0FFA2, 0x0FFA7, 0x0FFAC,
    0x0FFB1, 0x0FFB6, 0x0FFBB, 0x0FFBF, 0x0FFC4, 0x0FFC8, 0x0FFCC, 0x0FFD0,
    0x0FFD4, 0x0FFD7, 0x0FFDB, 0x0FFDE, 0x0FFE1, 0x0FFE4, 0x0FFE7, 0x0FFEA,
    0x0FFEC, 0x0FFEF, 0x0FFF1, 0x0FFF3, 0x0FFF5, 0x0FFF7, 0x0FFF8, 0x0FFFA,
    0x0FFFB, 0x0FFFC, 0x0FFFD, 0x0FFFE, 0x0FFFF, 0x0FFFF, 0x10000, 0x10000,
    0x10000,
};

#if !defined(JO_PC) && defined(JO_COMPILE_WITH_PRECISE_SINUS_SUPPORT)

/** @brief Bits of an angle below a step of __jo_sin_table */
# define JO_SIN_STEP_BITS       (4)
/** @brief Half of a step of __jo_sin_table, in units of angle: the rounding of a value that grows with the angle */
# define JO_SIN_STEP_HALF       (1 << (JO_SIN_STEP_BITS - 1))
/** @brief Bits of the steps of a quarter of a turn */
# define JO_SIN_QUARTER_BITS    (10)
/** @brief Quarters of a turn */
# define JO_SIN_QUARTERS        (4)

/*
** The value between 2 steps is from + ((to - from) * fraction + half) / 16, rounded down (as the PC version does). With
** the 2 steps going up and the 2 steps going down of the quarter of the table, all positive: up = first + (rise *
** fraction + half) / 16 and down = second - (fall * fraction + half - 1) / 16. The opposite of a value takes the other
** rounding: -(first + (rise * fraction + half - 1) / 16) and -(second - (fall * fraction + half) / 16).
*/
void                    __jo_sincos_between(const unsigned int angle, jo_fixed * const sin_value, jo_fixed * const cos_value)
{
    const unsigned int  index = angle >> JO_SIN_STEP_BITS;
    const unsigned int  fraction = angle & ((1 << JO_SIN_STEP_BITS) - 1);
    const jo_fixed      *up = __jo_sin_table + (index & (JO_SIN_QUARTER_STEPS - 1));
    const jo_fixed      *down = __jo_sin_table + JO_SIN_QUARTER_STEPS - (index & (JO_SIN_QUARTER_STEPS - 1));
    const unsigned int  rise = (unsigned int)(up[1] - up[0]) * fraction;
    const unsigned int  fall = (unsigned int)(down[0] - down[-1]) * fraction;

    switch ((index >> JO_SIN_QUARTER_BITS) & (JO_SIN_QUARTERS - 1))
    {
        case 0:
            *sin_value = up[0] + (jo_fixed)((rise + JO_SIN_STEP_HALF) >> JO_SIN_STEP_BITS);
            *cos_value = down[0] - (jo_fixed)((fall + JO_SIN_STEP_HALF - 1) >> JO_SIN_STEP_BITS);
            break;
        case 1:
            *sin_value = down[0] - (jo_fixed)((fall + JO_SIN_STEP_HALF - 1) >> JO_SIN_STEP_BITS);
            *cos_value = -(up[0] + (jo_fixed)((rise + JO_SIN_STEP_HALF - 1) >> JO_SIN_STEP_BITS));
            break;
        case 2:
            *sin_value = -(up[0] + (jo_fixed)((rise + JO_SIN_STEP_HALF - 1) >> JO_SIN_STEP_BITS));
            *cos_value = -(down[0] - (jo_fixed)((fall + JO_SIN_STEP_HALF) >> JO_SIN_STEP_BITS));
            break;
        default:
            *sin_value = -(down[0] - (jo_fixed)((fall + JO_SIN_STEP_HALF) >> JO_SIN_STEP_BITS));
            *cos_value = up[0] + (jo_fixed)((rise + JO_SIN_STEP_HALF) >> JO_SIN_STEP_BITS);
            break;
    }
}

#endif

/*
** FIXED Q16.16 Number
*/

/*
** jo_fixed_mult(), jo_fixed_dot() and jo_fixed_div() are inlined (see math.h)
** Thanks Ponut64 for the first optimized versions!
**
**  - https://github.com/johannes-fetz/joengine/pull/15
**  - https://github.com/johannes-fetz/joengine/pull/17
**  - https://github.com/johannes-fetz/joengine/pull/19
*/

jo_fixed            jo_fixed_pow(jo_fixed x, jo_fixed y)
{
    jo_fixed        result;
    int             n;

    // Only the integer part of y is used (toward 0: -0.5 is 0; no -y, it overflowed for the smallest y)
    n = JO_DIV_BY_65536(y);
    if (y < 0 && (y & JO_FIXED_DECIMAL_MASK))
        ++n;
    // A negative exponent: (1 / x)^n (x^n overflowed or lost its precision before the division: pow(16, -4) was 32768,
    // pow(-2, -17) was positive)
    if (n < 0)
    {
        x = jo_fixed_div(JO_FIXED_1, x);
        n = -n;
    }
    // Exponentiation by squaring
    for (result = JO_FIXED_1; n > 0; n >>= 1)
    {
        if (n & 1)
            result = jo_fixed_mult(result, x);
        x = jo_fixed_mult(x, x);
    }
    return (result);
}

/*
** OTHER
*/

int                 jo_gcd(int a, int b)
{
    unsigned int    u;
    unsigned int    v;
    unsigned int    t;
    int             shift;

#ifdef JO_DEBUG
    if (a <= 0)
    {
        jo_core_error("a <= 0 in jo_gcd()");
        return (-1);
    }
    if (b <= 0)
    {
        jo_core_error("b <= 0 in jo_gcd()");
        return (-1);
    }
#endif
    // Binary GCD (Stein): shifts and subtractions only. The subtraction version looped max(a, b) / min(a, b) times
    // (1000000 times for jo_gcd(1, 1000000)) and never ended with 0 or a negative value
    u = (unsigned int)JO_ABS(a);
    v = (unsigned int)JO_ABS(b);
    if (u == 0)
        return ((int)v);
    if (v == 0)
        return ((int)u);
    for (shift = 0; ((u | v) & 1) == 0; ++shift)
    {
        u >>= 1;
        v >>= 1;
    }
    while ((u & 1) == 0)
        u >>= 1;
    do
    {
        while ((v & 1) == 0)
            v >>= 1;
        if (u > v)
        {
            t = u;
            u = v;
            v = t;
        }
        v -= u;
    } while (v != 0);
    // (a product: a variable shift is a loop of libgcc)
    return ((int)(u * __jo_bits[shift]));
}

/** @brief Angle (degree, 0 to 45) of a slope (0 to 1): polynomial approximation of atan(t)
 *  @param t Slope (Q16.16)
 *  @return Angle in degree (Q16.16)
 */
static jo_fixed                 jo_atan_degrees_0_45(const jo_fixed t)
{
    // atan(t) ~ 45 t - t (t - 1) (14.02 + 3.80 t)
    // t is in [0, 1] in Q16.16: t * (t - 1) is in [-2^30, 0].
    const jo_fixed quadratic = (t * (t - JO_FIXED_1)) >> 16;

    return (45 * t - jo_fixed_mult(quadratic, 918815 + jo_fixed_mult(249037, t)));
}

int                             jo_atan2_degrees(jo_fixed y, jo_fixed x)
{
    jo_fixed                    ax;
    jo_fixed                    ay;
    int                         a;

    // (the smallest int: its absolute value is negative. Halved: the same direction)
    if (x == (jo_fixed)0x80000000 || y == (jo_fixed)0x80000000)
    {
        x >>= 1;
        y >>= 1;
    }
    if (y == 0)
        return (x < 0 ? 180 : 0);
    if (x == 0)
        return (y < 0 ? -90 : 90);
    ax = JO_ABS(x);
    ay = JO_ABS(y);
    // First octant: the slope is 0 to 1
    if (ax >= ay)
        a = jo_fixed2int(jo_atan_degrees_0_45(jo_fixed_div(ay, ax)));
    else
        a = 90 - jo_fixed2int(jo_atan_degrees_0_45(jo_fixed_div(ax, ay)));
    // Express the quadrant directly in -179 to 180.
    if (x < 0)
    {
        if (y >= 0 || a == 0)
            return (180 - a);
        return (a - 180);
    }
    return (y < 0 ? -a : a);
}

/** @brief Angle (jo_angle, 0 to 8192: 0 to 45 degrees) of a slope (0 to 1): polynomial approximation of atan(t)
 *  @param t Slope (Q16.16)
 *  @return Angle (jo_angle, 65536 per turn)
 *  @remarks atan(t) ~ t (c1 + t^2 (c3 + t^2 (c5 + t^2 (c7 + t^2 (c9 + t^2 c11))))), the error under 1e-5 radian: under
 *           one unit of jo_angle (a camera aimed with it does not shake)
 */
static jo_angle                 jo_atan_angle_0_45(const jo_fixed t)
{
    jo_fixed                    t2;
    jo_fixed                    p;
    jo_fixed                    tp;

    t2 = jo_fixed_mult(t, t);
    // (the coefficients in radians x 65536: 0.99997726, -0.33262347, 0.19354346, -0.11643287, 0.05265332, -0.01172120)
    p = -768;
    p = 3451 + jo_fixed_mult(t2, p);
    p = -7631 + jo_fixed_mult(t2, p);
    p = 12684 + jo_fixed_mult(t2, p);
    p = -21799 + jo_fixed_mult(t2, p);
    p = 65535 + jo_fixed_mult(t2, p);
    // (radians to jo_angle: x 32768 / pi = x 10430.378 / 65536 in Q16: the product read in Q16 x 10430.378. Rounded: + 3
    // (the mean of the 6 products rounded down) and + 0.5 unit, the error was up to 1.75 units, always too low)
    tp = jo_fixed_mult(t, p) + 3;
    return ((jo_angle)((tp * 10430 + jo_fixed_mult(tp, 24772) + 32768) >> 16));
}

jo_angle                        jo_atan2_fixed(jo_fixed y, jo_fixed x)
{
    jo_fixed                    ax;
    jo_fixed                    ay;
    int                         a;

    // (the smallest int: its absolute value is negative. Halved: the same direction)
    if (x == (jo_fixed)0x80000000 || y == (jo_fixed)0x80000000)
    {
        x >>= 1;
        y >>= 1;
    }
    if (y == 0)
        return (x < 0 ? -32768 : 0);
    if (x == 0)
        return (y < 0 ? -16384 : 16384);
    ax = JO_ABS(x);
    ay = JO_ABS(y);
    // First octant: the slope is 0 to 1 (a division of the hardware unit)
    if (ax >= ay)
        a = jo_atan_angle_0_45(jo_fixed_div(ay, ax));
    else
        a = 16384 - jo_atan_angle_0_45(jo_fixed_div(ax, ay));
    // Quadrant: -32768 to 32767, the direction of (x, y) like jo_atan2_angle()
    if (x < 0)
        a = y < 0 ? a - 32768 : 32768 - a;
    else if (y < 0)
        a = -a;
    return ((jo_angle)a);
}

jo_fixed                        __jo_acos_fixed_rad(jo_fixed cosinus)
{
    jo_angle                    a;

    cosinus = JO_MAX(-JO_FIXED_1, JO_MIN(JO_FIXED_1, cosinus));
    // acos(c) = atan2(sin, c) with sin = sqrt((1 - c) (1 + c)): 0 to 32768 (pi; atan2(0, -1) is -32768, the same angle)
    a = jo_atan2_fixed(jo_fixed_sqrt(jo_fixed_mult(JO_FIXED_1 - cosinus, JO_FIXED_1 + cosinus)), cosinus);
    return ((jo_fixed)(((long long)(unsigned short)a * JO_FIXED_PI_2) >> 16));
}

/** @brief Convert a vector of floats to fixed numbers (Internal usage)
 *  @param in Vector of floats
 *  @param out Vector of fixed numbers
 */
static void __jo_vectorf_to_fixed(const jo_vectorf * const in, jo_vector_fixed * const out)
{
    out->x = jo_float2fixed(in->x);
    out->y = jo_float2fixed(in->y);
    out->z = jo_float2fixed(in->z);
}

/** @brief Convert a vector of fixed numbers to floats, times 2^shift (Internal usage)
 *  @param in Vector of fixed numbers
 *  @param shift Power of 2 (0: the same values)
 *  @param out Vector of floats
 */
static void __jo_vector_fixed_to_float(const jo_vector_fixed * const in, const int shift, jo_vectorf * const out)
{
    out->x = jo_fixed2float(in->x);
    out->y = jo_fixed2float(in->y);
    out->z = jo_fixed2float(in->z);
    if (shift != 0)
    {
        out->x = __jo_float_scale2(out->x, shift);
        out->y = __jo_float_scale2(out->y, shift);
        out->z = __jo_float_scale2(out->z, shift);
    }
}

/** @brief A fixed division, saturated when the divisor is 0 (Internal usage) */
static jo_fixed __jo_fixed_div_or_max(const jo_fixed dividend, const jo_fixed divisor)
{
    if (divisor == 0)
        return (dividend < 0 ? JO_FIXED_MIN : JO_FIXED_MAX);
    return (jo_fixed_div(dividend, divisor));
}

/** @brief Convert a matrix of floats to fixed numbers (Internal usage) */
static void   __jo_matrixf_to_fixed(const jo_matrixf * const in, jo_matrix * const out)
{
    int                         i;

    for (i = 0; i < 16; ++i)
        out->table[i] = jo_float2fixed(in->table[i]);
}

/** @brief Convert a matrix of fixed numbers to floats (Internal usage) */
static void   __jo_matrix_to_float(const jo_matrix * const in, jo_matrixf * const out)
{
    int                         i;

    for (i = 0; i < 16; ++i)
        out->table[i] = jo_fixed2float(in->table[i]);
}

/*
** Floats in integers: the float API of the engine converts its floats to fixed numbers (and back) on their bits, no
** float routine of libgcc. The variable shifts are multiplications by a power of 2 (the SH-2 shifts by 1, 2, 8 or 16
** bits only); a right shift is the high word of a 64 bits product (dmulu.l)
*/

float                           __jo_float_scale2(const float x, const int shift)
{
    unsigned int                        bits;
    int                                 exponent;

    bits = __jo_float_bits(x);
    exponent = (int)((bits >> 23) & 0xFF);
    // (0 stays 0)
    if (exponent == 0)
        return (__jo_float_from_bits(bits & 0x80000000u));
    exponent += shift;
    if (exponent <= 0)
        return (__jo_float_from_bits(bits & 0x80000000u));
    if (exponent >= 255)
        return (__jo_float_from_bits((bits & 0x80000000u) | 0x7F7FFFFFu));
    return (__jo_float_from_bits((bits & 0x807FFFFFu) | ((unsigned int)exponent << 23)));
}

jo_fixed                        __jo_float_to_fixed(const float x)
{
    unsigned int                bits;
    unsigned int                mantissa;
    unsigned int                v;
    int                         exponent;

    bits = __jo_float_bits(x);
    exponent = (int)((bits >> 23) & 0xFF) - 127;
    // (under 2^-16: 0; from 2^15: out of the range)
    if (exponent < -16)
        return (0);
    if (exponent >= 15)
        return ((bits & 0x80000000u) ? JO_FIXED_MIN : JO_FIXED_MAX);
    // (the value: mantissa x 2^(exponent - 7), the shift from -23 to 7; the bits shifted out on the right are lost:
    // rounded toward 0 like a cast)
    mantissa = (bits & 0x7FFFFFu) | 0x800000u;
    if (exponent >= 7)
        v = mantissa * __jo_bits[exponent - 7];
    else
        v = (unsigned int)(((unsigned long long)mantissa * __jo_bits[25 + exponent]) >> 32);
    return ((bits & 0x80000000u) ? -(jo_fixed)v : (jo_fixed)v);
}

float                           __jo_fixed_to_float(const jo_fixed x)
{
    unsigned int                sign;
    unsigned int                v;
    unsigned int                m;
    unsigned int                rest;
    unsigned int                half;
    int                         top;
    int                         k;

    if (x == 0)
        return (__jo_float_from_bits(0));
    sign = x < 0 ? 0x80000000u : 0;
    v = x < 0 ? 0u - (unsigned int)x : (unsigned int)x;
    top = (int)jo_highest_bit(v);
    // (the 24 highest bits are the mantissa; more bits: rounded to the nearest, to even on a tie, like the conversion of
    // the compiler)
    if (top <= 23)
        m = v * __jo_bits[23 - top];
    else
    {
        k = top - 23;
        m = (unsigned int)(((unsigned long long)v * __jo_bits[32 - k]) >> 32);
        rest = v - m * __jo_bits[k];
        half = __jo_bits[k - 1];
        if (rest > half || (rest == half && (m & 1)))
        {
            ++m;
            if (m == 0x1000000u)
            {
                m = 0x800000u;
                ++top;
            }
        }
    }
    // (the value: v x 2^-16 = 1.m x 2^(top - 16), the exponent biased by 127)
    return (__jo_float_from_bits(sign | ((unsigned int)(top + 111) << 23) | (m & 0x7FFFFFu)));
}

int                             __jo_floats_to_fixed_scaled(const float * const in, jo_fixed * const out, const int count,
                                                            const int top)
{
    int                         largest;
    int                         exponent;
    int                         shift;
    int                         k;

    largest = 0;
    for (k = 0; k < count; ++k)
    {
        exponent = (int)((__jo_float_bits(in[k]) >> 23) & 0xFF);
        if (exponent > largest)
            largest = exponent;
    }
    if (largest == 0)
    {
        for (k = 0; k < count; ++k)
            out[k] = 0;
        return (0);
    }
    // (the exponent of the largest value becomes top)
    shift = top + 127 - largest;
    for (k = 0; k < count; ++k)
        out[k] = __jo_float_to_fixed(__jo_float_scale2(in[k], shift));
    return (shift);
}

#ifdef JO_PC
float                           jo_atan2f_rad(const float y, const float x)
{
    return ((float)__builtin_atan2(y, x));
}
#endif

jo_angle                        __jo_atan2_floats(const float y, const float x)
{
    float                       in[2];
    jo_fixed                    out[2];

    // (the same power of 2 for both: the angle is kept; the largest one between 2^14 and 2^15 for the precision)
    in[0] = y;
    in[1] = x;
    __jo_floats_to_fixed_scaled(in, out, 2, 14);
    return (jo_atan2_fixed(out[0], out[1]));
}

#ifndef JO_PC
float                           jo_atan2f_rad(const float y, const float x)
{
    return (jo_fixed2float(__jo_angle_to_fixed_rad(__jo_atan2_floats(y, x))));
}
#endif

void                        jo_planar_rotate(const jo_pos2D * const point, const jo_pos2D * const origin, const int angle, jo_pos2D * const result)
{
    register int            dx;
    register int            dy;
    jo_fixed                cos_theta;
    jo_fixed                sin_theta;

    dx = point->x - origin->x;
    dy = point->y - origin->y;
    jo_sincos(angle, &sin_theta, &cos_theta);
    // (64 bits products, rounded once: dx * cos overflowed above 32767 pixels, the 2 products rounded down were 3 pixels
    // off at 1000 pixels)
    result->x = (int)(((long long)dx * cos_theta - (long long)dy * sin_theta + 32768) >> 16) + origin->x;
    result->y = (int)(((long long)dy * cos_theta + (long long)dx * sin_theta + 32768) >> 16) + origin->y;
}

/*
██████╗  █████╗ ███╗   ██╗██████╗  ██████╗ ███╗   ███╗
██╔══██╗██╔══██╗████╗  ██║██╔══██╗██╔═══██╗████╗ ████║
██████╔╝███████║██╔██╗ ██║██║  ██║██║   ██║██╔████╔██║
██╔══██╗██╔══██║██║╚██╗██║██║  ██║██║   ██║██║╚██╔╝██║
██║  ██║██║  ██║██║ ╚████║██████╔╝╚██████╔╝██║ ╚═╝ ██║
╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═══╝╚═════╝  ╚═════╝ ╚═╝     ╚═╝
*/

/* single phase linear congruential random integer generator */

#define JO_RANDOM_M             (2147483647)
#define JO_RANDOM_A             (16807)
#define JO_RANDOM_Q             (JO_RANDOM_M / JO_RANDOM_A)
#define JO_RANDOM_R             (JO_RANDOM_M % JO_RANDOM_A)

int                             jo_random_seed = 1;

int                             jo_random(int max)
{
    unsigned long long          product;
    unsigned int                seed;

    // seed = 16807 * seed mod (2^31 - 1) without division (Carta): the product has 46 bits, 2^31 = 1 mod (2^31 - 1),
    // so the high part (bits 31 and up) is added to the low part (bits 0 to 30). Same sequence as Schrage's method
    // (2 divisions and 2 modulos by libgcc)
    seed = (unsigned int)jo_random_seed;
    if (seed == 0 || seed == JO_RANDOM_M)
    {
        // 0 and 2^31 - 1 (0 modulo 2^31 - 1) give 2^31 - 1 forever: jo_random(6) always returned 2 (a seed of 0: the
        // date of jo_core_init() all at zero, on an emulator). Another seed
        seed = 1;
        jo_random_seed = 1;
    }
    if (seed >= JO_RANDOM_M)
    {
        // Seed out of 1 to 2^31 - 2 (negative, set by the program): Schrage's method as before
        jo_random_seed = JO_RANDOM_A * (jo_random_seed % JO_RANDOM_Q) - JO_RANDOM_R * (jo_random_seed / JO_RANDOM_Q);
        if (jo_random_seed <= 0)
            jo_random_seed += JO_RANDOM_M;
    }
    else
    {
        product = (unsigned long long)seed * JO_RANDOM_A;
        seed = (unsigned int)(product & JO_RANDOM_M) + (unsigned int)(product >> 31);
        if (seed >= JO_RANDOM_M)
            seed -= JO_RANDOM_M;
        jo_random_seed = (int)seed;
    }
    // Power of 2: a mask instead of a modulo (same result, the seed is positive)
    if (max > 0 && (max & (max - 1)) == 0)
        return (jo_random_seed & (max - 1)) + 1;
    // (the modulo by the division unit, see jo_int_div(): a % b = a - (a / b) x b in C. Not ___modsi3 of the library)
    return jo_random_seed - jo_int_div(jo_random_seed, max) * max + 1;
}

/*
** Square roots: the value is shifted left by an even count of bits into [2^30, 2^32) (4 constant shifts: the SH-2 has no
** variable shift), the inverse of its root is read in a table (linear interpolation between 2 entries), a product gives
** a first root and a second step by 2 products gives the root 8 units of 2^-15 near: no division (39 cycles). The root
** shifted back is exact unless the bits shifted out are close to a whole number: only then it is checked by its square.
** Checked against the exact integer part of the root for all the 2^32 values (jo_sqrt) and all the 2^31 positive values
** (jo_fixed_sqrt). jo_vector_fixed_normalize() keeps a first root and one division: it needs the inverse of the root.
*/

/** @brief sqrt(64 + i) * 2048, rounded (the root of the 8 high bits of a value in [2^30, 2^32)) */
static const unsigned short             jo_sqrt_table[193] =
{
    16384, 16512, 16638, 16764, 16888, 17012, 17135, 17257, 17378, 17498, 17618, 17736, 17854, 17971, 18087, 18203,
    18318, 18432, 18545, 18658, 18770, 18882, 18992, 19102, 19212, 19321, 19429, 19537, 19644, 19750, 19856, 19961,
    20066, 20170, 20274, 20377, 20480, 20582, 20684, 20785, 20886, 20986, 21085, 21185, 21283, 21382, 21480, 21577,
    21674, 21771, 21867, 21962, 22058, 22153, 22247, 22341, 22435, 22528, 22621, 22713, 22806, 22897, 22989, 23080,
    23170, 23261, 23351, 23440, 23530, 23619, 23707, 23796, 23884, 23971, 24059, 24146, 24232, 24319, 24405, 24491,
    24576, 24661, 24746, 24831, 24915, 24999, 25083, 25166, 25249, 25332, 25415, 25497, 25580, 25661, 25743, 25824,
    25905, 25986, 26067, 26147, 26227, 26307, 26387, 26466, 26545, 26624, 26703, 26781, 26859, 26937, 27015, 27092,
    27170, 27247, 27324, 27400, 27477, 27553, 27629, 27705, 27780, 27856, 27931, 28006, 28081, 28155, 28230, 28304,
    28378, 28452, 28525, 28599, 28672, 28745, 28818, 28891, 28963, 29035, 29108, 29180, 29251, 29323, 29394, 29466,
    29537, 29608, 29678, 29749, 29819, 29890, 29960, 30030, 30099, 30169, 30238, 30308, 30377, 30446, 30515, 30583,
    30652, 30720, 30788, 30856, 30924, 30992, 31059, 31127, 31194, 31261, 31328, 31395, 31462, 31529, 31595, 31661,
    31727, 31794, 31859, 31925, 31991, 32056, 32122, 32187, 32252, 32317, 32382, 32446, 32511, 32575, 32640, 32704,
    32768
};

/** @brief Shift a value into [2^30, 2^32) by an even count of bits
 *  @param value Value (not 0, output: shifted)
 *  @param scale Scale of the root of a value that is not shifted
 *  @return Scale of the root: scale / 2^(count of pairs of bits of the shift). The high word of root * scale is the root
 *          shifted back (no variable shift)
 */
static  __jo_force_inline unsigned int  jo_sqrt_normalize(unsigned int * const value, unsigned int scale)
{
    unsigned int                        v;

    v = *value;
    if (v < (1u << 16))
    {
        v <<= 16;
        scale >>= 8;
    }
    if (v < (1u << 24))
    {
        v <<= 8;
        scale >>= 4;
    }
    if (v < (1u << 28))
    {
        v <<= 4;
        scale >>= 2;
    }
    if (v < (1u << 30))
    {
        v <<= 2;
        scale >>= 1;
    }
    *value = v;
    return (scale);
}

/** @brief First root of a value in [2^30, 2^32): sqrt(v / 2^24) * 2^19, about 2^-14 near (linear interpolation)
 *  @param v Value
 */
static  __jo_force_inline unsigned int  jo_sqrt_first_root(const unsigned int v)
{
    const unsigned short                *t;
    unsigned short                      f;
    unsigned short                      rise;
    unsigned int                        first;

    t = jo_sqrt_table + ((v >> 24) - 64);
    f = (v >> 16) & 0xFF;
    first = t[0];
    rise = (unsigned short)(t[1] - first);
    // (a product of 2 numbers of 16 bits: half of the time of a product of 32 bits)
    return ((first << 8) + (unsigned int)rise * f);
}

/** @brief 2^19 / sqrt(64 + i), rounded down, 65535 at most (the inverse of the root of the 8 high bits of a value) */
static const unsigned short             jo_inverse_sqrt_table[193] =
{
    65535, 65029, 64535, 64051, 63579, 63116, 62664, 62221,
    61787, 61363, 60947, 60539, 60139, 59748, 59363, 58987,
    58617, 58254, 57897, 57548, 57204, 56867, 56535, 56209,
    55889, 55574, 55264, 54960, 54660, 54366, 54076, 53790,
    53509, 53233, 52961, 52692, 52428, 52168, 51912, 51659,
    51410, 51165, 50923, 50684, 50449, 50217, 49988, 49763,
    49540, 49320, 49104, 48890, 48678, 48470, 48264, 48061,
    47860, 47662, 47466, 47273, 47082, 46893, 46707, 46523,
    46340, 46160, 45983, 45807, 45633, 45461, 45291, 45123,
    44957, 44792, 44630, 44469, 44310, 44153, 43997, 43843,
    43690, 43539, 43390, 43242, 43096, 42951, 42807, 42665,
    42525, 42386, 42248, 42111, 41976, 41842, 41710, 41578,
    41448, 41319, 41191, 41065, 40940, 40815, 40692, 40570,
    40449, 40329, 40211, 40093, 39976, 39860, 39746, 39632,
    39519, 39407, 39297, 39187, 39078, 38970, 38862, 38756,
    38651, 38546, 38442, 38339, 38237, 38136, 38035, 37936,
    37837, 37739, 37641, 37545, 37449, 37353, 37259, 37165,
    37072, 36980, 36888, 36797, 36707, 36617, 36528, 36440,
    36352, 36265, 36179, 36093, 36008, 35923, 35839, 35756,
    35673, 35590, 35509, 35428, 35347, 35267, 35187, 35108,
    35030, 34952, 34875, 34798, 34721, 34645, 34570, 34495,
    34421, 34347, 34273, 34200, 34128, 34056, 33984, 33913,
    33842, 33772, 33702, 33633, 33564, 33495, 33427, 33359,
    33292, 33225, 33158, 33092, 33027, 32961, 32896, 32832,
    32768
};

/** @brief Bits of the root of jo_sqrt_by_products(): the root of v * 2^30, in [2^30, 2^31) */
#define JO_SQRT_PRODUCT_BITS            (15)
/** @brief The root of jo_sqrt_by_products() is less than this count of units away from the exact root */
#define JO_SQRT_PRODUCT_MARGIN          (8)

/** @brief Root of a value in [2^30, 2^32), without the division unit: sqrt(v) * 2^JO_SQRT_PRODUCT_BITS
 *  @param v Value in [2^30, 2^32)
 *  @return Root, less than JO_SQRT_PRODUCT_MARGIN units away
 *  @remarks inverse = 2^46 / sqrt(v), about 2^-15 near (table, 16 bits product). First root y = v * inverse / 2^31. Then
 *  one step of Newton's method, y + (v * 2^30 - y * y) / (2 * y), where the division by y is a product by the inverse
 */
static  __jo_force_inline unsigned int  jo_sqrt_by_products(const unsigned int v)
{
    const unsigned short                *t;
    unsigned short                      f;
    unsigned short                      fall;
    unsigned int                        inverse;
    unsigned int                        y;
    int                                 e;

    t = jo_inverse_sqrt_table + ((v >> 24) - 64);
    f = (v >> 16) & 0xFF;
    fall = (unsigned short)(t[0] - t[1]);
    inverse = (((unsigned int)t[0] << 8) - (unsigned int)fall * f) << 7;
    y = (unsigned int)(((unsigned long long)v * inverse) >> 32) << 1;
    e = (int)((v >> 2) - (unsigned int)(((unsigned long long)y * y) >> 32));
    return (y + (unsigned int)(int)(((long long)(e << 2) * (int)inverse) >> 32));
}

/** @brief The exact integer part of the root of a 64 bits value, from a root a few units away
 *  @param root Root, near
 *  @param high High word of the value
 *  @param low Low word of the value
 *  @remarks Out of the callers: rare, and its 64 bits numbers would take the registers of their short path
 */
static __attribute__((noinline)) unsigned int   jo_sqrt64_exact(unsigned int root, const unsigned int high, const unsigned int low)
{
    const unsigned long long                    square = ((unsigned long long)high << 32) | low;
    unsigned long long                          root_square;

    root_square = (unsigned long long)root * root;
    while (root_square > square)
    {
        --root;
        root_square -= ((unsigned long long)root << 1) + 1;
    }
    while (square - root_square > ((unsigned long long)root << 1))
    {
        root_square += ((unsigned long long)root << 1) + 1;
        ++root;
    }
    return (root);
}

/*
██╗   ██╗███████╗ ██████╗████████╗ ██████╗ ██████╗
██║   ██║██╔════╝██╔════╝╚══██╔══╝██╔═══██╗██╔══██╗
██║   ██║█████╗  ██║        ██║   ██║   ██║██████╔╝
╚██╗ ██╔╝██╔══╝  ██║        ██║   ██║   ██║██╔══██╗
 ╚████╔╝ ███████╗╚██████╗   ██║   ╚██████╔╝██║  ██║
  ╚═══╝  ╚══════╝ ╚═════╝   ╚═╝    ╚═════╝ ╚═╝  ╚═╝
*/

void            jo_vector_fixed_compute_bezier_point(const jo_fixed t, jo_vector_fixed p0, jo_vector_fixed p1, jo_vector_fixed p2, jo_vector_fixed p3, jo_vector_fixed *result)
{
    jo_fixed    tt = jo_fixed_mult(t, t);
    jo_fixed    u = JO_FIXED_1 - t;
    jo_fixed    uu = jo_fixed_mult(u, u);

    // first term
    jo_vector_fixed_muls(&p0, jo_fixed_mult(uu, u), result);
    // second term (3 * x: not a multiplication by the fixed number 3.0)
    jo_vector_fixed_muls(&p1, 3 * jo_fixed_mult(uu, t), &p1);
    jo_vector_fixed_add(result, &p1, result);
    // third term
    jo_vector_fixed_muls(&p2, 3 * jo_fixed_mult(u, tt), &p2);
    jo_vector_fixed_add(result, &p2, result);
    // fourth term
    jo_vector_fixed_muls(&p3, jo_fixed_mult(tt, t), &p3);
    jo_vector_fixed_add(result, &p3, result);
}

#ifdef JO_PC
jo_fixed        jo_vector_fixed_length(const jo_vector_fixed * const a)
{
    const double    x = a->x;
    const double    y = a->y;
    const double    z = a->z;

    return ((jo_fixed)__builtin_sqrt(x * x + y * y + z * z));
}
#else
/** @brief Pairs of bits between the root of a value and the root of its 32 high bits * 2^28 (see jo_sqrt64_shift()) */
# define JO_SQRT64_ROOT_PAIRS       (2)
/** @brief Pairs of bits of a word */
# define JO_SQRT64_WORD_PAIRS       (16)
/** @brief Pairs of bits between the root of a value and jo_sqrt_by_products() of its 32 high bits */
# define JO_SQRT64_PRODUCT_PAIRS    (1)

/** @brief The 32 high bits of a 64 bits value: shifted left by an even count of bits into [2^30, 2^32)
 *  @param high High word of the value
 *  @param low Low word of the value (the value is not 0)
 *  @param pairs Output: count of pairs of bits of the shift (the value was shifted by 2 * pairs - 32 bits)
 *  @remarks The root of the result * 2^28 (in [2^29, 2^30)) is the root of the value * 2^(pairs - JO_SQRT64_ROOT_PAIRS)
 */
static  __jo_force_inline unsigned int  jo_sqrt64_shift(unsigned int high, unsigned int low, unsigned int * const pairs)
{
    unsigned int                        n;

    JO_ZERO(n);
    if (high == 0)
    {
        high = low;
        JO_ZERO(low);
        n = JO_SQRT64_WORD_PAIRS;
    }
    if (high < (1u << 16))
    {
        high <<= 16;
        n += 8;
    }
    if (high < (1u << 24))
    {
        high <<= 8;
        n += 4;
    }
    if (high < (1u << 28))
    {
        high <<= 4;
        n += 2;
    }
    if (high < (1u << 30))
    {
        high <<= 2;
        n += 1;
    }
    *pairs = n;
    // (the bits of the low word that enter the high word: the high word of a product, not 4 shifts of 2 words)
    return (high | (unsigned int)(((unsigned long long)low * __jo_bits[(n & (JO_SQRT64_WORD_PAIRS - 1)) << 1]) >> 32));
}

/** @brief First root of a value shifted by jo_sqrt64_shift(): the root of v * 2^28, in [2^29, 2^30), about 2^-14 near
 *  @param v Value in [2^30, 2^32)
 */
static  __jo_force_inline unsigned int  jo_sqrt64_first_root(const unsigned int v)
{
    return (jo_sqrt_first_root(v) << 7);
}

/** @brief Sum of the squares of the 3 axis of a vector, on 64 bits (the root of this Q32 sum is the Q16 length)
 *  @param a Vector
 *  @param high Output: high word
 *  @param low Output: low word
 */
static  __jo_force_inline void          jo_vector_fixed_square(const jo_vector_fixed * const a, unsigned int * const high,
                                                               unsigned int * const low)
{
    const jo_fixed                      *axis;
    const jo_fixed                      *other;

    axis = &a->x;
    __asm__ ("mov %3, %2\n\t"
             "clrmac\n\t"
             "mac.l @%3+, @%2+\n\t"
             "mac.l @%3+, @%2+\n\t"
             "mac.l @%3+, @%2+\n\t"
             "sts mach, %0\n\t"
             "sts macl, %1"
             : "=&r" (*high), "=&r" (*low), "=&r" (other), "+r" (axis)
             : "m" (*a)
             : "mach", "macl");
}

jo_fixed        jo_vector_fixed_length(const jo_vector_fixed * const a)
{
    unsigned long long  shifted;
    unsigned int        high;
    unsigned int        low;
    unsigned int        pairs;
    unsigned int        v;
    unsigned int        root;
    unsigned int        margin;

    jo_vector_fixed_square(a, &high, &low);
    if (high == 0)
        return ((jo_fixed)jo_sqrt(low));
    // The root of the 32 high bits of the sum, by products: the root of the sum * 2^(pairs - 1)
    v = jo_sqrt64_shift(high, low, &pairs);
    root = jo_sqrt_by_products(v);
    if (pairs > JO_SQRT64_PRODUCT_PAIRS)
    {
        // The bits shifted out are the fraction of the root: far from a whole number, the integer part is exact
        margin = __jo_bits[32 + JO_SQRT64_PRODUCT_PAIRS - pairs];
        shifted = (unsigned long long)root * margin;
        root = (unsigned int)(shifted >> 32);
        margin *= JO_SQRT_PRODUCT_MARGIN;
        if ((unsigned int)shifted - margin < 0u - (margin << 1))
            return ((jo_fixed)root);
    }
    else if (pairs == 0)
        return (JO_FIXED_MAX);
    return ((jo_fixed)jo_sqrt64_exact(root, high, low));
}
#endif

#ifdef JO_PC
void            jo_vector_fixed_normalize(const jo_vector_fixed * const a, jo_vector_fixed * const result)
{
    const double    x = a->x;
    const double    y = a->y;
    const double    z = a->z;
    const double    length = __builtin_sqrt(x * x + y * y + z * z);

    if (length == 0)
    {
        result->x = 0;
        result->y = 0;
        result->z = 0;
        return;
    }
    // (each axis rounded to the nearest, as on the Saturn)
    result->x = (jo_fixed)__builtin_floor(x * JO_FIXED_1 / length + 0.5);
    result->y = (jo_fixed)__builtin_floor(y * JO_FIXED_1 / length + 0.5);
    result->z = (jo_fixed)__builtin_floor(z * JO_FIXED_1 / length + 0.5);
}
#else
/** @brief Bits of the inverse of the length in jo_vector_fixed_normalize(): 2^JO_NORMALIZE_INVERSE_BITS / root */
# define JO_NORMALIZE_INVERSE_BITS      (59)
/** @brief Bits of the first root of jo_sqrt64_first_root() */
# define JO_NORMALIZE_ROOT_BITS         (30)
/** @brief Bits dropped from the high word of axis * inverse: the product is the Q16 result * 2^(59 - 16) */
# define JO_NORMALIZE_DROPPED_BITS      (JO_NORMALIZE_INVERSE_BITS - 16 - 32)

/** @brief Added to the high word of axis * inverse: half of the dropped bits (rounding to the nearest) and 2^30, so that
 *  the sum is positive (|high word| < 2^29) and shifted without its sign */
# define JO_NORMALIZE_BIAS              ((1u << 30) + (1u << (JO_NORMALIZE_DROPPED_BITS - 1)))
/** @brief The 2^30 of JO_NORMALIZE_BIAS after the shift */
# define JO_NORMALIZE_SHIFTED_BIAS      (1u << (30 - JO_NORMALIZE_DROPPED_BITS))

_Static_assert(JO_NORMALIZE_DROPPED_BITS == 11, "jo_normalize_axes: the shifts of the assembly (8 + 2 + 1 bits)");

/** @brief The 3 axis of jo_vector_fixed_normalize(): axis / length, rounded to the nearest
 *  @param x X axis, shifted like the root of the length (output: X axis of the unit vector)
 *  @param y Y axis (same)
 *  @param z Z axis (same)
 *  @param inverse 2^JO_NORMALIZE_INVERSE_BITS / root
 *  @remarks The high word of a product is ready 6 cycles after the product starts: the shifts of an axis run while the
 *  product of the next one is computed
 */
static  __jo_force_inline void          jo_normalize_axes(jo_fixed * const x, jo_fixed * const y, jo_fixed * const z,
                                                          const jo_fixed inverse)
{
    jo_fixed                            first = *x;
    jo_fixed                            second = *y;
    jo_fixed                            third = *z;

    __asm__ ("dmuls.l %0, %3\n\t"
             "sts mach, %0\n\t"
             "dmuls.l %1, %3\n\t"
             "add %4, %0\n\t"
             "shlr8 %0\n\t"
             "shlr2 %0\n\t"
             "sts mach, %1\n\t"
             "dmuls.l %2, %3\n\t"
             "shlr %0\n\t"
             "sub %5, %0\n\t"
             "add %4, %1\n\t"
             "sts mach, %2\n\t"
             "shlr8 %1\n\t"
             "add %4, %2\n\t"
             "shlr2 %1\n\t"
             "shlr8 %2\n\t"
             "shlr %1\n\t"
             "shlr2 %2\n\t"
             "sub %5, %1\n\t"
             "shlr %2\n\t"
             "sub %5, %2"
             : "+&r" (first), "+&r" (second), "+&r" (third)
             : "r" (inverse), "r" (JO_NORMALIZE_BIAS), "r" (JO_NORMALIZE_SHIFTED_BIAS)
             : "mach", "macl", "t");
    *x = first;
    *y = second;
    *z = third;
}

void            jo_vector_fixed_normalize(const jo_vector_fixed * const a, jo_vector_fixed * const result)
{
    unsigned int    high;
    unsigned int    low;
    unsigned long long  root_square;
    unsigned int    pairs;
    unsigned int    v;
    unsigned int    root;
    jo_fixed        inverse;
    jo_fixed        x;
    jo_fixed        y;
    jo_fixed        z;

    jo_vector_fixed_square(a, &high, &low);
    if ((high | low) == 0)
    {
        result->x = 0;
        result->y = 0;
        result->z = 0;
        return;
    }
    // One division for the root and the 3 axis. With r the first root of v * 2^28 (v: the 32 high bits of the sum),
    // the step of Newton's method is (r + v * 2^28 / r) / 2: its inverse * 2^59 is r * 2^30 / (r * r / 2^30 + v / 4),
    // below 2^31. Then 3 products rounded to the nearest. The root is the length * 2^(pairs - 2): each axis is shifted
    // the same way (|axis| <= length: it fits)
    v = jo_sqrt64_shift(high, low, &pairs);
    root = jo_sqrt64_first_root(v);
    root_square = (unsigned long long)root * root;
    JO_SH2_DVSR = (int)((unsigned int)(root_square >> JO_NORMALIZE_ROOT_BITS) + (v >> 2));
    JO_SH2_DVDNTH = (int)(root >> 2);
    JO_SH2_DVDNTL = (int)(root << JO_NORMALIZE_ROOT_BITS);
    x = a->x;
    y = a->y;
    z = a->z;
    if (pairs >= JO_SQRT64_ROOT_PAIRS)
    {
        const int   scale = (int)__jo_bits[pairs - JO_SQRT64_ROOT_PAIRS];

        x *= scale;
        y *= scale;
        z *= scale;
    }
    else if (pairs != 0)
    {
        x /= 2;
        y /= 2;
        z /= 2;
    }
    else
    {
        x /= 4;
        y /= 4;
        z /= 4;
    }
    inverse = (jo_fixed)JO_SH2_QUOTIENT;
    jo_normalize_axes(&x, &y, &z, inverse);
    result->x = x;
    result->y = y;
    result->z = z;
}
#endif

jo_fixed        jo_vector_fixed_direction(const jo_pos3D_fixed * const from, const jo_pos3D_fixed * const to, jo_pos3D_fixed * const dir)
{
    const jo_fixed  dx = to->x - from->x;
    const jo_fixed  dy = to->y - from->y;
    const jo_fixed  dz = to->z - from->z;
    jo_fixed        length;

#ifdef JO_PC
    length = jo_vector_fixed_length(&(const jo_vector_fixed){.x = dx, .y = dy, .z = dz});
#else
    length = jo_int2fixed((int)jo_sqrt((unsigned int)(jo_fixed2int(dx) * jo_fixed2int(dx) + jo_fixed2int(dy) * jo_fixed2int(dy) +
                                                      jo_fixed2int(dz) * jo_fixed2int(dz))));
#endif
    if (length < JO_FIXED_1)
        return (0);
    dir->x = jo_fixed_div(dx, length);
    dir->y = jo_fixed_div(dy, length);
    dir->z = jo_fixed_div(dz, length);
    return (length);
}

void            jo_vectorf_compute_bezier_point(const float t, jo_vectorf p0, jo_vectorf p1, jo_vectorf p2, jo_vectorf p3, jo_vectorf *result)
{
    jo_vector_fixed f0;
    jo_vector_fixed f1;
    jo_vector_fixed f2;
    jo_vector_fixed f3;
    jo_vector_fixed r;

    __jo_vectorf_to_fixed(&p0, &f0);
    __jo_vectorf_to_fixed(&p1, &f1);
    __jo_vectorf_to_fixed(&p2, &f2);
    __jo_vectorf_to_fixed(&p3, &f3);
    jo_vector_fixed_compute_bezier_point(jo_float2fixed(t), f0, f1, f2, f3, &r);
    __jo_vector_fixed_to_float(&r, 0, result);
}

/*
███████╗ ██████╗ ██████╗ ████████╗
██╔════╝██╔═══██╗██╔══██╗╚══██╔══╝
███████╗██║   ██║██████╔╝   ██║
╚════██║██║▄▄ ██║██╔══██╗   ██║
███████║╚██████╔╝██║  ██║   ██║
╚══════╝ ╚══▀▀═╝ ╚═╝  ╚═╝   ╚═╝
*/

/** @brief Bits of the scale of jo_fixed_sqrt(): the root of value * 2^16 is jo_sqrt_by_products() / 2^7 */
#define JO_FIXED_SQRT_SCALE_BITS        (32 - JO_SQRT_PRODUCT_BITS + 8)
/** @brief Bits of the scale of jo_sqrt(): the root of value is jo_sqrt_by_products() / 2^15 */
#define JO_INT_SQRT_SCALE_BITS          (32 - JO_SQRT_PRODUCT_BITS)

jo_fixed                jo_fixed_sqrt(jo_fixed value)
{
    unsigned long long  product;
    unsigned int        v;
    unsigned int        scale;
    unsigned int        margin;

    if (value <= 0)
        return (value < 0 ? JO_FIXED_OVERFLOW : 0);
    v = (unsigned int)value;
    scale = jo_sqrt_normalize(&v, 1u << JO_FIXED_SQRT_SCALE_BITS);
    // The bits shifted out are the fraction of the root: far from a whole number, the integer part is exact
    product = (unsigned long long)jo_sqrt_by_products(v) * scale;
    margin = scale * JO_SQRT_PRODUCT_MARGIN;
    if ((unsigned int)product - margin < 0u - (margin << 1))
        return ((jo_fixed)(product >> 32));
    // (the root of value * 2^16)
    return ((jo_fixed)jo_sqrt64_exact((unsigned int)(product >> 32), (unsigned int)value >> 16, (unsigned int)value << 16));
}

/** @brief The mantissa of jo_fixed_log2(): from 1 to 2 on 30 bits */
# define JO_LOG2_MANTISSA_BITS  (30)
/** @brief The bits of the integer part of a jo_fixed */
# define JO_LOG2_FIXED_BITS     (16)

jo_fixed                jo_fixed_log2(const jo_fixed value)
{
    unsigned long long  m;
    unsigned int        msb;
    jo_fixed            result;
    jo_fixed            bit;

    if (value <= 0)
        return (JO_FIXED_MIN);
    msb = jo_highest_bit((unsigned int)value);
    result = ((jo_fixed)msb - JO_LOG2_FIXED_BITS) * JO_FIXED_1;
    m = (unsigned long long)(unsigned int)value * __jo_bits[JO_LOG2_MANTISSA_BITS - msb];
    // (the mantissa squared: each time it reaches 2, a bit of the fraction)
    for (bit = JO_FIXED_1 >> 1; bit > 0; bit >>= 1)
    {
        m = (m * m) >> JO_LOG2_MANTISSA_BITS;
        if (m >= (2ULL << JO_LOG2_MANTISSA_BITS))
        {
            m >>= 1;
            result += bit;
        }
    }
    return (result);
}

unsigned int        jo_sqrt(unsigned int value)
{
    unsigned long long  product;
    unsigned int        v;
    unsigned int        scale;
    unsigned int        margin;

    if (value == 0)
        return (0);
    v = value;
    scale = jo_sqrt_normalize(&v, 1u << JO_INT_SQRT_SCALE_BITS);
    // (as in jo_fixed_sqrt())
    product = (unsigned long long)jo_sqrt_by_products(v) * scale;
    margin = scale * JO_SQRT_PRODUCT_MARGIN;
    if ((unsigned int)product - margin < 0u - (margin << 1))
        return ((unsigned int)(product >> 32));
    return (jo_sqrt64_exact((unsigned int)(product >> 32), 0, value));
}

/** @brief Rows and columns of the rotation and scale part of a matrix */
#define JO_MATRIX_AFFINE_SIZE   (3)

void                    jo_matrix_mul_affine(const jo_matrix * const a, const jo_matrix * const b, jo_matrix * const result)
{
    int                 i;
    int                 j;

    // result->m[i][j] = sum of a->m[k][j] * b->m[i][k]: a row of b by the columns of a
    for (i = 0; i < JO_MATRIX_AFFINE_SIZE; ++i)
    {
        __jo_matrix_row3(a, b->m[i], result->m[i]);
        result->m[i][JO_MATRIX_AFFINE_SIZE] = 0;
    }
    __jo_matrix_row3(a, b->m[JO_MATRIX_AFFINE_SIZE], result->m[JO_MATRIX_AFFINE_SIZE]);
    for (j = 0; j < JO_MATRIX_AFFINE_SIZE; ++j)
        result->m[JO_MATRIX_AFFINE_SIZE][j] += a->m[JO_MATRIX_AFFINE_SIZE][j];
    result->m[JO_MATRIX_AFFINE_SIZE][JO_MATRIX_AFFINE_SIZE] = JO_FIXED_1;
}

void                    jo_matrix_mul(const jo_matrix * const a, const jo_matrix * const b, jo_matrix * const result)
{
    int                 i;

    if ((a->m03 | a->m13 | a->m23 | b->m03 | b->m13 | b->m23) == 0 && a->m33 == JO_FIXED_1 && b->m33 == JO_FIXED_1)
    {
        jo_matrix_mul_affine(a, b, result);
        return;
    }
    // result->m[i][j] = sum of a->m[k][j] * b->m[i][k]: a row of b by the columns of a
    for (i = 0; i < 4; ++i)
        __jo_matrix_row4(a, b->m[i], result->m[i]);
}

/*
██╗███╗   ██╗██╗   ██╗███████╗██████╗ ███████╗███████╗    ███████╗ ██████╗ ██████╗ ████████╗
██║████╗  ██║██║   ██║██╔════╝██╔══██╗██╔════╝██╔════╝    ██╔════╝██╔═══██╗██╔══██╗╚══██╔══╝
██║██╔██╗ ██║██║   ██║█████╗  ██████╔╝███████╗█████╗      ███████╗██║   ██║██████╔╝   ██║
██║██║╚██╗██║╚██╗ ██╔╝██╔══╝  ██╔══██╗╚════██║██╔══╝      ╚════██║██║▄▄ ██║██╔══██╗   ██║
██║██║ ╚████║ ╚████╔╝ ███████╗██║  ██║███████║███████╗    ███████║╚██████╔╝██║  ██║   ██║
╚═╝╚═╝  ╚═══╝  ╚═══╝  ╚══════╝╚═╝  ╚═╝╚══════╝╚══════╝    ╚══════╝ ╚══▀▀═╝ ╚═╝  ╚═╝   ╚═╝
AKA RECIPROCAL SQUARE ROOT
*/

jo_fixed        jo_fixed_rsqrt(jo_fixed value)
{
    unsigned int    root;

    // (0 or negative: the largest value)
    if (value <= 0)
        return (JO_FIXED_MAX);
    // 1 / sqrt(value) = 2^32 / root (root = sqrt(value) in Q16.16, 256 at least: the quotient fits), rounded to the nearest:
    // a 64 / 32 bits division of the hardware unit. The table and the 3 steps of Newton's method of before shifted by a
    // variable count of bits (___ashrsi3, ___ashlsi3 of libgcc: loops) and were up to 0.5 % off (2^-16: 16785446 for
    // 16777216)
    root = (unsigned int)jo_fixed_sqrt(value);
    JO_SH2_DVSR = (int)root;
    JO_SH2_DVDNTH = 1;
    JO_SH2_DVDNTL = (int)(root >> 1);
    return ((jo_fixed)JO_SH2_QUOTIENT);
}

/*
** Wikipedia implementation : https://en.wikipedia.org/wiki/Fast_inverse_square_root
*/
#ifdef JO_PC
float               jo_rsqrt(float value)
{
    return (value < __FLT_MIN__ ? __FLT_MAX__ : (float)(1.0 / __builtin_sqrt(value)));
}
#else
float               jo_rsqrt(float value)
{
    unsigned int    bits;
    int             exponent;
    jo_fixed        m;

    bits = __jo_float_bits(value);
    // (0 or negative: the largest float)
    if ((bits & 0x7F800000u) == 0 || (bits & 0x80000000u))
        return (__jo_float_from_bits(0x7F7FFFFFu));
    // (value = m x 2^exponent with m from 1 to 2 (Q16); an odd exponent: m from 2 to 4, the root of 2^exponent is then
    // 2^(exponent / 2). 1 / sqrt(m) in fixed numbers (about 17 bits of precision), the power of 2 put back)
    exponent = (int)((bits >> 23) & 0xFF) - 127;
    m = (jo_fixed)(((bits & 0x7FFFFFu) | 0x800000u) >> 7);
    if (exponent & 1)
    {
        m += m;
        --exponent;
    }
    return (__jo_float_scale2(jo_fixed2float(jo_fixed_div(JO_FIXED_1, jo_fixed_sqrt(m))), -exponent / 2));
}
#endif

/*
** The vectors and the matrices of floats: converted to fixed numbers, computed with them (see math.h)
*/

void jo_vectorf_add(const jo_vectorf * const a, const jo_vectorf * const b, jo_vectorf * const result)
{
    result->x = jo_fixed2float(jo_float2fixed(a->x) + jo_float2fixed(b->x));
    result->y = jo_fixed2float(jo_float2fixed(a->y) + jo_float2fixed(b->y));
    result->z = jo_fixed2float(jo_float2fixed(a->z) + jo_float2fixed(b->z));
}

void jo_vectorf_adds(const jo_vectorf * const a, const float s, jo_vectorf * const result)
{
    jo_fixed    fs;

    fs = jo_float2fixed(s);
    result->x = jo_fixed2float(jo_float2fixed(a->x) + fs);
    result->y = jo_fixed2float(jo_float2fixed(a->y) + fs);
    result->z = jo_fixed2float(jo_float2fixed(a->z) + fs);
}

void jo_vectorf_sub(const jo_vectorf * const a, const jo_vectorf * const b, jo_vectorf * const result)
{
    result->x = jo_fixed2float(jo_float2fixed(a->x) - jo_float2fixed(b->x));
    result->y = jo_fixed2float(jo_float2fixed(a->y) - jo_float2fixed(b->y));
    result->z = jo_fixed2float(jo_float2fixed(a->z) - jo_float2fixed(b->z));
}

void jo_vectorf_subs(const jo_vectorf * const a, const float s, jo_vectorf * const result)
{
    jo_fixed    fs;

    fs = jo_float2fixed(s);
    result->x = jo_fixed2float(jo_float2fixed(a->x) - fs);
    result->y = jo_fixed2float(jo_float2fixed(a->y) - fs);
    result->z = jo_fixed2float(jo_float2fixed(a->z) - fs);
}

void jo_vectorf_mul(const jo_vectorf * const a, const jo_vectorf * const b, jo_vectorf * const result)
{
    result->x = jo_fixed2float(jo_fixed_mult(jo_float2fixed(a->x), jo_float2fixed(b->x)));
    result->y = jo_fixed2float(jo_fixed_mult(jo_float2fixed(a->y), jo_float2fixed(b->y)));
    result->z = jo_fixed2float(jo_fixed_mult(jo_float2fixed(a->z), jo_float2fixed(b->z)));
}

void jo_vectorf_muls(const jo_vectorf * const a, const float s, jo_vectorf * const result)
{
    jo_fixed    fs;

    fs = jo_float2fixed(s);
    result->x = jo_fixed2float(jo_fixed_mult(jo_float2fixed(a->x), fs));
    result->y = jo_fixed2float(jo_fixed_mult(jo_float2fixed(a->y), fs));
    result->z = jo_fixed2float(jo_fixed_mult(jo_float2fixed(a->z), fs));
}

void jo_vectorf_div(const jo_vectorf * const a, const jo_vectorf * const b, jo_vectorf * const result)
{
    result->x = jo_fixed2float(__jo_fixed_div_or_max(jo_float2fixed(a->x), jo_float2fixed(b->x)));
    result->y = jo_fixed2float(__jo_fixed_div_or_max(jo_float2fixed(a->y), jo_float2fixed(b->y)));
    result->z = jo_fixed2float(__jo_fixed_div_or_max(jo_float2fixed(a->z), jo_float2fixed(b->z)));
}

void jo_vectorf_divs(const jo_vectorf * const a, const float s, jo_vectorf * const result)
{
    jo_fixed    fs;

    fs = jo_float2fixed(s);
    result->x = jo_fixed2float(__jo_fixed_div_or_max(jo_float2fixed(a->x), fs));
    result->y = jo_fixed2float(__jo_fixed_div_or_max(jo_float2fixed(a->y), fs));
    result->z = jo_fixed2float(__jo_fixed_div_or_max(jo_float2fixed(a->z), fs));
}

#ifdef JO_PC
float  jo_vectorf_length(const jo_vectorf * const a)
{
    return ((float)__builtin_sqrt((double)a->x * a->x + (double)a->y * a->y + (double)a->z * a->z));
}

float  jo_vectorf_dot(const jo_vectorf * const a, const jo_vectorf * const b)
{
    return ((float)((double)a->x * b->x + (double)a->y * b->y + (double)a->z * b->z));
}

void jo_vectorf_normalize(const jo_vectorf * const a, jo_vectorf * const result)
{
    const double    length = __builtin_sqrt((double)a->x * a->x + (double)a->y * a->y + (double)a->z * a->z);
    const double    by = length > 0 ? 1 / length : 0;

    *result = (jo_vectorf){.x = (float)(a->x * by), .y = (float)(a->y * by), .z = (float)(a->z * by)};
}
#else
float  jo_vectorf_length(const jo_vectorf * const a)
{
    jo_vector_fixed     f;
    int                 shift;

    // (the largest axis between 2^13 and 2^14: the length fits in a jo_fixed, then the power of 2 given back)
    shift = __jo_floats_to_fixed_scaled(&a->x, &f.x, 3, 13);
    return (__jo_float_scale2(jo_fixed2float(jo_vector_fixed_length(&f)), -shift));
}

float  jo_vectorf_dot(const jo_vectorf * const a, const jo_vectorf * const b)
{
    jo_vector_fixed     fa;
    jo_vector_fixed     fb;
    int                 shift;

    // (each vector between 2^6 and 2^7: the sum of the products fits in a jo_fixed)
    shift = __jo_floats_to_fixed_scaled(&a->x, &fa.x, 3, 6);
    shift += __jo_floats_to_fixed_scaled(&b->x, &fb.x, 3, 6);
    return (__jo_float_scale2(jo_fixed2float(jo_vector_fixed_dot(&fa, &fb)), -shift));
}

void jo_vectorf_normalize(const jo_vectorf * const a, jo_vectorf * const result)
{
    jo_vector_fixed     f;

    // (0, 0, 0 stays 0, 0, 0)
    __jo_floats_to_fixed_scaled(&a->x, &f.x, 3, 13);
    jo_vector_fixed_normalize(&f, &f);
    __jo_vector_fixed_to_float(&f, 0, result);
}
#endif

void jo_vectorf_proj(const jo_vectorf * const v, const jo_vectorf * const onto, jo_vectorf * const result)
{
    jo_vector_fixed     fv;
    jo_vector_fixed     fo;
    jo_fixed            k;
    int                 shift;

    // (onto x (v . onto) / (onto . onto): with v x 2^sv and onto x 2^so, the factor is k x 2^(sv - so), the result
    // x 2^sv)
    shift = __jo_floats_to_fixed_scaled(&v->x, &fv.x, 3, 6);
    __jo_floats_to_fixed_scaled(&onto->x, &fo.x, 3, 6);
    k = __jo_fixed_div_or_max(jo_vector_fixed_dot(&fv, &fo), jo_vector_fixed_dot(&fo, &fo));
    jo_vector_fixed_muls(&fo, k, &fo);
    __jo_vector_fixed_to_float(&fo, -shift, result);
}

void jo_vectorf_cross(const jo_vectorf * const a, const jo_vectorf * const b, jo_vectorf * const result)
{
    jo_vector_fixed     fa;
    jo_vector_fixed     fb;
    jo_vector_fixed     fr;
    int                 shift;

    // (each vector between 2^5 and 2^6: the products fit in a jo_fixed)
    shift = __jo_floats_to_fixed_scaled(&a->x, &fa.x, 3, 5);
    shift += __jo_floats_to_fixed_scaled(&b->x, &fb.x, 3, 5);
    jo_vector_fixed_cross(&fa, &fb, &fr);
    __jo_vector_fixed_to_float(&fr, -shift, result);
}

float jo_vectorf_angle_between_radf(const jo_vectorf * const a, const jo_vectorf * const b)
{
    jo_vector_fixed     fa;
    jo_vector_fixed     fb;
    jo_vector_fixed     cross;
    jo_angle            angle;

    __jo_floats_to_fixed_scaled(&a->x, &fa.x, 3, 13);
    __jo_floats_to_fixed_scaled(&b->x, &fb.x, 3, 13);
    jo_vector_fixed_normalize(&fa, &fa);
    jo_vector_fixed_normalize(&fb, &fb);
    // (a vector 0, 0, 0: 0, as before)
    if ((fa.x | fa.y | fa.z) == 0 || (fb.x | fb.y | fb.z) == 0)
        return (0.0f);
    // atan2(|a x b|, a . b): exact for parallel and opposite vectors (the cross product is 0: 0 and PI), precise
    // everywhere. The acos of the dot product lost the angles near 0 and PI: a dot product 1 / 65536 below 1 is 0.0055
    // radian
    jo_vector_fixed_cross(&fa, &fb, &cross);
    angle = jo_atan2_fixed(jo_vector_fixed_length(&cross), jo_vector_fixed_dot(&fa, &fb));
    // (0 to 32768: PI; atan2(0, -1) is -32768, the same angle)
    return (jo_fixed2float((jo_fixed)(((long long)(unsigned short)angle * JO_FIXED_PI_2) >> 16)));
}

void   jo_matrixf_mul(const jo_matrixf * const a, const jo_matrixf * const b, jo_matrixf * const result)
{
    jo_matrix                   fa;
    jo_matrix                   fb;
    jo_matrix                   fr;

    __jo_matrixf_to_fixed(a, &fa);
    __jo_matrixf_to_fixed(b, &fb);
    jo_matrix_mul(&fa, &fb, &fr);
    __jo_matrix_to_float(&fr, result);
}

void   jo_matrixf_rotation(const float angle_in_rad, const jo_vectorf * const axis, jo_matrixf * const result)
{
    jo_vector_fixed             n;
    jo_matrix                   r;
    jo_fixed                    c;
    jo_fixed                    s;
    jo_fixed                    a;

    __jo_floats_to_fixed_scaled(&axis->x, &n.x, 3, 13);
    jo_vector_fixed_normalize(&n, &n);
    jo_sincos_angle(jo_fixed_rad2ANGLE(jo_float2fixed(angle_in_rad)), &s, &c);
    a = JO_FIXED_1 - c;
    jo_matrix_identity(&r);
    r.m00 = c + jo_fixed_mult(jo_fixed_mult(n.x, n.x), a);
    r.m10 = jo_fixed_mult(jo_fixed_mult(n.x, n.y), a) - jo_fixed_mult(n.z, s);
    r.m20 = jo_fixed_mult(jo_fixed_mult(n.x, n.z), a) + jo_fixed_mult(n.y, s);
    r.m01 = jo_fixed_mult(jo_fixed_mult(n.y, n.x), a) + jo_fixed_mult(n.z, s);
    r.m11 = c + jo_fixed_mult(jo_fixed_mult(n.y, n.y), a);
    r.m21 = jo_fixed_mult(jo_fixed_mult(n.y, n.z), a) - jo_fixed_mult(n.x, s);
    r.m02 = jo_fixed_mult(jo_fixed_mult(n.z, n.x), a) - jo_fixed_mult(n.y, s);
    r.m12 = jo_fixed_mult(jo_fixed_mult(n.z, n.y), a) + jo_fixed_mult(n.x, s);
    r.m22 = c + jo_fixed_mult(jo_fixed_mult(n.z, n.z), a);
    __jo_matrix_to_float(&r, result);
}

void jo_matrixf_ortho(const float left, const float right, const float bottom, const float top,
                                                   const float back, const float front, jo_matrixf * const result)
{
    jo_matrix                   m;
    jo_fixed                    l;
    jo_fixed                    r;
    jo_fixed                    b;
    jo_fixed                    t;
    jo_fixed                    k;
    jo_fixed                    f;

    l = jo_float2fixed(left);
    r = jo_float2fixed(right);
    b = jo_float2fixed(bottom);
    t = jo_float2fixed(top);
    k = jo_float2fixed(back);
    f = jo_float2fixed(front);
    jo_matrix_identity(&m);
    m.m00 = __jo_fixed_div_or_max(2 * JO_FIXED_1, r - l);
    m.m11 = __jo_fixed_div_or_max(2 * JO_FIXED_1, t - b);
    m.m22 = __jo_fixed_div_or_max(2 * JO_FIXED_1, k - f);
    m.m30 = -__jo_fixed_div_or_max(r + l, r - l);
    m.m31 = -__jo_fixed_div_or_max(t + b, t - b);
    m.m32 = -__jo_fixed_div_or_max(k + f, k - f);
    __jo_matrix_to_float(&m, result);
}

void jo_matrixf_perspective(const float vertical_field_of_view_in_deg, const float aspect_ratio,
                                                    const float near_view_distance, const float far_view_distance, jo_matrixf * const result)
{
    jo_matrix                   m;
    jo_fixed                    n;
    jo_fixed                    f;

    n = jo_float2fixed(near_view_distance);
    f = jo_float2fixed(far_view_distance);
    jo_matrix_identity(&m);
    m.m11 = __jo_fixed_div_or_max(JO_FIXED_1, jo_tan_angle((jo_angle)(jo_DEGtoANG(vertical_field_of_view_in_deg) / 2)));
    m.m00 = __jo_fixed_div_or_max(m.m11, jo_float2fixed(aspect_ratio));
    m.m22 = __jo_fixed_div_or_max(f + n, n - f);
    // (2 far near on 64 bits (Q32), divided by near - far (Q16): a 64 / 32 bits division of the hardware unit, not
    // ___divdi3 of libgcc. The quotient must fit in a jo_fixed, as before)
    if (n == f)
        m.m32 = JO_FIXED_MIN;
    else
    {
        long long               numerator;

        numerator = (long long)f * n * 2;
        JO_SH2_DVSR = n - f;
        JO_SH2_DVDNTH = (int)(numerator >> 32);
        JO_SH2_DVDNTL = (int)numerator;
        m.m32 = (jo_fixed)JO_SH2_QUOTIENT;
    }
    m.m23 = -JO_FIXED_1;
    m.m33 = 0;
    __jo_matrix_to_float(&m, result);
}

void   jo_matrixf_look_at(const jo_vectorf * const from, const jo_vectorf * const to,
                                                     const jo_vectorf * const up, jo_matrixf * const result)
{
    jo_matrix                   m;
    jo_vector_fixed             ff;
    jo_vector_fixed             fu;
    jo_vector_fixed             tmp;
    jo_vector_fixed             x;
    jo_vector_fixed             y;
    jo_vector_fixed             z;

    __jo_vectorf_to_fixed(from, &ff);
    __jo_vectorf_to_fixed(to, &tmp);
    // (only the direction of up matters: normalized first, any size)
    __jo_floats_to_fixed_scaled(&up->x, &fu.x, 3, 13);
    jo_vector_fixed_normalize(&fu, &fu);
    jo_vector_fixed_sub(&tmp, &ff, &tmp);
    jo_vector_fixed_normalize(&tmp, &tmp);
    z.x = -tmp.x;
    z.y = -tmp.y;
    z.z = -tmp.z;
    jo_vector_fixed_cross(&fu, &z, &tmp);
    jo_vector_fixed_normalize(&tmp, &x);
    jo_vector_fixed_cross(&z, &x, &y);
    jo_matrix_identity(&m);
    m.m00 = x.x;
    m.m10 = x.y;
    m.m20 = x.z;
    m.m30 = -jo_vector_fixed_dot(&ff, &x);
    m.m01 = y.x;
    m.m11 = y.y;
    m.m21 = y.z;
    m.m31 = -jo_vector_fixed_dot(&ff, &y);
    m.m02 = z.x;
    m.m12 = z.y;
    m.m22 = z.z;
    m.m32 = -jo_vector_fixed_dot(&ff, &z);
    __jo_matrix_to_float(&m, result);
}

void jo_matrixf_invert_affine(const jo_matrixf * const matrix, jo_matrixf * const result)
{
    jo_matrix                   a;
    jo_matrix                   r;
    jo_fixed                    c00;
    jo_fixed                    c10;
    jo_fixed                    c20;
    jo_fixed                    c01;
    jo_fixed                    c11;
    jo_fixed                    c21;
    jo_fixed                    c02;
    jo_fixed                    c12;
    jo_fixed                    c22;
    jo_fixed                    det;
    jo_fixed                    size;
    int                         i;

    __jo_matrixf_to_fixed(matrix, &a);
    c00 = jo_fixed_mult(a.m11, a.m22) - jo_fixed_mult(a.m12, a.m21);
    c10 = -(jo_fixed_mult(a.m01, a.m22) - jo_fixed_mult(a.m02, a.m21));
    c20 = jo_fixed_mult(a.m01, a.m12) - jo_fixed_mult(a.m02, a.m11);
    det = jo_fixed_mult(a.m00, c00) + jo_fixed_mult(a.m10, c10) + jo_fixed_mult(a.m20, c20);
    size = 0;
    for (i = 0; i < 3; ++i)
    {
        size = JO_MAX(size, JO_ABS(a.m[i][0]));
        size = JO_MAX(size, JO_ABS(a.m[i][1]));
        size = JO_MAX(size, JO_ABS(a.m[i][2]));
    }
    jo_matrix_identity(&r);
    // (singular: the determinant under 0.00001 x the cube of the largest value of the 3 x 3 part, as before: the identity)
    size = JO_MIN(size, 256 * JO_FIXED_1);
    if (size == 0 || (long long)JO_ABS(det) * 100000 < (((((long long)size * size) >> 16) * size) >> 16))
    {
        __jo_matrix_to_float(&r, result);
        return;
    }
    c01 = -(jo_fixed_mult(a.m10, a.m22) - jo_fixed_mult(a.m12, a.m20));
    c11 = jo_fixed_mult(a.m00, a.m22) - jo_fixed_mult(a.m02, a.m20);
    c21 = -(jo_fixed_mult(a.m00, a.m12) - jo_fixed_mult(a.m02, a.m10));
    c02 = jo_fixed_mult(a.m10, a.m21) - jo_fixed_mult(a.m11, a.m20);
    c12 = -(jo_fixed_mult(a.m00, a.m21) - jo_fixed_mult(a.m01, a.m20));
    c22 = jo_fixed_mult(a.m00, a.m11) - jo_fixed_mult(a.m01, a.m10);
    r.m00 = jo_fixed_div(c00, det);
    r.m10 = jo_fixed_div(c01, det);
    r.m20 = jo_fixed_div(c02, det);
    r.m01 = jo_fixed_div(c10, det);
    r.m11 = jo_fixed_div(c11, det);
    r.m21 = jo_fixed_div(c12, det);
    r.m02 = jo_fixed_div(c20, det);
    r.m12 = jo_fixed_div(c21, det);
    r.m22 = jo_fixed_div(c22, det);
    r.m30 = -(jo_fixed_mult(r.m00, a.m30) + jo_fixed_mult(r.m10, a.m31) + jo_fixed_mult(r.m20, a.m32));
    r.m31 = -(jo_fixed_mult(r.m01, a.m30) + jo_fixed_mult(r.m11, a.m31) + jo_fixed_mult(r.m21, a.m32));
    r.m32 = -(jo_fixed_mult(r.m02, a.m30) + jo_fixed_mult(r.m12, a.m31) + jo_fixed_mult(r.m22, a.m32));
    __jo_matrix_to_float(&r, result);
}

void jo_matrixf_mul_pos(const jo_matrixf * const matrix, const jo_vectorf * const position,
                                                     jo_vectorf * const result)
{
    jo_matrix                   m;
    jo_vector_fixed             p;
    jo_vector_fixed             r;
    jo_fixed                    w;

    __jo_matrixf_to_fixed(matrix, &m);
    __jo_vectorf_to_fixed(position, &p);
    w = jo_fixed_mult(m.m03, p.x) + jo_fixed_mult(m.m13, p.y) + jo_fixed_mult(m.m23, p.z) + m.m33;
    r.x = jo_fixed_mult(m.m00, p.x) + jo_fixed_mult(m.m10, p.y) + jo_fixed_mult(m.m20, p.z) + m.m30;
    r.y = jo_fixed_mult(m.m01, p.x) + jo_fixed_mult(m.m11, p.y) + jo_fixed_mult(m.m21, p.z) + m.m31;
    r.z = jo_fixed_mult(m.m02, p.x) + jo_fixed_mult(m.m12, p.y) + jo_fixed_mult(m.m22, p.z) + m.m32;
    if (w != 0 && w != JO_FIXED_1)
    {
        r.x = jo_fixed_div(r.x, w);
        r.y = jo_fixed_div(r.y, w);
        r.z = jo_fixed_div(r.z, w);
    }
    __jo_vector_fixed_to_float(&r, 0, result);
}

void jo_matrixf_mul_dir(const jo_matrixf * const matrix, const jo_vectorf * const direction,
                                                     jo_vectorf * const result)
{
    jo_matrix                   m;
    jo_vector_fixed             p;
    jo_vector_fixed             r;
    jo_fixed                    w;

    __jo_matrixf_to_fixed(matrix, &m);
    __jo_vectorf_to_fixed(direction, &p);
    w = jo_fixed_mult(m.m03, p.x) + jo_fixed_mult(m.m13, p.y) + jo_fixed_mult(m.m23, p.z);
    r.x = jo_fixed_mult(m.m00, p.x) + jo_fixed_mult(m.m10, p.y) + jo_fixed_mult(m.m20, p.z);
    r.y = jo_fixed_mult(m.m01, p.x) + jo_fixed_mult(m.m11, p.y) + jo_fixed_mult(m.m21, p.z);
    r.z = jo_fixed_mult(m.m02, p.x) + jo_fixed_mult(m.m12, p.y) + jo_fixed_mult(m.m22, p.z);
    if (w != 0 && w != JO_FIXED_1)
    {
        r.x = jo_fixed_div(r.x, w);
        r.y = jo_fixed_div(r.y, w);
        r.z = jo_fixed_div(r.z, w);
    }
    __jo_vector_fixed_to_float(&r, 0, result);
}

/*
** END OF FILE
*/
