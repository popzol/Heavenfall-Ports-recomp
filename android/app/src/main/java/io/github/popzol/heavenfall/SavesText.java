package io.github.popzol.heavenfall;

import java.util.LinkedHashMap;
import java.util.Map;

/**
 * The native saves layer's answers (heavenfall/jni/hf_saves.h: "key=value" lines) read, and what each says to the
 * player, in English and Spanish: the move after the update, a Bring, a Take to MH4U and a Restore. Pure Java: the
 * page (com.mh4u.port.HuntersActivity) and the start's move (com.mh4u.port.SaveMove) show what this gives.
 */
public final class SavesText {
    /** The codes the page acts on (bring.h, export.h, hf_saves.h). */
    public static final int OK = 0, NO_WORLD = -2, TAKEN = -4, NOTHING_EXPORTED = -14, NO_OWN = -101, NO_MH4U = -102;
    /** HfMove's slot bits and kept reasons (export.h). */
    static final int BROUGHT = 1, EXPORTED = 2;
    static final int KEPT_OTHER = 1, KEPT_NEWER = 2, KEPT_DAMAGED = 3, KEPT_LEFT_OVER = 4, KEPT_EXPORT = 5, NOT_BROUGHT = 6;

    private final Map<String, String> fields;

    private SavesText(Map<String, String> fields) {
        this.fields = fields;
    }

    public static SavesText parse(String text) {
        Map<String, String> m = new LinkedHashMap<>();
        if (text != null)
            for (String line : text.split("\n")) {
                int eq = line.indexOf('=');
                if (eq > 0) m.put(line.substring(0, eq), line.substring(eq + 1));
            }
        return new SavesText(m);
    }

    public String get(String key) {
        String v = fields.get(key);
        return v == null ? "" : v;
    }

    public int number(String key, int otherwise) {
        try {
            return Integer.parseInt(get(key).trim());
        } catch (NumberFormatException e) {
            return otherwise;
        }
    }

    public int code() {
        return number("code", -9999);
    }

    // ---- the slots page

    /** One side of a slot: "empty", "damaged" or "hunter", with the hunter's name, rank and time. */
    public static final class Side {
        public final String state, name;
        public final int hr;
        public final long seconds;

        Side(String state, String name, int hr, long seconds) {
            this.state = state;
            this.name = name;
            this.hr = hr;
            this.seconds = seconds;
        }

        public boolean hunter() {
            return "hunter".equals(state);
        }

        public String line(boolean es) {
            if ("damaged".equals(state)) return es ? "archivo dañado" : "damaged file";
            if (!hunter()) return es ? "vacío" : "empty";
            return name + (es ? " · RC " : " · HR ") + hr + " · " + (seconds / 3600) + "h" + String.format(java.util.Locale.ROOT,
                    "%02d", (seconds / 60) % 60);
        }
    }

    public Side side(int slot, String which) {
        String k = "s" + slot + "." + which;
        long seconds;
        try {
            seconds = Long.parseLong(get(k + ".time").trim());
        } catch (NumberFormatException e) {
            seconds = 0;
        }
        return new Side(get(k), get(k + ".name"), number(k + ".hr", 0), seconds);
    }

    // ---- what each answer says: {title, text}

    /** The move after the update; null when there was nothing to move (nothing to say). */
    public String[] moveNotice(boolean es) {
        if (number("due", 0) == 0) return null;
        boolean done = number("done", 0) == 1;
        if (number("taken", 0) == 1)
            return new String[] {es ? "TUS CAZADORES SIGUEN EN LA PARTIDA DE MH4U" : "YOUR HUNTERS STAY IN MH4U'S SAVE",
                    es ? "La partida propia de Heavenfall ya tiene cazadores, así que no se trajo nada. Trae los tuyos cuando quieras en Más, Partidas de MH4U."
                       : "Heavenfall's own save already has hunters, so nothing was brought. Bring yours whenever you like in More, MH4U saves."};
        StringBuilder brought = new StringBuilder(), kept = new StringBuilder();
        for (int slot = 1; slot <= 3; slot++) {
            int bits = number("s" + slot + ".slot", 0), why = number("s" + slot + ".kept", 0);
            if ((bits & BROUGHT) != 0) brought.append(brought.length() > 0 ? ", " : "").append(slot);
            if (why != 0) kept.append("\n").append(es ? "Ranura " : "Slot ").append(slot).append(": ").append(keptLine(why, es));
        }
        if (brought.length() == 0) {
            if (!done)
                return new String[] {es ? "NO SE TRAJERON TUS CAZADORES" : "YOUR HUNTERS WERE NOT BROUGHT",
                        (es ? "No se pudo ahora" : "It could not be done now") + failed(es) + (es
                                ? ". No se cambió nada: se volverá a intentar la próxima vez que empieces el juego."
                                : ". Nothing was changed: it is tried again the next time you start the game.")};
            int code = code();
            return new String[] {es ? "NO SE TRAJERON TUS CAZADORES" : "YOUR HUNTERS WERE NOT BROUGHT",
                    (code == NO_MH4U || code == -103
                            ? (es ? "La partida de MH4U no está completa" : "MH4U's save is not complete") + failed(es) + "."
                            : es ? "Ningún cazador se pudo traer." : "No hunter could be brought.")
                    + kept + "\n\n" + (es ? "Siguen en la partida de MH4U: tráelos en Más, Partidas de MH4U."
                                          : "They are still in MH4U's save: bring them in More, MH4U saves.")};
        }
        boolean one = brought.indexOf(",") < 0;
        String text = (es ? "Heavenfall Beta guarda ahora su propia partida. "
                            + (one ? "Se trajo tu cazador (ranura " : "Se trajeron tus cazadores (ranuras ") + brought
                          + "), y la partida de MH4U quedó como una copia que MH4U puede jugar; lo que MH4U no conoce espera junto a ella."
                          : "Heavenfall Beta now keeps its own save. "
                            + (one ? "Your hunter was brought into it (slot " : "Your hunters were brought into it (slots ")
                            + brought
                          + "), and MH4U's save was left as a copy MH4U can play; what MH4U does not know waits beside it.")
                + kept;
        int export = number("export_code", 0);
        if (export != 0 && export != NO_MH4U && export != -13)
            text += "\n\n" + (es ? "La copia para MH4U no se pudo escribir: la partida de MH4U quedó como estaba."
                                 : "The copy for MH4U could not be written: MH4U's save is as it was.");
        text += "\n\n" + (es ? "Una copia de todo quedó en save_backups/hunters." : "A copy of everything is in save_backups/hunters.");
        return new String[] {es ? "TUS CAZADORES, EN SU PARTIDA" : "YOUR HUNTERS, IN THEIR SAVE", text};
    }

    static String keptLine(int why, boolean es) {
        switch (why) {
            case KEPT_OTHER: return es ? "MH4U tiene otro cazador ahí; se dejó como estaba." : "MH4U holds another hunter there; it was left as it was.";
            case KEPT_NEWER: return es ? "el cazador de MH4U tiene más tiempo de juego; se dejó como estaba." : "MH4U's hunter has more play time; it was left as it was.";
            case KEPT_DAMAGED: return es ? "el archivo de MH4U no se lee; se dejó como estaba." : "MH4U's file does not read; it was left as it was.";
            case KEPT_LEFT_OVER: return es ? "algo de lo guardado aparte no cupo; sigue en la partida de MH4U." : "part of what was kept aside found no room; it stays in MH4U's save.";
            case KEPT_EXPORT: return es ? "está en Heavenfall, pero no se llevó a MH4U." : "it is in Heavenfall, but it was not taken to MH4U.";
            case NOT_BROUGHT: return es ? "su archivo no se pudo leer; sigue en la partida de MH4U." : "its file could not be read; it stays in MH4U's save.";
            default: return "";
        }
    }

    private String failed(boolean es) {
        String f = get("failed");
        return f.isEmpty() ? "" : (es ? " (" + f + ")" : " (" + f + ")");
    }

    /** A Bring's answer said (code 0 or another; TAKEN is a question the page asks first). */
    public String[] bringNotice(boolean common, boolean es) {
        int code = code();
        if (code == OK) {
            String text = common ? (es ? "Se trajeron las misiones, las tarjetas y el Felyne de MH4U." : "MH4U's quests, cards and Palico were brought.")
                    : (es ? "Se trajo el cazador." : "The hunter was brought.") + (number("left_over", 0) != 0
                        ? (es ? " Algo de lo guardado aparte no cupo: sigue en la partida de MH4U." : " Part of what was kept aside found no room: it stays in MH4U's save.") : "");
            return new String[] {es ? "LISTO" : "DONE", text + backup(es)};
        }
        String why;
        switch (code) {
            case NO_WORLD: why = es ? "Heavenfall todavía no tiene partida: trae primero un cazador." : "Heavenfall has no save yet: bring a hunter first."; break;
            case -3: why = es ? "Esa ranura de MH4U no tiene cazador." : "That MH4U slot has no hunter."; break;
            case -5: why = es ? "El archivo de MH4U de esa ranura no se lee." : "MH4U's file of that slot does not read."; break;
            case -12: why = es ? "MH4U no tiene nada de eso que traer." : "MH4U has none of that to bring."; break;
            case NO_OWN: why = es ? "El mod instalado juega en la partida de MH4U: no hay nada que traer." : "The installed mod plays on MH4U's save: there is nothing to bring."; break;
            case NO_MH4U: why = es ? "No hay partida de MH4U de la que hacer la de Heavenfall." : "There is no MH4U save to make Heavenfall's from."; break;
            default: why = (es ? "No se pudo" : "It could not be done") + failed(es) + "." + (number("rolled_back", 1) == 1
                    ? (es ? " No se cambió nada." : " Nothing was changed.")
                    : (es ? " La copia de lo que había está en save_backups/hunters." : " A copy of what was there is in save_backups/hunters."));
        }
        return new String[] {es ? "NO SE TRAJO" : "NOT BROUGHT", why};
    }

    /** A Take to MH4U's or a Restore's answer said (TAKEN is a question the page asks first). */
    public String[] exportNotice(boolean restore, boolean es) {
        int code = code();
        if (code == OK) {
            String text = restore ? (es ? "La partida de MH4U volvió a como estaba antes de la última vez que llevaste algo." : "MH4U's save is back as it was before the last time you took something to it.")
                    : (es ? "Listo: MH4U lo tiene, sin nada que no conozca; lo demás espera junto a su partida y vuelve al traerlo."
                          : "Done: MH4U has it, with nothing it does not know; the rest waits beside its save and comes back when you bring it.");
            if (!restore) text += es ? "\n\nRestaurar la partida de MH4U lo deshace." : "\n\nRestore MH4U's save undoes it.";
            return new String[] {es ? "LISTO" : "DONE", text + backup(es)};
        }
        String why;
        switch (code) {
            case -2: why = es ? "Heavenfall todavía no tiene partida." : "Heavenfall has no save yet."; break;
            case -3: why = es ? "Esa ranura de Heavenfall no tiene cazador." : "That Heavenfall slot has no hunter."; break;
            case -5: why = es ? "El archivo de Heavenfall de esa ranura no se lee." : "Heavenfall's file of that slot does not read."; break;
            case -6: case -7: why = es ? "MH4U no podría leerlo entero: no se escribió nada." : "MH4U could not read it whole: nothing was written."; break;
            case -8: why = es ? "No hay sitio junto a la partida de MH4U para lo que no conoce: no se escribió nada." : "There is no room beside MH4U's save for what it does not know: nothing was written."; break;
            case -13: why = es ? "No hay partida de MH4U aquí." : "There is no MH4U save here."; break;
            case NOTHING_EXPORTED: why = restore ? (es ? "No hay nada que restaurar." : "There is nothing to restore.")
                    : (es ? "Heavenfall no tiene nada de eso." : "Heavenfall has none of that."); break;
            case NO_OWN: why = es ? "El mod instalado juega en la partida de MH4U." : "The installed mod plays on MH4U's save."; break;
            default: why = (es ? "No se pudo" : "It could not be done") + failed(es) + "." + (number("rolled_back", 1) == 1
                    ? (es ? " La partida de MH4U quedó como estaba." : " MH4U's save is as it was.")
                    : (es ? " La copia de lo que había está en save_backups/hunters." : " A copy of what was there is in save_backups/hunters."));
        }
        return new String[] {es ? "NO SE HIZO" : "NOT DONE", why};
    }

    private String backup(boolean es) {
        return get("backup").isEmpty() ? "" : (es ? "\n\nLo que se reemplazó quedó copiado en save_backups/hunters."
                                                  : "\n\nWhat was replaced is copied in save_backups/hunters.");
    }
}
