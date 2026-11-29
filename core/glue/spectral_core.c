/*
 * Spectral's emulator core built as one unit for Furry5ZX. The core expects Spectral's desktop
 * program around it (windows, dialogs, mouse, sound device); this file supplies just enough of
 * that, then offers the small interface in core.h.
 *
 * Copyright (C) 2026 RedHotBallBag
 * Parts follow src/app.c of Spectral (r-lyeh), public domain.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "shim.h"
#include "../core.h"

#include "../spectral/emu.h"
#include "../spectral/zx.h"

/* ------------------------------------------------------------ interface */

bool browser = false; /* Spectral's game browser is never open here */

static void (*g_log)(char const *line);

void
core_init(char const *tmp_dir, void (*log)(char const *line))
{
    g_log = log;
    snprintf(g_core_tmp, sizeof(g_core_tmp), "%s", tmp_dir);
    mkdir(g_core_tmp, 0777);
    canvas = tigrBitmap(CORE_W, CORE_H);
    ZX_RF = 0;
    ZX_CRT = 0;
    ZX_MOUSE = 0;
    ZX_ULAPLUS = 1;
    ZX_AY = 1;
    ZX_FASTTAPE = 1;
    ZX_AUTOLOAD = 1;
    ZX_RUNAHEAD = 0;
    ZX_PALETTE = 0;
    memset(ZX_JOYSTICKS, 0, sizeof(ZX_JOYSTICKS));
    core_reset(48);
}

void
core_reset(int model)
{
    ZX = model;
    ZX_PENTAGON = 0;
    boot(ZX, 0);
    g_audio_count = 0;
}

int core_model(void) { return ZX; }

int
core_load(char const *path, int model)
{
    int rc = load(path, model);
    if (rc == 1 && model) { /* a snapshot only works on the machine it was saved from */
        int own = guess_v2(path);
        rc = load(path, own ? own : 48);
    }
    if (rc == 3 && ZX < 210) /* a +3 disk is no use to a machine without a drive */
        rc = load(path, 300);
    g_audio_count = 0;
    return rc;
}

void
core_frame(struct core_input const *in)
{
    static int const joy_bits[CJ_COUNT] = {2, 4, 1, 256}; /* kempston, sinclair 1, cursor, QAOPM */
    static byte counter;

    ZXKeyboardClear();
    ZXJoysticksClear();
    for (int k = 0; k < CK_COUNT; k++)
        if (in->keys & CK_BIT(k))
            ZXKey(k);
    if (in->extended_key >= 0 && core_basic_mode()) {
        WRITE8(0x5C41, 1); /* MODE: E cursor */
        ZXKey(ZX_SYMB);
        ZXKey(in->extended_key);
    }
    if (in->joy) {
        ZX_JOYSTICKS[1] = joy_bits[in->joy_type];
        ZXJoysticks(1, !!(in->joy & CJ_UP), !!(in->joy & CJ_DOWN), !!(in->joy & CJ_LEFT), !!(in->joy & CJ_RIGHT),
                    !!(in->joy & CJ_FIRE));
    }

    rom_patch_klmode(PC(cpu));
    if (!((++counter) & 15))
        ZXFlashFlag ^= 1;
    do_audio = 1;
    frame(1, 1);
}

uint32_t const *core_pixels(void) { return (uint32_t const *)canvas->pix; }

size_t
core_audio_take(float *lr, size_t max)
{
    size_t n = g_audio_count < max ? g_audio_count : max;
    memcpy(lr, g_audio, n * 2 * sizeof(float));
    memmove(g_audio, g_audio + n * 2, (g_audio_count - n) * 2 * sizeof(float));
    g_audio_count -= n;
    return n;
}

bool core_tape_inserted(void) { return tape_inserted(); }
bool core_tape_playing(void) { return tape_inserted() && tape_playing(); }

bool
core_tape_loading(void)
{
    /* the ROM loader runs at 0x05xx; custom loaders read the tape port often */
    return core_tape_playing() && ((PC(cpu) & 0xFF00) == 0x0500 || tape_hz > 40);
}

void
core_tape_toggle(void)
{
    if (!tape_inserted())
        return;
    if (tape_playing())
        tape_stop();
    else
        tape_play(1);
}

void
core_classic_loading(bool on)
{
    ZX_FLASHLOAD = !on;
    ZX_FASTTAPE = !on;
}

/* our header, then Spectral's own state format */
struct state_header {
    char magic[4];
    uint32_t version;
    int32_t flash;     /* the tape position is a flash-load offset */
    int32_t playing;
    int64_t position;
    /* the processor exactly as it was, part-way through an instruction, and the clocks */
    z80_t cpu;
    uint64_t pins, ticks, ts;
};

static bool
state_write(FILE *f)
{
    struct state_header h = {.magic = {'F', '5', 'Z', 'X'}, .version = 1};
    h.flash = ZX_FLASHLOAD && TAP_sof;
    h.position = h.flash ? (int64_t)(TAP_pof - TAP_sof) : (int64_t)voc_pos;
    h.playing = mic_on;
    h.cpu = cpu;
    h.pins = pins;
    h.ticks = ticks;
    h.ts = TS;
    return fwrite(&h, sizeof(h), 1, f) == 1 && export_state(f) != 0;
}

static bool
state_read(FILE *f)
{
    struct state_header h;
    if (fread(&h, sizeof(h), 1, f) != 1 || memcmp(h.magic, "F5ZX", 4) || h.version != 1 || !import_state(f, KEEP_MEDIA))
        return false;
    if (h.flash) {
        if (TAP_sof && h.position >= 0 && h.position <= TAP_eof - TAP_sof)
            TAP_pof = TAP_sof + h.position;
    } else if (h.position >= 0 && h.position < voc_len) {
        voc_pos = (int)h.position;
    }
    mic_on = h.playing;
    cpu = h.cpu;
    pins = h.pins;
    ticks = h.ticks;
    TS = h.ts;
    g_audio_count = 0;
    return true;
}

bool
core_state_save(char const *path)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return false;
    bool ok = state_write(f);
    ok = !fclose(f) && ok;
    if (!ok)
        remove(path);
    return ok;
}

bool
core_state_load(char const *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    /* a state is the header and some 330 KB: refuse a short one before it touches the machine */
    bool ok = !fseek(f, 0, SEEK_END) && ftell(f) > 20 * 0x4000 && !fseek(f, 0, SEEK_SET) && state_read(f);
    fclose(f);
    return ok;
}

size_t
core_snapshot_save(void *buffer, size_t size)
{
    core_mem.at = buffer;
    core_mem.size = size;
    core_mem.used = 0;
    return state_write(CORE_MEM_FILE) ? core_mem.used : 0;
}

bool
core_snapshot_load(void const *buffer, size_t length)
{
    if (length <= 20 * 0x4000)
        return false;
    core_mem.at = (unsigned char *)buffer; /* only read */
    core_mem.size = length;
    core_mem.used = 0;
    return state_read(CORE_MEM_FILE);
}

uint8_t
core_peek_bank(int bank, uint16_t address)
{
    return bank >= 8 || ZX < 128 ? READ8(address) : RAM_BANK(bank)[address & 0x3fff];
}

void
core_poke(int bank, uint16_t address, uint8_t value)
{
    if (bank >= 8 || ZX < 128) {
        if (address >= 0x4000) /* never into ROM */
            WRITE8(address, value);
    } else if (bank >= 0) {
        RAM_BANK(bank)[address & 0x3fff] = value;
    }
}

bool core_basic_mode(void) { return PC(cpu) < 0x4000 && is_basic_mode(); }
uint8_t core_peek(uint16_t address) { return READ8(address); }
