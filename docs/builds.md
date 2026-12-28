# Supported builds

A ROM is identified by the SHA-1 of its big-endian (`.z64`) form. The tools accept any byte order.

| Key | Build | Built (string in the ROM) | SHA-1 |
|---|---|---|---|
| `us` | Retail, USA | Dec 19 2000 09:57:42 | `4cbadd3c4e0729dec46af64ad018050eada4f47a` |
| `eu` | Retail, Europe | Jan 31 2001 13:29:42 | `ee7bc6656fd1e1d9ffb3d19add759f28b88df710` |
| `debug` | Debug prototype (decrypted) | Oct 25 2000 22:45:59 | `3b99222ee76f6277a963142cd807b3df25d5174f` |
| `ects` | ECTS prototype (decrypted) | Aug 26 2000 15:45:59 | `06597dc935651f8995bfacc30fde6e621d44c3e1` |

The prototypes also exist in encrypted form, tied to a development cartridge. After byte-swapping, each
encrypted image differs from its decrypted one by only 24 bytes (ECTS) and 61 bytes (debug): part of the
header, plus a short piece of boot code around ROM `0x362C` (ECTS) and `0x3820` (debug). The encrypted
images are not supported by the tools.

ROMs are not provided here and never will be. Dump your own.
