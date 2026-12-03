#!/usr/bin/env python3
"""Makes the synthetic save of the saves layer's tests (heavenfall/jni/test/fixtures/saves) and what Heavenfall's PC
program makes of it, which hf_saves_test.c checks the phone's layer against byte for byte.

    python make_save_fixtures.py <Heavenfall checkout> <fixtures folder>

Everything is made up: no game data. The hunters are the synthetic ones of Heavenfall's own tests
(tests/support/save_extras.py, tests/install/launcher/test_launcher_bring.py, read from the checkout, never changed);
the results are the PC program's own (core/save/move_in.py, bring.py, export.py) on a copy of the save in Azahar's
layout, which is the app's. Run it again only when the save core changes; the fixtures are committed.

Files written to fixtures/saves:

    start/...        the save the phone holds after Heavenfall Beta's earlier sets (the sdmc folder's tree): MH4U's save
                     archive (system, a Beta hunter in slot 1, a hunter with nothing of Beta's in slot 2), MH4U's
                     extdata (its format record and icon; the cards, the shared files, the switches, slot 1's sidecars)
    expected.txt     own <the own extdata's id, hex>
                     tree <case> <path> <size> <sha256>     every file of the sdmc folder after the case:
                       move              the move after the update (move_in.move_into_own)
                       move_undo         then Restore MH4U's save (export.undo_export)
                       bring1            slot 1 brought (bring.bring_slot; the own save made for it)
                       bring1_common     then the shared files brought (bring.bring_common)
                       bring1_export1    bring1, then slot 1 taken to MH4U with the yes (export.export_slot)
"""

import hashlib
import shutil
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True

checkout, fixtures = (Path(arg).resolve() for arg in sys.argv[1:3])
for path in (checkout, checkout / "tests", checkout / "tests" / "install" / "launcher"):
    sys.path.insert(0, str(path))

from support import save_extras  # noqa: E402
from test_launcher_bring import SHARED, card_file, hunter_user, user_file  # noqa: E402

from core.save import bring, export, extras, files, move_in  # noqa: E402
from core.save.backup import BackupStore  # noqa: E402
from core.save.store import SaveStore  # noqa: E402

REGION = files.USA
CONSOLE = Path("sdmc") / "Nintendo 3DS" / ("0" * 32) / ("0" * 32)


def start_tree() -> dict[str, bytes]:
    """The start save's files by their path under the console folder."""
    clean_user, user_image = extras.split_user(save_extras.hunter(31)[0], 1, 1)
    clean_card, card_image = extras.split_card(save_extras.hunter(31)[1], 1, 1)
    save = "title/00040000/00126300/data/00000001"
    ext = "extdata/00000000/00001263"
    tree = {
        f"{save}/system": bytes(range(256)) * 2,
        f"{save}/user1": user_file(clean_user, 31),
        f"{save}/user2": hunter_user(52, "Otra"),
        f"{ext}/metadata": bytes(range(16)),
        f"{ext}/icon": b"icon" * 16,
        f"{ext}/user/card1": card_file(clean_card, 32),
        f"{ext}/user/{files.user_extras(1, 0)}": user_image,
        f"{ext}/user/{files.card_extras(1, 0)}": card_image,
        f"{ext}/user/hfcheat": b"HFCH\x01\0\0\0\x01" + bytes(7),
        f"{ext}/user/hfoption": b"HFOP\x01\0\0\0\x02" + bytes(7),
    }
    tree.update({f"{ext}/user/{name}": bytes([k + 7]) * 0x300 for k, name in enumerate(SHARED)})
    return tree


def place(root: Path, tree: dict[str, bytes]) -> None:
    for rel, data in tree.items():
        path = root / CONSOLE / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


def listing(root: Path) -> list[tuple[str, int, str]]:
    console = root / CONSOLE
    return [(p.relative_to(console).as_posix(), p.stat().st_size, hashlib.sha256(p.read_bytes()).hexdigest())
            for p in sorted(console.rglob("*")) if p.is_file()]


def opened(root: Path) -> tuple[SaveStore, BackupStore]:
    backups = BackupStore(root / "backups")
    return SaveStore(root, REGION, backups=backups, running=lambda: []), backups


def main() -> None:
    start = start_tree()
    out = fixtures / "saves"
    shutil.rmtree(out, ignore_errors=True)
    for rel, data in start.items():
        (out / "start" / rel).parent.mkdir(parents=True, exist_ok=True)
        (out / "start" / rel).write_bytes(data)
    lines = [f"own {files.extdata_id(files.HEAVENFALL_EXTDATA, REGION):x}"]
    with tempfile.TemporaryDirectory() as scratch:
        def case(name):
            root = Path(scratch) / name
            place(root, start)
            return root, *opened(root)

        def record(name, root):
            lines.extend(f"tree {name} {rel} {size} {digest}" for rel, size, digest in listing(root))

        root, store, backups = case("move")
        moved = move_in.move_into_own(store, backups)
        assert moved.brought == (1, 2) and moved.exported == (1, 2), moved
        record("move", root)
        export.undo_export(store, backups, moved.backup)
        record("move_undo", root)

        root, store, backups = case("bring1")
        bring.bring_slot(store, 1, backups)
        record("bring1", root)
        bring.bring_common(store, backups)
        record("bring1_common", root)

        root, store, backups = case("bring1_export1")
        bring.bring_slot(store, 1, backups)
        export.export_slot(store, 1, backups, replace=True)
        record("bring1_export1", root)
    (out / "expected.txt").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(f"{out}: {len(start)} files, {len(lines)} lines")


main()
