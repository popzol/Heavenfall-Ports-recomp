/* The app's saves over Heavenfall's save core (heavenfall/c: bring.c, export.c, over extras.c and heav.c, exported from
 * Heavenfall's repository): the folders of the save the game uses as the core's containers, in plain C with no JNI, so
 * the host's gcc builds and tests it (jni/test/hf_saves_test.c) as the phone's compiler builds it into
 * libheavenfall.so.
 *
 * The save is Azahar's layout under the save folder's sdmc (SaveFolder.java), the game the app runs being MH4U's USA
 * (or European) title:
 *
 *   title/00040000/<title>/data/00000001/   MH4U's save archive: system, user1-3 (HF_BRING_MH4U_SAVE)
 *   extdata/00000000/<MH4U's id>/user/      MH4U's extdata: cards, quests, the Palico, Heavenfall Beta's sidecars
 *   extdata/00000000/<own id>/user/         the edition's own extdata (HF_BRING_HEAVENFALL), which a set playing on its
 *                                           own save opens (Heavenfall's core/save/own_extdata.py; 0x69694 for
 *                                           Heavenfall Beta's USA game); the ids in upper-case hex, as the engine
 *                                           names them
 *
 * Heavenfall Beta's sets before its own save played on MH4U's places, with what MH4U lacks in the sidecars beside the
 * cards: on the phone the earlier save (HF_BRING_EARLIER) is MH4U's save archive itself, as on the PC
 * (core/save/move_in.py).
 *
 * Every operation answers text ("key=value" lines, hf_saves_* below), first undoes a Bring that was cut (bring.h's
 * journal), and writes MH4U's files only in an export (hf_export_writable's names). The own extdata is made, when an
 * operation needs it and the game has not made it, as core/save/bring.py create_world: a copy of MH4U's extdata
 * without the hunters' files and the sidecars, with MH4U's `system`; staged in `user.partial` and renamed into place
 * last, so the game never finds one half made. Backup sets go to <backups>/<stamp>/heavenfall (what a Bring
 * replaces) and <backups>/<stamp>/original (what an export replaces); the records (the journal, the last export's)
 * to the state folder. */
#ifndef HF_SAVES_H
#define HF_SAVES_H

#include <stddef.h>
#include <stdint.h>

#define HF_SAVES_PATH 1024

typedef struct {
    const char *sdmc;      /* the save folder's "sdmc/Nintendo 3DS/<id0>/<id1>" (no slash at the end) */
    const char *title;     /* the game's save title, low half: "00126300" (USA) or "00126100" (Europe) */
    uint32_t own_id;       /* the own extdata's id (the installed mod's exheader); 0: the mod plays on MH4U's save */
    const char *backups;   /* where the backup sets go (the app's save_backups/hunters) */
    const char *state;     /* the records' folder (the app's save_state) */
} HfSavePlaces;

/* Codes of this layer, beside HF_BRING_E_* and HF_EXPORT_E_* (bring.h, export.h). */
enum {
    HF_SAVES_E_ARG = -100,       /* an operation or a place this layer does not know */
    HF_SAVES_E_NO_OWN = -101,    /* the installed mod plays on MH4U's save: it has no own save */
    HF_SAVES_E_NO_MH4U = -102,   /* no MH4U save to make the own one from (MH4U's extdata or `system` missing) */
    HF_SAVES_E_LACKS = -103,     /* MH4U's extdata lacks a file the game needs (`failed` names it) */
    HF_SAVES_E_WORLD = -104,     /* the own save could not be made (`failed` names the file) */
    HF_SAVES_E_STAMP = -105      /* no backup set could be named */
};

/* The slots as the page shows them, and what can be done:
 *   world=0|1  mh4u=0|1  undo=<the last export's set, or nothing>  console=USA|EUR
 *   s<N>.mh4u=empty|damaged|hunter  s<N>.mh4u.name=  s<N>.mh4u.hr=  s<N>.mh4u.time=   (the same for s<N>.own)
 *   s<N>.sidecars=0|1 */
void hf_saves_slots(const HfSavePlaces *p, char *text, size_t cap);

/* MH4U's hunter of `slot` into the own save (bring.h hf_bring_slot; `replace`: the player's yes), the own save made
 * first when the game has not made it. code= joined= left_over= rolled_back= failed= backup= made=, and recovered=
 * when a cut Bring was undone first. */
void hf_saves_bring(const HfSavePlaces *p, int slot, int replace, char *text, size_t cap);
/* MH4U's `system`, `cardbox`, `quest1-5`, `otomo1` into the own save (hf_bring_common). */
void hf_saves_bring_common(const HfSavePlaces *p, char *text, size_t cap);
/* The own hunter of `slot` into MH4U's slot (export.h hf_export_slot; `replace`: the player's yes). code= other=
 * newer= set_aside= rolled_back= failed= backup= */
void hf_saves_export(const HfSavePlaces *p, int slot, int replace, char *text, size_t cap);
/* The own shared files into MH4U's (hf_export_common). */
void hf_saves_export_common(const HfSavePlaces *p, char *text, size_t cap);
/* MH4U's files as they were before the last export (hf_export_undo). */
void hf_saves_undo(const HfSavePlaces *p, char *text, size_t cap);

/* The move after the update that brought the own save (the app asks it while its mark is there): every hunter of
 * MH4U's save brought into the own save, which is made for them when the game has not made it, then MH4U's save left as
 * their export (export.h hf_move_bring, hf_move_export; core/save/move_in.py). An own save that already holds a hunter
 * is never written (taken=1). done=1 when the mark can go (moved, or nothing to move or that could be moved); done=0
 * when nothing was changed and the move is to be tried again (a read or write that failed).
 *   due= code= taken= made= s<N>.slot= s<N>.kept= export_code= rolled_back= failed= backup= done= */
void hf_saves_move(const HfSavePlaces *p, char *text, size_t cap);

#endif
