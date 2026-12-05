; masm.inc - helpers so NASM produces the same bytes as the original assembler (MASM).
;
; MASM encodes "op reg, reg" with the reg field as the destination (opcodes 02/03, 0A/0B,
; ... 8A/8B). NASM uses the other direction (00/01, 08/09, ... 88/89). The *_r macros write
; the MASM form:   or_r ax, ax  ->  0B C0
;
; RELOC n marks the word n bytes back from here as a segment fixup for the EXE header.
; RELOC_TABLE, at the end of the source, writes them all out for tools/build.py.

%define R16_ax 0
%define R16_cx 1
%define R16_dx 2
%define R16_bx 3
%define R16_sp 4
%define R16_bp 5
%define R16_si 6
%define R16_di 7
%define R8_al 0
%define R8_cl 1
%define R8_dl 2
%define R8_bl 3
%define R8_ah 4
%define R8_ch 5
%define R8_dh 6
%define R8_bh 7

%macro _rr 3
  %ifdef R16_%2
        db (%1) | 3, 0xC0 | (R16_%2 << 3) | R16_%3
  %else
        db (%1) | 2, 0xC0 | (R8_%2 << 3) | R8_%3
  %endif
%endmacro

%macro add_r 2
        _rr 0x00, %1, %2
%endmacro
%macro or_r 2
        _rr 0x08, %1, %2
%endmacro
%macro adc_r 2
        _rr 0x10, %1, %2
%endmacro
%macro sbb_r 2
        _rr 0x18, %1, %2
%endmacro
%macro and_r 2
        _rr 0x20, %1, %2
%endmacro
%macro sub_r 2
        _rr 0x28, %1, %2
%endmacro
%macro xor_r 2
        _rr 0x30, %1, %2
%endmacro
%macro cmp_r 2
        _rr 0x38, %1, %2
%endmacro
%macro mov_r 2
        _rr 0x88, %1, %2
%endmacro

%assign __nreloc 0
%macro RELOC 1
  __reloc_%[__nreloc] equ $ - (%1)
  %xdefine __relseg_%[__nreloc] CURSEG
  %assign __nreloc __nreloc + 1
%endmacro

%macro RELOC_TABLE 0
        db "RELOCS"
        dw __nreloc
  %assign __i 0
  %rep __nreloc
        dw __reloc_%[__i], __relseg_%[__i]
    %assign __i __i + 1
  %endrep
%endmacro

; xchg reg, reg with the first register in the reg field (86/87 /r)
%macro xchg_r 2
  %ifdef R16_%1
        db 0x87, 0xC0 | (R16_%1 << 3) | R16_%2
  %else
        db 0x86, 0xC0 | (R8_%1 << 3) | R8_%2
  %endif
%endmacro
