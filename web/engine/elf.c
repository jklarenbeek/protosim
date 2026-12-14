/* The catalog contains compact ELF32 firmware. Load program segments
   including EEPROM, fuses and lock bytes, without a host libelf. The
   ordinary AVR backend validates every destination before copying. */
#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim_elf.h"

int __wrap_elf_read_firmware(const char *file, elf_firmware_t *fw) {
  FILE *in = fopen(file, "rb");
  if (!in) return -1;
  Elf32_Ehdr h;
  int result = -1;
  if (fread(&h, sizeof h, 1, in) != 1 || memcmp(h.e_ident, ELFMAG, SELFMAG) ||
      h.e_ident[EI_CLASS] != ELFCLASS32 || h.e_ident[EI_DATA] != ELFDATA2LSB ||
      h.e_machine != EM_AVR || h.e_phentsize != sizeof(Elf32_Phdr) ||
      h.e_phnum > 32 || h.e_phoff > 1048576) goto done;

  fw_chunk_t **tail = &fw->chunks;
  for (int k = 0; k < h.e_phnum; k++) {
    Elf32_Phdr p;
    if (fseek(in, h.e_phoff + sizeof p * k, SEEK_SET) || fread(&p, sizeof p, 1, in) != 1) goto done;
    if (p.p_type != PT_LOAD || !p.p_filesz || p.p_paddr >= AVR_SEGMENT_OFFSET_LAST) continue;
    if (p.p_filesz > p.p_memsz || p.p_memsz > 262144 || p.p_offset > 1048576) goto done;
    fw_chunk_t *c = calloc(1, sizeof *c + p.p_filesz);
    if (!c) goto done;
    c->type = UNKNOWN;
    c->addr = p.p_paddr;
    c->size = p.p_filesz;
    c->fill_size = p.p_memsz;
    if (fseek(in, p.p_offset, SEEK_SET) || fread(c->data, 1, p.p_filesz, in) != p.p_filesz) {
      free(c);
      goto done;
    }
    *tail = c;
    tail = &c->next;
  }
  result = fw->chunks ? 0 : -1;
done:
  fclose(in);
  return result;
}
