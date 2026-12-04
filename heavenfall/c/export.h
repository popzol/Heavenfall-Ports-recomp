/* Export on the console (docs/install/launcher.md, "Saves: Bring, Take to MH4U, Restore"): a hunter of the edition's own
 * extdata copied into MH4U's save as core/save/export.py does it. MH4U's `userN` (the original game's save archive)
 * and `cardN` (MH4U's extdata) get only what MH4U knows; what it lacks goes into the slot's sidecars in MH4U's extdata
 * (`hfheavN` for what an older Heavenfall left, the extras' images in file `a`, another hunter's images set aside
 * into `hfkeepN`), the format Bring joins back. The own extdata is never changed: an export is a copy.
 *
 * * hf_export_files: the transform alone, byte for byte export.py's export_files on an MH4U game (EUR, USA), checked
 *   twice before anything is written: MH4U knows every byte of both files, and Bring's own join of the result
 *   (bring_join.c) gives the hunter back byte for byte. Both files keep the seeds they were read with.
 * * hf_export_slot, hf_export_common: the writes over HfSaveIo, after a backup set of every file they replace and the
 *   record of what they wrote (HF_EXPORT_RECORD); MH4U's save archive is committed, everything read back, and a
 *   failure puts back what was written. hf_export_undo puts back what the last export replaced.
 * * hf_move_in: Heavenfall Beta's move at an update (core/save/move_in.py): the hunters of its earlier save (its title's
 *   save archive and MH4U's extdata) brought into its own extdata, then exported back to MH4U where MH4U's slot is free
 *   or holds the same hunter with less play time.
 *
 * Portable C over bring.h's HfSaveIo: app_saves.c gives it the console's archives, the host tests a folder each. */
#ifndef HF_EXPORT_H
#define HF_EXPORT_H

#include <stddef.h>
#include <stdint.h>

#include "bring.h"

enum { HF_EXPORT_SIDES = 6 };   /* the slot's sidecars: hfxuNa, hfxuNb, hfxcNa, hfxcNb, hfheavN, hfkeepN */
enum { HF_EXPORT_KEEP = 0, HF_EXPORT_WRITE = 1, HF_EXPORT_DELETE = 2 };

#define HF_EXPORT_RECORD "export_record"   /* in HF_BRING_STATE: the last export's backup set and what it wrote */
#define HF_MOVE_RECORD "move_in"           /* in HF_BRING_STATE: the earlier save's hunters already moved */

enum {
    HF_EXPORT_OK = 0,
    HF_EXPORT_E_ARG = -1,
    HF_EXPORT_E_NO_WORLD = -2,     /* the own extdata is not there */
    HF_EXPORT_E_NO_HUNTER = -3,    /* the own slot holds no hunter */
    HF_EXPORT_E_TAKEN = -4,        /* MH4U's slot holds a hunter (or a file that does not read): ask first */
    HF_EXPORT_E_CORRUPT = -5,      /* the own user or card file does not decrypt, or is not a hunter's size */
    HF_EXPORT_E_NOT_CLEAN = -6,    /* MH4U would not know every byte: nothing written */
    HF_EXPORT_E_NOT_BACK = -7,     /* the hunter would not come back whole from MH4U: nothing written */
    HF_EXPORT_E_FULL = -8,         /* the slot's hfheavN, or an extras image, has no room */
    HF_EXPORT_E_READ = -9,
    HF_EXPORT_E_BACKUP = -10,      /* the backup or the record failed: nothing written */
    HF_EXPORT_E_WRITE = -11,       /* a write, the commit or the read-back failed: rolled_back says whether all is back */
    HF_EXPORT_E_MEMORY = -12,
    HF_EXPORT_E_NO_MH4U = -13,     /* MH4U's save archive or extdata is not there */
    HF_EXPORT_E_NOTHING = -14,     /* the shared files: the own extdata has none; the undo: no export recorded */
    HF_EXPORT_E_NO_JOIN = -15      /* a build without the save core (core/save/c) */
};

#define HF_EXPORT_REPLACE 1u       /* the player said yes to replacing MH4U's hunter */

typedef struct {
    char name[HF_BRING_NAME];
    uint8_t *bytes;                /* in: what MH4U's extdata holds (NULL: none); out: what it becomes (HF_EXPORT_WRITE) */
    uint32_t size;
    int change;                    /* out: HF_EXPORT_KEEP, _WRITE or _DELETE */
} HfExportSide;

typedef struct {
    int code;                      /* HF_EXPORT_OK or HF_EXPORT_E_* */
    uint8_t *user;                 /* MH4U's `userN`, encrypted with the source's seed */
    uint8_t *card;                 /* MH4U's `cardN`, or NULL (the source has no card file) */
    uint32_t user_size, card_size;
    HfExportSide side[HF_EXPORT_SIDES];
    int set_aside;                 /* images of another hunter set aside into hfkeepN */
} HfExported;

/* The sidecar names of `slot`, in HfExportSide order. */
void hf_export_side_name(int slot, int k, char out[HF_BRING_NAME]);
/* 1 when an export may write (or delete) file `name` of MH4U's container: in its save archive (HF_BRING_MH4U_SAVE) a
 * `userN` or `system`, in its extdata (HF_BRING_MH4U_EXTDATA) a `cardN`, `cardbox`, `quest1-5`, `otomo1` or a slot's
 * sidecar of HfExportSide; nothing else, anywhere. The console's glue asks it before every such write. */
int hf_export_writable(int container, const char *name);

/* The hunter's encrypted `userN` and `cardN` (card may be NULL) of the own save as they go into MH4U's slot `slot`,
 * with the slot's sidecars as MH4U's extdata holds them now (`in`, HF_EXPORT_SIDES entries by hf_export_side_name's
 * order; a NULL or empty one is none). `out` gets buffers of its own (hf_export_free). 0, or HF_EXPORT_E_*. */
int hf_export_files(const HfBlowfish *bf, const uint8_t *user, uint32_t user_size, const uint8_t *card,
                    uint32_t card_size, int slot, const HfExportSide in[HF_EXPORT_SIDES], HfExported *out);
void hf_export_free(HfExported *out);

/* What a store-level export ended with. */
typedef struct {
    int code;
    int other, newer;              /* HF_EXPORT_E_TAKEN: MH4U's hunter is another one / has more play time */
    int backed_up, written;
    int rolled_back;               /* after HF_EXPORT_E_WRITE: 1 every file is back */
    int set_aside;
    char failed[HF_BRING_NAME];
} HfExportResult;

/* The own hunter of `slot` into MH4U's slot (export.py export_slot). `flags`: HF_EXPORT_REPLACE. The backup set is
 * HF_BRING_BACKUP (io->stamp its name), the record HF_EXPORT_RECORD in HF_BRING_STATE. */
int hf_export_slot(const HfSaveIo *io, const HfBlowfish *bf, int slot, unsigned flags, HfExportResult *out);
/* `system` (into MH4U's save archive) and `cardbox`, `quest1-5`, `otomo1` (into MH4U's extdata), each the own extdata
 * has (export.py export_common). */
int hf_export_common(const HfSaveIo *io, HfExportResult *out);
/* 1 and the backup set's name when an export is recorded, else 0. */
int hf_export_record_stamp(const HfSaveIo *io, char stamp[HF_BRING_STAMP]);
/* MH4U's files as they were before the recorded export (export.py undo_export), read from HF_BRING_RESTORE (the set
 * hf_export_record_stamp named); what it replaces goes into HF_BRING_BACKUP first. HF_EXPORT_E_NOTHING: no export
 * recorded, or its set lost a file. The record goes once all is back. */
int hf_export_undo(const HfSaveIo *io, HfExportResult *out);

/* ---- the move at Heavenfall Beta's update (move_in.py) ---- */

enum { HF_MOVE_BROUGHT = 1, HF_MOVE_EXPORTED = 2 };   /* bits of HfMove.slot[] */
enum {
    HF_MOVE_KEPT_NONE = 0,
    HF_MOVE_KEPT_OTHER = 1,        /* MH4U's slot holds another hunter: left as it is */
    HF_MOVE_KEPT_NEWER = 2,        /* MH4U's slot holds this hunter with more play time: left as it is */
    HF_MOVE_KEPT_DAMAGED = 3,      /* MH4U's slot file does not read: left as it is */
    HF_MOVE_KEPT_LEFT_OVER = 4,    /* part of the sidecars found no room in the hunter: they stay as they are */
    HF_MOVE_KEPT_EXPORT = 5,       /* the export's checks refused it (the hunter is in the own save all the same) */
    HF_MOVE_NOT_BROUGHT = 6        /* the earlier file does not read or join: it stays in the earlier save */
};

typedef struct {
    int code;                      /* HF_EXPORT_OK, HF_EXPORT_E_* of the bring (nothing moved) */
    int due;                       /* there was something to move */
    int taken;                     /* the own save already holds a hunter: nothing moved (Bring them by hand) */
    int slot[HF_SAVE_SLOTS];       /* HF_MOVE_BROUGHT | HF_MOVE_EXPORTED */
    int kept[HF_SAVE_SLOTS];       /* HF_MOVE_KEPT_* for a slot not exported (or not brought) */
    int export_code;               /* the export's HF_EXPORT_E_* when MH4U's files could not be written (put back) */
    int rolled_back;
    int unrecorded;                /* the move's record could not be written (the move is made) */
    char failed[HF_BRING_NAME];
} HfMove;

/* 1 when the earlier save (HF_BRING_EARLIER) holds a hunter that was not moved before (HF_MOVE_RECORD), else 0. */
int hf_move_due(const HfSaveIo *io, const HfBlowfish *bf);
/* The move's first half: with the own extdata there and holding no hunter, every earlier hunter (its `userN`, MH4U's
 * `cardN` and the slot's sidecars, joined as hf_bring_slot) and the shared files (the earlier `system`, MH4U's
 * `cardbox`, `quest1-5`, `otomo1`, the cheats file) into the own extdata in one journaled Bring (its backup set
 * HF_BRING_BACKUP), then the record (HF_MOVE_RECORD). The own save holding a hunter: nothing moved (`taken`), recorded
 * so it is not tried again. */
int hf_move_bring(const HfSaveIo *io, const HfBlowfish *bf, HfMove *out);
/* The second half, after hf_move_bring brought something (HF_BRING_BACKUP now the export's set): each brought hunter
 * exported into MH4U's slot where that is free or holds the same hunter with less play time, in one export with its
 * record (Restore puts MH4U's files back). A slot left is said in `kept`. */
int hf_move_export(const HfSaveIo *io, const HfBlowfish *bf, HfMove *move);

#endif
