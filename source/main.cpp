#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <switch.h>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

static const char* PACK_ROOT = "sdmc:/switch/reflux/Pack";

static bool fileExists(const char* rel) {
    char full[512];
    snprintf(full, sizeof(full), "%s/%s", PACK_ROOT, rel);
    struct stat st;
    return (stat(full, &st) == 0 && (st.st_mode & S_IFDIR) == 0);
}

static TTF_Font* loadGameFont(const char* rel, int size) {
    char full[512];
    snprintf(full, sizeof(full), "%s/%s", PACK_ROOT, rel);
    return TTF_OpenFont(full, size);
}

static void drawText(SDL_Renderer* ren, TTF_Font* font, const char* txt,
                     int cx, int y, SDL_Color color, bool centered = true) {
    if (!font || !txt || !txt[0]) return;
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, txt, color);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(ren, surf);
    if (tex) {
        SDL_Rect dst = { centered ? (cx - surf->w / 2) : cx, y, surf->w, surf->h };
        SDL_RenderCopy(ren, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
}

static int countTextTables() {
    const char* tables[] = {
        "Data/Text/Bar_Femme.json", "Data/Text/Bar_Souls.json", "Data/Text/BarTalk.json",
        "Data/Text/Battle.json",    "Data/Text/DEMO.json",      "Data/Text/Drink.json",
        "Data/Text/EndingCall.json","Data/Text/Event.json",     "Data/Text/FamRule.json",
        "Data/Text/Help.json",      "Data/Text/Item.json",      "Data/Text/Past.json",
        "Data/Text/SoulsSkill.json","Data/Text/System.json",    "Data/Text/Trick.json",
        "Data/Text/Trophy.json",    "Data/Text/UI.json"
    };
    int found = 0;
    for (const char* t : tables) {
        if (fileExists(t)) found++;
    }
    return found;
}

int main(int argc, char* argv[]) {
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    hidInitializeTouchScreen();

    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    TTF_Init();

    SDL_Window* win = SDL_CreateWindow("Reflux NX", 0, 0, 1280, 720, SDL_WINDOW_SHOWN);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

    TTF_Font* fontTitle = loadGameFont("Data/Fonts/Amarante-Regular.ttf", 64);
    if (!fontTitle) fontTitle = loadGameFont("Data/Fonts/NotoSerif-Black.ttf", 58);
    TTF_Font* fontMenu  = loadGameFont("Data/Fonts/Oswald-Medium.ttf", 28);
    if (!fontMenu) fontMenu = loadGameFont("Data/Fonts/Jupiteroid-Regular.ttf", 26);
    TTF_Font* fontSmall = loadGameFont("Data/Fonts/Jupiteroid-Regular.ttf", 20);

    const bool hasManifest = fileExists("manifest.json");
    const bool hasMovieEN  = fileExists("Movies/Logo/T_PRERENDER_OP_EN.mp4");
    const int textCount    = countTextTables();

    const char* menuItems[4] = {
        "Nueva partida",
        "Continuar",
        "Configuracion",
        "Salir del juego"
    };
    const SDL_Rect menuRects[4] = {
        { 490, 340, 300, 52 },
        { 490, 408, 300, 52 },
        { 490, 476, 300, 52 },
        { 490, 544, 300, 52 }
    };

    int selected = 0;
    const char* statusMsg = "Cruceta / Joy-Con / Tactil  |  A: Elegir  |  +: Salir";
    char packInfo[160];
    snprintf(packInfo, sizeof(packInfo),
             "Pack: %s  |  Tablas JSON: %d/17  |  OP MP4: %s  |  Fuente: %s",
             hasManifest ? "OK" : "NO",
             textCount,
             hasMovieEN ? "OK" : "NO",
             fontTitle ? "Amarante OK" : "NO");

    bool running = true;
    while (appletMainLoop() && running) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);

        if (kDown & HidNpadButton_Plus) running = false;
        if (kDown & (HidNpadButton_Down | HidNpadButton_StickLDown)) selected = (selected + 1) % 4;
        if (kDown & (HidNpadButton_Up   | HidNpadButton_StickLUp))   selected = (selected + 3) % 4;

        HidTouchScreenState touch = {0};
        if (hidGetTouchScreenStates(&touch, 1) && touch.count > 0) {
            int tx = touch.touches[0].x;
            int ty = touch.touches[0].y;
            for (int i = 0; i < 4; i++) {
                if (tx >= menuRects[i].x && tx <= menuRects[i].x + menuRects[i].w &&
                    ty >= menuRects[i].y && ty <= menuRects[i].y + menuRects[i].h) {
                    selected = i;
                }
            }
        }

        if (kDown & HidNpadButton_A) {
            if (selected == 3) running = false;
            else if (selected == 0) statusMsg = "Nueva partida lista (Milestone 3: Battle.json y video)";
            else if (selected == 1) statusMsg = "Aun no hay partida guardada en sdmc:/switch/reflux/save.json";
            else if (selected == 2) statusMsg = "Configuracion lista (idioma, volumen y 720p)";
        }

        SDL_SetRenderDrawColor(ren, 28, 12, 26, 255);
        SDL_RenderClear(ren);

        SDL_Rect outer = { 28, 24, 1224, 672 };
        SDL_SetRenderDrawColor(ren, 120, 62, 92, 255);
        SDL_RenderDrawRect(ren, &outer);

        drawText(ren, fontTitle, "DRUNKEN GODDESS", 640, 110, { 232, 82, 148, 255 });
        drawText(ren, fontTitle, "REFLUX",          640, 182, { 245, 224, 236, 255 });
        drawText(ren, fontSmall, "Reflux NX v0.2  -  Motor nativo libnx", 640, 264, { 188, 158, 174, 255 });

        for (int i = 0; i < 4; i++) {
            SDL_Rect r = menuRects[i];
            if (i == selected) {
                SDL_SetRenderDrawColor(ren, 145, 32, 76, 255);
                SDL_RenderFillRect(ren, &r);
                SDL_SetRenderDrawColor(ren, 245, 165, 200, 255);
                SDL_RenderDrawRect(ren, &r);
                drawText(ren, fontMenu, menuItems[i], r.x + r.w / 2, r.y + 8, { 255, 245, 250, 255 });
            } else {
                SDL_SetRenderDrawColor(ren, 18, 10, 18, 220);
                SDL_RenderFillRect(ren, &r);
                SDL_SetRenderDrawColor(ren, 92, 52, 72, 255);
                SDL_RenderDrawRect(ren, &r);
                drawText(ren, fontMenu, menuItems[i], r.x + r.w / 2, r.y + 8, { 215, 120, 155, 255 });
            }
        }

        drawText(ren, fontSmall, statusMsg, 640, 624, { 235, 210, 220, 255 });
        drawText(ren, fontSmall, packInfo,  640, 656, { 170, 220, 180, 255 });

        SDL_RenderPresent(ren);
    }

    if (fontTitle) TTF_CloseFont(fontTitle);
    if (fontMenu)  TTF_CloseFont(fontMenu);
    if (fontSmall) TTF_CloseFont(fontSmall);
    TTF_Quit();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
