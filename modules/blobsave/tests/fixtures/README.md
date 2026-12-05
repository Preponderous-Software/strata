# Save fixtures

Real saves, copied unchanged from the games that use this container, each from
its repository's `tests/fixtures/` on 2026-12-05:

| File | Game | Format | Checksum covers |
|---|---|---|---|
| `atman-v1-three-pots.save` | Atman (`v1-three-pots.save`) | 1 | payload |
| `atman-v2-after-the-fourth.save` | Atman (`v2-after-the-fourth.save`) | 2 | payload |
| `familiar-v3-witchcraft.save` | Familiar (`v3-witchcraft.save`) | 3 | header and payload |
| `kindling-v1-repair.save` | Kindling (`v1-repair.save`) | 1 | payload |
| `sisyphus-v7-after-summit.save` | Sisyphus (`v7-after-summit.save`) | 7 | payload |

`test_blobsave.cpp` pins each file's SHA-256, opens it, and re-seals its
payload, which must give the same bytes. The games' own tests decode the
payloads; this module never does.
