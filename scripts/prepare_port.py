"""Create a build-only copy of the pinned native port with reviewed adaptations.

Never changes third_party/ or the ROM. Keep changes here small and checked;
an upstream source change must fail loudly instead of applying fuzzy edits.
"""
import argparse
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]

def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Upstream drift: expected one occurrence of {old[:100]!r}")
    return text.replace(old, new)

def patch_cmake(text):
    text = replace_once(text, "set(DECOMP_VERSION eur)", '''set(MKDS_REGION "usa" CACHE STRING "Game region: usa or eur")
if(NOT MKDS_REGION MATCHES "^(usa|eur)$")
    message(FATAL_ERROR "MKDS_REGION must be usa or eur")
endif()
set(DECOMP_VERSION ${MKDS_REGION})
string(TOUPPER "${MKDS_REGION}" MKDS_REGION_UPPER)''')
    if text.count("version_EUR") != 2:
        raise ValueError("Upstream region definition count changed")
    return text.replace("version_EUR", "version_${MKDS_REGION_UPPER}")

def patch_rom_loader(text):
    start = text.index('bool hapi_save_write(const void *data, uint32_t size) {')
    end = text.index('\n}', start) + 2
    text = text[:start] + '''bool hapi_save_write(const void *data, uint32_t size) {
    extern bool zybo_save_atomic(const char *, const void *, uint32_t);
    return zybo_save_atomic(s_save_path, data, size);
}''' + text[end:]
    text = replace_once(text, '    fstat(fd, &st);', '''    if (fstat(fd, &st) != 0 || st.st_size < 0x4000 ||
        (uint64_t) st.st_size > UINT32_MAX) {
        port_log("rom: cannot stat %s or unsupported file size", path);
        close(fd);
        return false;
    }''')
    text = replace_once(text, '#include "hostapi.h"', '''#include "hostapi.h"

#if defined(version_USA) && !defined(version_EUR)
#define PORT_ROM_CODE "AMCE"
#define PORT_ROM_REGION "USA"
#elif defined(version_EUR) && !defined(version_USA)
#define PORT_ROM_CODE "AMCP"
#define PORT_ROM_REGION "Europe"
#else
#error "Select exactly one native game region"
#endif''')
    text = replace_once(text, 'memcmp(s_rom + 0x0c, "AMCP", 4)', 'memcmp(s_rom + 0x0c, PORT_ROM_CODE, 4)')
    text = replace_once(text,
        'port_log("rom: game code %.4s, expected AMCP (Mario Kart DS, Europe)", (const char *) s_rom + 0x0c);',
        'port_log("rom: game code %.4s, expected %s (Mario Kart DS, %s)", (const char *) s_rom + 0x0c, PORT_ROM_CODE, PORT_ROM_REGION);')
    return text

def patch_c11_labels(text):
    # Clang 14 requires a statement after a label. Later compilers accept the
    # C23 form at block end; an empty statement preserves the control flow.
    for ordinal in ("First", "Second", "Third", "Fourth"):
        text = replace_once(text, f"skip{ordinal}KartFlip:\n", f"skip{ordinal}KartFlip: ;\n")
    return text

def patch_headless_renderer(text):
    # Keep upstream 2D composition and capture behavior; replace only the 3D hook.
    return replace_once(text, '#include "gpu2d.h"', '''#include "gpu2d.h"
#ifdef ZYBO_ENABLE_RASTERIX
#include "zybo_rasterix.h"
#define soft3d_render zybo_render_3d
#endif''')


def patch_race_probe(text):
    return replace_once(text, '    UpdateKarts();', '''#ifdef ZYBO_GAME_TESTS
    extern void zybo_test_race_tick(void);
    zybo_test_race_tick();
#endif
    UpdateKarts();''')


def patch_item_probe(text):
    return replace_once(text, '    startFunc = gItemInUseStartTable[useKind];', '''#ifdef ZYBO_GAME_TESTS
    extern void zybo_test_item_use(unsigned kart, int kind);
    zybo_test_item_use(itemInUse->mKartIndex, itemInfoIndex);
#endif
    startFunc = gItemInUseStartTable[useKind];''')

def patch_gpu2d(text):
    text = replace_once(text, '''    Line line;
    memset(line.bg, 0, sizeof(line.bg));
    memset(line.obj, 0, sizeof(line.obj));
    memset(line.obj_prio, 4, sizeof(line.obj_prio));
    memset(line.obj_window, 0, sizeof(line.obj_window));''', '''    Line line;
    const int width = 256 + 2 * e->margin;
    for (unsigned bg = 0; bg < 4; ++bg) memset(line.bg[bg], 0, width * sizeof(line.bg[bg][0]));
    memset(line.obj, 0, width * sizeof(line.obj[0]));
    memset(line.obj_prio, 4, (size_t)width);
    memset(line.obj_window, 0, (size_t)width);''')
    text = replace_once(text, '    windows(e, y, &line, mask);\n    int width = 256 + 2 * e->margin;',
                        '    windows(e, y, &line, mask);')
    text = replace_once(text, '''        for (int bx = 0; bx < bw; bx++) {
            int x = ox + bx;
            if (x < -e->margin || x >= 256 + e->margin) continue;
            int lx = x + e->margin;''', '''        int bx0 = ox < -e->margin ? -e->margin - ox : 0;
        int bx1 = ox + bw > 256 + e->margin ? 256 + e->margin - ox : bw;
        for (int bx = bx0; bx < bx1; bx++) {
            int x = ox + bx;
            int lx = x + e->margin;
            if (mode != 2 && prio > line->obj_prio[lx]) continue;''')
    text = replace_once(text, '''    for (int i = 0; i < width; i++) {
        mask[i] = winout & 0x3f;
    }''', '    memset(mask, winout & 0x3f, (size_t) width);')
    text = replace_once(text, '''        for (int i = 0; i < width; i++) {
            // Beyond the DS screen: as its edge columns (254 on the right: a window ending at 255 covers it).
            int x = i - e->margin;
            x = x < 0 ? 0 : x > 254 ? 254 : x;
            bool in_x = x1 <= x2 ? (x >= x1 && x < x2) : (x >= x1 || x < x2);
            if (in_x) mask[i] = (winin >> (w * 8)) & 0x3f;
        }''', '''        // First column whose clamped DS coordinate reaches each boundary.
        int left = x1 == 0 ? 0 : x1 == 255 ? width : e->margin + x1;
        int right = x2 == 0 ? 0 : x2 == 255 ? width : e->margin + x2;
        int value = (winin >> (w * 8)) & 0x3f;
        if (x1 <= x2) {
            memset(mask + left, value, (size_t)(right - left));
        } else {
            memset(mask + left, value, (size_t)(width - left));
            memset(mask, value, (size_t)right);
        }''')
    text = replace_once(text, '''    // Race HUD in widescreen: a band that crosses the whole DS screen on this line (the goal screen's checkered''', '''    // At native width, a tile row is contiguous within its 16 KiB VRAM page.
    // Resolve map entry, row and palette once per tile, not once per texel.
    if (!e->margin) {
        for (unsigned x = 0; x < 256;) {
            uint32_t sx = (x + hofs) & (w - 1);
            unsigned tx0 = sx & 7, run = 8 - tx0;
            if (run > 256 - x) run = 256 - x;
            uint32_t block = (sx >= 256 ? 1 : 0) + (sy >= 256 ? (w == 512 ? 2 : 1) : 0);
            uint32_t map_addr = screen_base + block * 0x800 + ((sy & 255) / 8) * 64 + ((sx & 255) / 8) * 2;
            uint16_t entry = rd16(e->map, e->f->vram, e->bg_region, map_addr);
            unsigned ty = sy & 7;
            if (entry & 0x800) ty = 7 - ty;
            unsigned row_bytes = c256 ? 8 : 4;
            const uint8_t *row = vram_ptr(e->map, e->f->vram, e->bg_region,
                char_base + (entry & 0x3ff) * row_bytes * 8 + ty * row_bytes);
            if (row) {
                const uint16_t *palette = e->pal + (c256 ? 0 : (entry >> 12) * 16);
                if (ext) palette = (const uint16_t *)vram_ptr(e->map, e->f->vram, e->bgext_region,
                    ext_slot * 0x2000 + (entry >> 12) * 512);
                for (unsigned k = 0; k < run; ++k) {
                    unsigned tx = entry & 0x400 ? 7 - tx0 - k : tx0 + k;
                    uint8_t idx = c256 ? row[tx] : (row[tx / 2] >> ((tx & 1) * 4)) & 15;
                    if (idx) out[x + k] = (palette ? palette[idx] & 0x7fff : 0) | 0x8000;
                }
            }
            x += run;
        }
        return;
    }
    // Race HUD in widescreen: a band that crosses the whole DS screen on this line (the goal screen's checkered''')
    text = replace_once(text, '#include "port.h"', '''#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "port.h"
#include <stdio.h>
#include <time.h>''')
    text = replace_once(text, 'static void capture_done_in_process(void) {', '''static _Thread_local int g2d_profile = -1;
static _Thread_local uint64_t g2d_start, g2d_frames, g2d_bg, g2d_obj, g2d_window, g2d_merge;
static uint64_t g2d_tick(void) {
    if (g2d_profile < 0) g2d_profile = getenv("MKDS_PROFILE_2D") != NULL;
    if (!g2d_profile) return 0;
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + ts.tv_nsec;
}
static void g2d_mark(uint64_t *previous, uint64_t *total) {
    if (!*previous) return;
    uint64_t now = g2d_tick(); *total += now - *previous; *previous = now;
}
static void g2d_report(const FrameSnapshot *f, int engine) {
    if (!g2d_profile) return;
    uint64_t now = g2d_tick();
    if (!g2d_start) g2d_start = now;
    ++g2d_frames;
    if (now - g2d_start < 1000000000ull) return;
    double ms = 1e6 * g2d_frames;
    fprintf(stderr, "gpu2d_profile frames=%llu scene=%u engine=%d bg_ms=%.3f obj_ms=%.3f window_ms=%.3f merge_ms=%.3f\\n",
            (unsigned long long)g2d_frames, f->scene, engine, g2d_bg/ms, g2d_obj/ms, g2d_window/ms, g2d_merge/ms);
    g2d_start = now; g2d_frames = g2d_bg = g2d_obj = g2d_window = g2d_merge = 0;
}

static void capture_done_in_process(void) {''')
    text = replace_once(text, '    Line line;\n', '    uint64_t profile_step = g2d_tick();\n    Line line;\n')
    text = replace_once(text, '    (void) mode;\n', '    g2d_mark(&profile_step, &g2d_bg);\n    (void) mode;\n')
    text = replace_once(text, '    uint8_t mask[GPU2D_MAX_W];', '    g2d_mark(&profile_step, &g2d_obj);\n    uint8_t mask[GPU2D_MAX_W];')
    text = replace_once(text, '    windows(e, y, &line, mask);', '    windows(e, y, &line, mask);\n    g2d_mark(&profile_step, &g2d_window);')
    text = replace_once(text, '            out[x] = up;\n        }\n        return;',
                        '            out[x] = up;\n        }\n        g2d_mark(&profile_step, &g2d_merge);\n        return;')
    text = replace_once(text, '        out[x] = c;\n    }\n}',
                        '        out[x] = c;\n    }\n    g2d_mark(&profile_step, &g2d_merge);\n}')
    render_b = '    render_engine(f, &map, false, NULL, a_on_top ? bottom : top, NULL, a_on_top ? 0 : top_margin, GPU2D_KEEP_ALL);'
    text = replace_once(text, render_b, render_b + '\n    g2d_report(f, -1);')
    # The race's 3D screen commonly has only BG0 and sprites, with no blend
    # targets. Resolve those two sources directly, retaining window masking,
    # OBJ priority ties and transparent 3D pixels. Other modes stay generic.
    text = replace_once(text, '    if (layer3d == GPU2D_SPLIT && bg0_3d) {', '''    if (!e->margin && e->keep == GPU2D_KEEP_ALL && bg0_3d &&
        layer3d && layer3d != GPU2D_SPLIT && (e->dispcnt & 0xf00) == 0x100 &&
        !(bldcnt & 0x3fc0)) {
        const uint32_t *three = layer3d + y * 256;
        for (unsigned x = 0; x < 256; ++x) {
            const bool obj = (mask[x] & 0x10) && (line.obj[x] & 0x8000);
            const uint32_t pixel = three[x];
            if ((mask[x] & 1) && (pixel >> 24) && (!obj || line.obj_prio[x] > prio[0]))
                out[x] = pixel | 0xff000000u;
            else
                out[x] = obj ? rgb555_to_888(line.obj[x]) : backdrop;
        }
        g2d_mark(&profile_step, &g2d_merge);
        return;
    }

    if (layer3d == GPU2D_SPLIT && bg0_3d) {''')
    # Layer priorities/enables are constant across a scanline. Sort once for
    # each OBJ priority instead of searching 4x4 backgrounds at every pixel.
    # OBJ wins ties; lower-numbered BGs win ties with other backgrounds.
    text = replace_once(text, '    if (layer3d == GPU2D_SPLIT && bg0_3d) {', '''    uint8_t order[5][5], order_count[5] = {0};
    for (unsigned obj = 0; obj <= 4; ++obj) {
        for (unsigned p = 0; p < 4; ++p) {
            if (obj == p) order[obj][order_count[obj]++] = LAYER_OBJ;
            for (unsigned bg = 0; bg < 4; ++bg) {
                if (prio[bg] == p && (e->dispcnt & (0x100u << bg)))
                    order[obj][order_count[obj]++] = (uint8_t) bg;
            }
        }
    }

    if (layer3d == GPU2D_SPLIT && bg0_3d) {''')
    for limit, indent, end in (
        (3, '            ', '            int i3 ='),
        (2, '        ', '        uint32_t c = color[0];'),
    ):
        start = f'{indent}for (uint32_t p = 0; p < 4 && found < {limit}; p++) {{'
        if text.count(start) != 1:
            raise ValueError('Upstream drift in 2D layer search')
        begin = text.index(start)
        finish = text.index(end, begin)
        old = text[begin:finish]
        new = replace_once(old, start, f'''{indent}unsigned obj = line.obj_prio[x];
{indent}for (unsigned k = 0; k < order_count[obj] && found < {limit}; ++k) {{
{indent}    int bg = order[obj][k];
{indent}    if (!(mask[x] & (1u << bg))) continue;''')
        obj_start = indent + '    if (line.obj_prio[x] == p && (mask[x] & 0x10) && (line.obj[x] & 0x8000)) {'
        new = replace_once(new, obj_start, indent + '    if (bg == LAYER_OBJ) {\n' +
                           indent + '        if (!(line.obj[x] & 0x8000)) continue;')
        if limit == 2:
            new = replace_once(new, indent + '        if (found == 2) break;\n', '')
        bg_start = f'''{indent}    }}
{indent}    for (int bg = 0; bg < 4 && found < {limit}; bg++) {{
{indent}        if (prio[bg] != p || !(mask[x] & (1u << bg)) || !(e->dispcnt & (0x100u << bg))) continue;
'''
        new = replace_once(new, bg_start, f'{indent}        continue;\n{indent}    }}\n')
        # Preserve the original 3D-alpha/transparency handling inside the loop.
        tail = f'{indent}    }}\n{indent}}}\n'
        if not new.endswith(tail):
            raise ValueError('Upstream drift at end of 2D layer search')
        new = new[:-len(tail)] + indent + '}\n'
        body_start = new.index(indent + '        if (bg == 0')
        body_end = len(new) - len(indent + '}\n')
        new = new[:body_start] + ''.join(line[4:] for line in new[body_start:body_end].splitlines(True)) + new[body_end:]
        text = text[:begin] + new + text[finish:]
    # Once an opaque top layer is known, a second layer is needed only for
    # blending. Brightness/darkness and ordinary opaque pixels use the first.
    first_layer = '''                    if (found == 1 && (!(bldcnt & 0x3f00) ||
                        !((top[0] == LAYER_OBJ && line.obj_alpha[x] != 0xff) ||
                          (top[0] == 0 && bg0_3d && alpha3d < 31) ||
                          ((mask[x] & 0x20) && (bldcnt & (1u << top[0])) && effect == 1)))) break;
'''
    begin = text.index('        // Find the two topmost layers.')
    finish = text.index('        uint32_t c = color[0];', begin)
    search = text[begin:finish]
    if search.count('                found++;\n') != 3:
        raise ValueError('Upstream drift in 2D first-layer optimization')
    search = search.replace('                found++;\n', '                found++;\n' + first_layer)
    text = text[:begin] + search + text[finish:]
    text += '''
// Native-width engines may run concurrently. Only engine A touches the static
// capture buffer and live VRAM; the widescreen static edge caches are unused.
void zybo_gpu2d_render_engine(const FrameSnapshot *f, bool engine_a, const uint32_t *layer3d, uint32_t *out) {
    VramMap map;
    vram_map_build(&map, f->vramcnt);
    render_engine(f, &map, engine_a, engine_a ? layer3d : NULL, out, NULL, 0, GPU2D_KEEP_ALL);
    g2d_report(f, engine_a ? 0 : 1);
}
'''
    return text


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "build/prepared/mkds-android")
    args = parser.parse_args()
    source = ROOT / "third_party/mkds-android"
    destination = args.output.resolve()
    if destination == source.resolve() or source.resolve() in destination.parents:
        raise SystemExit("Refusing to modify the pinned upstream checkout")
    # Patch in memory first so upstream drift is reported before writing.
    modified = {
        "port/CMakeLists.txt": patch_cmake((source / "port/CMakeLists.txt").read_text()),
        "port/platform/hostside/hostapi_impl.c": patch_rom_loader((source / "port/platform/hostside/hostapi_impl.c").read_text()),
        "decomp/src/Main/Kart/kart_participant_record.c": patch_c11_labels((source / "decomp/src/Main/Kart/kart_participant_record.c").read_text()),
        "port/host/render.c": patch_headless_renderer((source / "port/host/render.c").read_text()),
        "decomp/src/Main/Race/race.c": patch_race_probe((source / "decomp/src/Main/Race/race.c").read_text()),
        "decomp/src/Main/Item/item_in_use.c": patch_item_probe((source / "decomp/src/Main/Item/item_in_use.c").read_text()),
        "port/platform/gpu2d.c": patch_gpu2d((source / "port/platform/gpu2d.c").read_text()),
    }
    for name in ("port", "decomp", "tools"):
        shutil.copytree(source / name, destination / name, dirs_exist_ok=True,
                        ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    for path, content in modified.items():
        (destination / path).write_text(content, newline="\n")
    print(f"Prepared region-selectable port at {destination}")

if __name__ == "__main__":
    main()
