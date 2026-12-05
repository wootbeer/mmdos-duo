"""What the tools know about each game."""
GAMES = {
    'mm1': {
        'title': 'Mega Man (1990, Hi-Tech Expressions) - MM.EXE',
        'exe': 'MM.EXE', 'asm': 'MM.ASM',
        'sha1': '6681f504f208a59bfd29af5eb97c43abfb9d71bd',
        # name, paragraph, end (linear), has code
        'segments': [('data', 0x0000, 0xFFA0, False), ('code', 0x0FFA, 0x15400, True),
                     ('buf1540', 0x1540, 0x1FC00, False), ('buf1fc0', 0x1FC0, 0x2FB00, False),
                     ('buf2fb0', 0x2FB0, 0x33B00, False)],
        'entries': [('code', 0x5254)],
        # EXE header: entry, stack, memory, EXEPACK stub header size, image bytes before padding
        'exe_hdr': dict(cs=0x0FFA, ip=0x5254, ss=0x33B0, sp=0x0800, minalloc=0x7F, maxalloc=0x2F58,
                        hdr_len=18, true_len=0x33B00),
    },
    'mm3': {
        'title': 'Mega Man 3: The Robots are Revolting (1992, Hi-Tech Expressions) - MM3.EXE',
        'exe': 'MM3.EXE', 'asm': 'MM3.ASM',
        'sha1': 'b3e8eab6c477a9e3466039e4742ed5103e0d8b44',
        'segments': [('code', 0x0000, 0xD8A0, True)],
        'entries': [('code', 0xD5B3)],
        'exe_hdr': dict(cs=0x0000, ip=0xD5B3, ss=0x15CA, sp=0x0800, minalloc=0x8C0, maxalloc=0x0D99,
                        hdr_len=16, true_len=0xD89D),
    },
}
