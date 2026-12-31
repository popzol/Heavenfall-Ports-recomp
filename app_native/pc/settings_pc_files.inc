// MH4U for PC: the settings' rows and texts of what pc/pc_files.cpp and the builder do on a PC, where Android's would
// say a phone's: System > Your game's log (MHGU for PC's Log folder, in place of Share log), System > Game code's help
// (the builder closes the game and opens on the game folder screen), Credits & Licenses' Licenses, and Mods & Cheats >
// Texture packs' folder. Included by settings_panel.cpp off Android only.

// System > Your game: the log's folder in File Explorer, log.txt picked (pc_files.cpp showShareLog)
void pc_log_row(std::vector<Row>& r) {
    action(r, "log.open", say("Log folder", "Carpeta del registro"), []() { app_call_activity("showShareLog"); });
    r.back().help = say("Opens the folder with log.txt, the game's log, to send it to whoever is helping you with a problem.",
                        "Abre la carpeta con log.txt, el registro del juego, para mandárselo a quien te ayude con un problema.");
}

// System > Your game: Undo the import, under Export save, while an import kept the save it replaced (pc_files.cpp)
void pc_undo_import_row(std::vector<Row>& r) {
    if (!pc_save_undo_available()) return;
    action(r, "save.undo", say("Undo the import", "Deshacer la importación"), []() { app_call_activity("showSaveUndo"); }, true, "undo");
    r.back().help = say("Brings back the save you had before the last Import save: the current one is kept in save_backups, and "
                        "the game restarts.",
                        "Devuelve la partida que tenías antes de la última importación: la actual queda guardada en save_backups, y "
                        "el juego se reinicia.");
}

// The Heavenfall page: the player's other games that Heavenfall adds things of, MH XX (xx_path.txt in <home>/heavenfall) and
// Monster Hunter 4G (mh4g_path.txt), which the mod's update at each start reads. Each is chosen with the system's file
// dialog, or forgotten; the file is read at most every second
struct PcOptionalGame {
    const char *id, *head, *title, *help, *forget, *forget_help;
    void (*pick)();
    void (*drop)();
    std::string file;
};
PcOptionalGame pc_xx_game() {
    static std::string file;
    static Uint64 read_at;
    const Uint64 now = SDL_GetTicks();
    if (!read_at || now - read_at > 1000) file = hfhome::xx_path_in(hfopt::files_dir()), read_at = now;
    return {"hf.xx", "MH XX", say("MH XX file", "Archivo de MH XX"),
            say("Your own decrypted copy of Monster Hunter XX (.3ds, .cci or .cxi). With it Heavenfall adds the XX songs, "
                "materials and gear it needs MH XX for. It is read from where it is: do not move it. Applies when the game "
                "starts again.",
                "Tu copia descifrada de Monster Hunter XX (.3ds, .cci o .cxi). Con ella Heavenfall añade las canciones, "
                "materiales y equipo de XX que necesitan MH XX. Se lee desde donde está: no la muevas. Se aplica cuando el "
                "juego vuelve a iniciarse."),
            say("Forget MH XX", "Olvidar MH XX"),
            say("Heavenfall is made without MH XX from the next start. The file itself is not touched.",
                "Heavenfall se hace sin MH XX desde el próximo inicio. El archivo no se toca."),
            []() { app_call_activity("showXxPick"); }, []() { app_call_activity("forgetXx"); }, file};
}
// The mod's edition has sets with it (editions.json)
bool pc_mh4g_offered() {
    const auto& list = hfhome::editions().list;
    return !list.empty() && list[0].offers_mh4g();
}
PcOptionalGame pc_mh4g_game() {
    static std::string file;
    static Uint64 read_at;
    const Uint64 now = SDL_GetTicks();
    if (!read_at || now - read_at > 1000) file = hfhome::mh4g_path_in(hfopt::files_dir()), read_at = now;
    return {"hf.mh4g", "Monster Hunter 4G", say("MH4G file", "Archivo de MH4G"),
            say("Your own decrypted copy of Monster Hunter 4G 1.2 (Rev 1) (.3ds, .cci or .cxi). With it Heavenfall adds the "
                "weapons, armor, Palico gear and event quests only that game had. You still play MH4U. It is read from where it "
                "is: do not move it. Applies when the game starts again.",
                "Tu copia descifrada de Monster Hunter 4G 1.2 (Rev 1) (.3ds, .cci o .cxi). Con ella Heavenfall añade las armas, "
                "armaduras, equipo de camaradas y misiones de evento que solo tenía ese juego. Sigues jugando a MH4U. Se lee desde "
                "donde está: no la muevas. Se aplica cuando el juego vuelve a iniciarse."),
            say("Forget MH4G", "Olvidar MH4G"),
            say("Heavenfall is made without MH4G from the next start. The file itself is not touched, and its gear stays in your "
                "save, unusable until you choose it again.",
                "Heavenfall se hace sin MH4G desde el próximo inicio. El archivo no se toca, y su equipo se queda en tu partida, "
                "sin poder usarse hasta que lo elijas de nuevo."),
            []() { app_call_activity("showMh4gPick"); }, []() { app_call_activity("forgetMh4g"); }, file};
}
void pc_game_rows(std::vector<Row>& r, const PcOptionalGame& g, bool installed_with_it) {
    const std::string id = g.id;
    header(r, (id + ".head").c_str(), g.head);
    action(r, g.id, g.title, g.pick);
    if (g.file.empty()) {
        r.back().value = say("None", "Ninguno");
    } else {
        const size_t cut = g.file.find_last_of("/\\");
        r.back().value = cut == std::string::npos ? g.file : g.file.substr(cut + 1);
    }
    r.back().help = g.help;
    if (!g.file.empty()) {
        action(r, (id + "_forget").c_str(), g.forget, g.drop);
        r.back().help = g.forget_help;
    }
    if (g.file.empty() == installed_with_it) {  // (what the mod was made with is not what is chosen: a start makes it again)
        note(r, (id + ".later").c_str(), say("Heavenfall is made again with this choice when the game starts again (a few minutes).",
                                             "Heavenfall se hace de nuevo con esta elección cuando el juego vuelve a empezar (unos minutos)."));
        action(r, (id + "_restart").c_str(), tr("Restart the game"), []() { push(View::Restart, "dialog.cancel"); });
    }
}

// System > Game code: the builder of MH4UHeavenfallPC.exe (pc/pc_builder.cpp, its page on the game folder screen)
const char* pc_build_help() {
    return say("Makes the game code (mh4u_code_native.dll) again on this PC, from your own game and update in the game "
               "folder, with the code mods that are on: the game asks first, closes and opens its builder. The first time "
               "it downloads its tools (about 90 MB, 150 MB under Proton); it takes about 10 to 40 minutes, depending on the PC. Save in the "
               "game first.",
               "Vuelve a crear el código del juego (mh4u_code_native.dll) en esta PC, a partir de tu propio juego y su "
               "actualización de la carpeta del juego, con los mods de código que estén activados: el juego pregunta "
               "antes, se cierra y abre su creador. La primera vez descarga sus herramientas (unos 90 MB, 150 MB con Proton); tarda de unos "
               "10 a 40 minutos, según la PC. Guarda la partida antes.");
}

// Credits & Licenses: the licenses folder that comes in the MH4UHeavenfallPC zip, beside MH4UHeavenfallPC.exe
const char* pc_licenses_help() {
    return say("Opens the licenses folder beside MH4UHeavenfallPC.exe: the licenses of the software this program is made with, and "
               "this program's own with its additional terms.",
               "Abre la carpeta licenses junto a MH4UHeavenfallPC.exe: las licencias del software con que está hecho este programa, y "
               "la de este programa con sus términos adicionales.");
}

// Mods & Cheats > Texture packs: the game folder's textures/ in File Explorer (made when it isn't there yet)
MENU_ENTRY("mods/textures", 15, [](std::vector<Row>& r) {
    action(r, "textures.open", say("Open the textures folder", "Abrir la carpeta textures"),
           []() { app_call_activity("openTextures"); });
    r.back().help = say("Opens your game folder's textures folder in File Explorer, and makes it if it isn't there yet. "
                        "A pack put there is used the next time the game starts.",
                        "Abre la carpeta textures de tu carpeta del juego en el Explorador de archivos, y la crea si todavía "
                        "no está. Un pack que pongas ahí se usa la próxima vez que abras el juego.");
});
