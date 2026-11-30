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
    }
    for name in ("port", "decomp", "tools"):
        shutil.copytree(source / name, destination / name, dirs_exist_ok=True,
                        ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    for path, content in modified.items():
        (destination / path).write_text(content, newline="\n")
    print(f"Prepared region-selectable port at {destination}")

if __name__ == "__main__":
    main()
