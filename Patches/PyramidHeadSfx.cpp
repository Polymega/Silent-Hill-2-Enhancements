/**
* Copyright (C) 2026 Murugo
*
* This software is  provided 'as-is', without any express  or implied  warranty. In no event will the
* authors be held liable for any damages arising from the use of this software.
* Permission  is granted  to anyone  to use  this software  for  any  purpose,  including  commercial
* applications, and to alter it and redistribute it freely, subject to the following restrictions:
*
*   1. The origin of this software must not be misrepresented; you must not claim that you  wrote the
*      original  software. If you use this  software  in a product, an  acknowledgment in the product
*      documentation would be appreciated but is not required.
*   2. Altered source versions must  be plainly  marked as such, and  must not be  misrepresented  as
*      being the original software.
*   3. This notice may not be removed or altered from any source distribution.
*/

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include "Patches.h"
#include "Common\Settings.h"
#include "Common\Utils.h"
#include "Logging\Logging.h"
#include "SfxPatch.h"

// Variables for ASM
void* jmpScrapeSfxReturnAddr = nullptr;
void* jmpFootstepSfxReturnAddr = nullptr;

int(*shPlaySoundDirNoStatus)(int sound_index, float volume, float* pos) = nullptr;

bool ExtraSfxActive = false;
bool DisableExtraSfx = false;

bool EnableGreatKnifeScrapeSfx(DWORD* enData)
{
    const DWORD* scp = (DWORD*)*(enData + 8);
    const float yPos = *(float*)(scp + 8);

    if (GetRoomID() != R_APT_W_STAIRCASE_N || yPos <= -1000.0f)
    {
        if (ExtraSfxActive)
        {
            ExtraSfxActive = false;
            CopyAddrRangeToSFXMap(/*dstMapIndex=*/323, /*srcAddrIndex=*/322, /*count=*/6);
        }
    }
    else
    {
        if (DisableExtraSfx)
        {
            return false;
        }
        else if (!ExtraSfxActive)
        {
            ExtraSfxActive = true;
            if (!CopyAddrRangeToSFXMap(/*dstMapIndex=*/323, /*srcAddrIndex=*/417, /*count=*/6))
            {
                // Silence while PH is underwater if extra SFX are unavailable.
                DisableExtraSfx = true;
                return false;
            }
        }
    }
    return true;
}

__declspec(naked) void __stdcall ScrapeSfxASM()
{
    __asm
    {
        push esi
        call EnableGreatKnifeScrapeSfx
        add esp, 0x04
        test al, al
        jnz ExitASM
        pop edi
        ret

    ExitASM:
        fld dword ptr ds : [esi + 0x90]
        jmp jmpScrapeSfxReturnAddr
    }
}

bool EnableFootstepSfx(DWORD* enData, DWORD lastFrame)
{
    if (GetRoomID() != R_APT_W_STAIRCASE_N) return false;

    // Check walk animation only
    if (*((BYTE*)(enData) + 0x09) != 1) return false;

    const DWORD* scp = (DWORD*)*(enData + 8);
    const float yPos = *(float*)(scp + 8);
    if (yPos <= -1500.0f || yPos > -600.0f)
    {
        return false;
    }

    DWORD curFrame = *(enData + 5);
    if (curFrame < lastFrame) {
        curFrame += 0x11940;
    }
    const DWORD frameFootL = static_cast<DWORD>(PyramidHeadSfxFootL);
    const DWORD frameFootR = static_cast<DWORD>(PyramidHeadSfxFootR);
    return (lastFrame < frameFootL && curFrame >= frameFootL) || (lastFrame < frameFootR && curFrame >= frameFootR);
}

__declspec(naked) void __stdcall FootstepSfxASM()
{
    __asm
    {
        add esp, 0x04
        push edi
        push esi
        call EnableFootstepSfx
        add esp, 0x08
        test al, al
        jz ExitASM

        mov eax, dword ptr ds : [esi + 0x20]
        add eax, 0x1C
        push eax
        push 0x3F800000
        push 0x4978
        mov eax, dword ptr ds : [shPlaySoundDirNoStatus]
        call eax
        add esp, 0x0C

    ExitASM:
        mov ax, word ptr ds : [esi + 0x0C]
        jmp jmpFootstepSfxReturnAddr
    }
}

// Silences knife scraping SFX and plays water footstep SFX when Pyramid Head enters the water in the
// apartments stairwell.
void PatchPyramidHeadSfx()
{
    constexpr BYTE SearchBytes[]{ 0x83, 0xC4, 0x04, 0x66, 0x85, 0xC0, 0xB9, 0xC0, 0x12, 0x00, 0x00 };
    const DWORD FootstepSfxInjectAddr = SearchAndGetAddresses(0x004BEEA8, 0x004BF158, 0x004BEA18, SearchBytes, sizeof(SearchBytes), -0x04, __FUNCTION__);
    if (!FootstepSfxInjectAddr)
    {
        Logging::Log() << __FUNCTION__ << " Error: failed to find pointer address!";
        return;
    }
    const DWORD ScrapeSfxInjectAddr = FootstepSfxInjectAddr + 0x83;
    jmpScrapeSfxReturnAddr = (void*)(ScrapeSfxInjectAddr + 0x06);
    jmpFootstepSfxReturnAddr = (void*)(FootstepSfxInjectAddr + 0x07);

    shPlaySoundDirNoStatus = (int(*)(int, float, float*))((BYTE*)(FootstepSfxInjectAddr + 0x80) + *(DWORD*)(FootstepSfxInjectAddr + 0x7C));

    Logging::Log() << "Patching Pyramid Head SFX...";
    WriteJMPtoMemory((BYTE*)ScrapeSfxInjectAddr, *ScrapeSfxASM, 0x06);
    WriteJMPtoMemory((BYTE*)FootstepSfxInjectAddr, *FootstepSfxASM, 0x07);
}
