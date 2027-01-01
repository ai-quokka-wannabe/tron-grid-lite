/*
    Copyright (C) 2026 The AiQuokkaWannabe Authors <https://github.com/ai-quokka-wannabe/tron-grid-lite>

    This program is free software: you can redistribute it and/or modify it under the terms of
    the GNU General Public License as published by the Free Software Foundation, either version
    3 of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
    without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
    See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along with this program.
    If not, see <https://www.gnu.org/licenses/>.
*/

/* A Program that leaves its actuators unused. Run it with --watch tgl_watcher. */
#define TGL_PROGRAM_IMPLEMENTATION
#include <tgl/tgl_program_abi.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

struct TglProgram {
    uint64_t count;
    uint64_t first_tick;
    uint64_t last_tick;
    float light;
    double energy;
};

static void libraryInit(const TglLibraryInfo* info) TGL_NOEXCEPT
{
    (void)info;
}

static TglProgram* programRez(const TglCreatureDesc* desc, TglRenderModel* model) TGL_NOEXCEPT
{
    (void)model;
    if ((desc->eye_count == 0u) || (desc->ear_count == 0u)) {
        return NULL;
    }
    return (TglProgram*)calloc(1u, sizeof(TglProgram));
}

static void programTick(TglProgram* program, const TglSenses* senses, TglActions* actions) TGL_NOEXCEPT
{
    (void)actions;
    /* Both views belong to this world tick. Copy the readings while the views are borrowed. */
    const TglEyeView* eye = &senses->eyes[0];
    const TglEarView* ear = &senses->ears[0];
    if (program->count == 0u) {
        program->first_tick = senses->tick;
    }
    ++program->count;
    program->last_tick = senses->tick;
    program->light = eye->samples[0];
    program->energy = 0.0;
    for (uint32_t band = 0u; band < ear->band_count; ++band) {
        for (uint32_t bin = 0u; bin < ear->bin_count; ++bin) {
            program->energy += ear->energy[band * ear->bin_count + bin];
        }
    }
}

static void programDerez(TglProgram* program) TGL_NOEXCEPT
{
    /* Leave printing until derez so the Program never waits for output during a tick. */
    if (program->count != 0u) {
        printf("Watched %" PRIu64 " tick%s from %" PRIu64 ". At tick %" PRIu64 " the first eye read %.6g and the first ear received %.6g.\n", program->count,
            (program->count == 1u) ? "" : "s", program->first_tick, program->last_tick, (double)program->light, program->energy);
    }
    free(program);
}

static void libraryShutdown(void) TGL_NOEXCEPT
{
}

TGL_PROGRAM_EXPORT const TglProgramVTable* tglGetProgramVTable(uint32_t abi_version) TGL_NOEXCEPT
{
    static const TglProgramVTable TABLE = {TGL_PROGRAM_VTABLE_HEADER, libraryInit, programRez, programTick, programDerez, libraryShutdown};
    return (abi_version == TGL_ABI_VERSION) ? &TABLE : NULL;
}
