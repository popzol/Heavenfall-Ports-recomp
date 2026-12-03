# Tests of the native layer

`run_tests.sh [build folder]` builds the layer (`../hf_core.c` over the applier in `../../c`) with the host's gcc, every
file with `-Wall -Wextra -Werror`, and runs `hf_test.c` over `fixtures/`. The exit code is the number of tests that
failed. Gradle's `externalNativeBuild` builds the same files for the phone (`../CMakeLists.txt`); the JNI
(`../hf_jni.c`) is built there only.

## The fixtures

Everything in `fixtures/` is made up: no game data. `make_fixtures.py <Heavenfall checkout> <fixtures> <scratch>` makes
them with Heavenfall's own synthetic builders (`tests/install/title/test_patchset_android.py` and the helpers it
imports: a made-up game, its update as a CIA and as a bare NCCH, MH XX, the mod, the release's shared file), writes the
sets with Heavenfall's own writer (`core/install/title/patchset.py`), and takes each set's expected tree from the mod
folder for plain files and from Heavenfall's reference driver (`tests/install/title/patchset_driver.c`, built with the
host gcc) for the ARCs, whose deflated bytes only a deflate gives.

The dumps are named `made_up_<name>.cxi.bin` or `.cia.bin`: made-up bytes, and a name the repository's `.gitignore`
(which drops every `*.cxi` and `*.cia`, as it must for real dumps) keeps.

| File | What it is |
|---|---|
| `made_up_game.cxi.bin`, `made_up_game_eur.cxi.bin` | the American and the European base game |
| `made_up_mh4g.cxi.bin` | Monster Hunter 4G (MH4U's Japanese release: named, never built) |
| `made_up_update.cia.bin`, `made_up_update.cxi.bin` | the American update, as a decrypted CIA and as a bare NCCH |
| `made_up_update_eur.cia.bin`, `made_up_update_other.cia.bin`, `made_up_update_locked.cia.bin` | the European update, another revision of the American one, an encrypted one |
| `made_up_xx.cxi.bin` | MH XX |
| `android.hfpatch`, `shared.hfpack` | a format 4 set with the release's shared file |
| `android_xx.hfpatch` | a format 4 set made with MH XX |
| `format3.hfpatch`, `set_newer.hfpatch`, `set_cut.hfpatch`, `bad_path.hfpatch` | a console set; a set of a newer format; a cut set; a set naming a file outside the mod's folder |
| `junk.bin` | a file that is no game |
| `expected.txt` | every file each set makes (size and SHA-256), the code hashes, the byte to flip in the game, the update's identity |

Run `make_fixtures.py` again only when the set format changes.

## The saves layer's fixtures (`fixtures/saves`)

`hf_saves_test.c` runs the saves layer (`../hf_saves.c` over Heavenfall's save core in `../../c`) on copies of
`fixtures/saves/start`: the phone's save as Heavenfall Beta's earlier sets left it (MH4U's save archive with a Beta
hunter and another, MH4U's extdata with the cards, the shared files, the switches and the Beta hunter's sidecars), all
made up by Heavenfall's own test builders. `expected.txt` holds every file of the save folder after each case as
Heavenfall's PC program leaves it (the move after the update and its Restore, a Bring, the shared files, a Take to MH4U):
the phone's layer must match it byte for byte. `make_save_fixtures.py <Heavenfall checkout> <fixtures>` makes both; run
it again only when the save core changes.
