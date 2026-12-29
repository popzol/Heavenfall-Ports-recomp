#pragma once

#include <SDL3/SDL.h>
#include "mh4n/save_error.h"
#include "settings_panel.h"

inline void ShowSaveError() {
    SDL_RunOnMainThread([](void*) {
        settings_panel_notice("Save storage error. Progress may not have been saved. Check free space and access before continuing.",
                              "Error de almacenamiento. Puede que no se haya guardado el progreso. Comprueba el espacio y los permisos.", 15);
    }, nullptr, false);
}
