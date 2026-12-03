#define _GNU_SOURCE
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

static pid_t game;
static unsigned char *elf;
static size_t size;
static uint32_t bias;
static const void *region(size_t off, size_t len) {
    return off <= size && len <= size - off ? elf + off : NULL;
}
static uint32_t symbol(const char *name) {
    const Elf32_Ehdr *h = (const void *)elf;
    const Elf32_Shdr *s = region(h->e_shoff, h->e_shnum * sizeof(*s));
    if (!s || h->e_shentsize != sizeof(*s)) return 0;
    for (int i = 0; i < h->e_shnum; ++i) {
        if ((s[i].sh_type != SHT_SYMTAB && s[i].sh_type != SHT_DYNSYM) ||
            s[i].sh_link >= h->e_shnum || s[i].sh_entsize != sizeof(Elf32_Sym)) continue;
        const Elf32_Shdr *str = &s[s[i].sh_link];
        const char *names = region(str->sh_offset, str->sh_size);
        const Elf32_Sym *syms = region(s[i].sh_offset, s[i].sh_size);
        if (!names || !syms) continue;
        for (unsigned j = 0; j < s[i].sh_size / sizeof(*syms); ++j) {
            const Elf32_Sym *sym = syms+j;
            if (sym->st_shndx && sym->st_name < str->sh_size &&
                strlen(name)+1 <= str->sh_size - sym->st_name &&
                !memcmp(names + sym->st_name, name, strlen(name)+1))
                return bias + sym->st_value;
        }
    }
    return 0;
}
static int sample(uint32_t addr, void *out, size_t n) {
    if (!addr) return 0;
    struct iovec dst = {out, n}, src = {(void *)(uintptr_t)addr, n};
    if (process_vm_readv(game, &dst, 1, &src, 1, 0) == (ssize_t)n) return 1;
    perror("reading game state");
    return 0;
}
static int field(const unsigned char *bytes, size_t width) {
    int value = 0;
    memcpy(&value, bytes, width);
    return value;
}
int main(int argc, char **argv) {
    if (argc != 2 || (game = atoi(argv[1])) <= 1) return 1;
    char path[80], target[256] = {0};
    snprintf(path,sizeof(path),"/proc/%d/exe",game);
    if (readlink(path, target, sizeof(target)-1) <= 0 ||
        strcmp(target,"/opt/zybo-mkds/mkds-zybo")) { puts("Expected the paused mkds-zybo game."); return 1; }
    int fd = open(path,O_RDONLY);
    struct stat st;
    if (fd < 0 || fstat(fd,&st) || st.st_size < (off_t)sizeof(Elf32_Ehdr)) return 1;
    size = st.st_size;
    elf = mmap(NULL,size,PROT_READ,MAP_PRIVATE,fd,0);
    if (elf == MAP_FAILED) return 1;
    const Elf32_Ehdr *h = (const void *)elf;
    if (memcmp(h->e_ident,ELFMAG,SELFMAG) || h->e_machine != EM_ARM ||
        h->e_ident[EI_CLASS] != ELFCLASS32) return 1;
    snprintf(path,sizeof(path),"/proc/%d/auxv",game);
    FILE *aux = fopen(path,"rb");
    if (!aux) { perror(path); return 1; }
    Elf32_auxv_t a;
    int found = 0;
    while (fread(&a,sizeof(a),1,aux) == 1) {
        if (a.a_type == AT_ENTRY) { bias=a.a_un.a_val-h->e_entry; found=1; break; }
    }
    fclose(aux);
    if (!found) return 1;
    short scenes[3];
    if (sample(symbol("gSceneNumbers"),scenes,sizeof(scenes)))
        printf("Scenes previous=%d current=%d requested=%d\n",scenes[0],scenes[1],scenes[2]);
    else puts("Scene symbol unavailable");
    uint32_t ptr=0;
    unsigned char bytes[64];
    if (sample(symbol("gLogoScene"),&ptr,4)) {
        if (!ptr) puts("Logo scene inactive");
        else if (sample(ptr,bytes,60))
            printf("Logo state=%d state_frames=%d backup_frames=%d text_frames=%d\n",
                   field(bytes+0x26,2),field(bytes+0x1c,4),field(bytes+0x30,4),field(bytes+0x34,4));
    }
    if (sample(symbol("gBackupBuffers"), &ptr, 4) && ptr && sample(ptr,bytes,48))
        printf("Save busy=%u read_status=%d failed_blocks=%04x\n",
               bytes[0x28],field(bytes+0x2c,4),field(bytes+0x2a,2));
    // The port maps the two emulated display engines into the game process.
    for (int i=0;i<2;++i) {
        uint32_t base=0x04000000u+0x1000u*i, control;
        uint16_t bright,blend;
        if (sample(base,&control,4) && sample(base+0x6c,&bright,2) && sample(base+0x50,&blend,2))
            printf("Engine %c display=%08x brightness=%04x blend=%04x\n",'A'+i,control,bright,blend);
    }
    return 0;
}
