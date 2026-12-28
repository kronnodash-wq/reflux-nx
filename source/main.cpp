#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <switch.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sys/stat.h>

static const char* PACK_ROOT = "sdmc:/switch/reflux/Pack";
static const char* SAVE_PATH = "sdmc:/switch/reflux/save.json";

enum Screen {
    SCR_MENU,
    SCR_PLAY,
    SCR_CONFIG,
    SCR_GAMEOVER
};

enum TurnPhase {
    PHASE_PICK_GLASS,
    PHASE_PICK_TARGET,
    PHASE_FEMME_TURN,
    PHASE_ROUND_CLEAR
};

struct Glass {
    int proof;      // 1 = suave, 2 = medio, 3 = fuerte, 4 = Spiritum
    bool empty;
    bool revealed;
};

struct GameState {
    int round;
    int coins;
    int difficulty; // 0 = Normal, 1 = Infierno
    int pDrunk, pMaxDrunk, pCandles;
    int fDrunk, fMaxDrunk, fCandles;
    int cardInspect, cardSober, cardBoost;
    int cursor;     // 0..2 vaso, o 0..1 objetivo
    int chosenGlass;
    int femmeTimer;
    bool playerWonGame;
    TurnPhase phase;
    Glass glasses[3];
    char line1[128];
    char line2[128];
};

static bool fileExists(const char* path) {
    struct stat st;
    return (stat(path, &st) == 0 && (st.st_mode & S_IFDIR) == 0);
}

static bool packFileExists(const char* rel) {
    char full[512];
    snprintf(full, sizeof(full), "%s/%s", PACK_ROOT, rel);
    return fileExists(full);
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

static void fillRoundBox(SDL_Renderer* ren, SDL_Rect r, SDL_Color bg, SDL_Color border) {
    SDL_SetRenderDrawColor(ren, bg.r, bg.g, bg.b, bg.a);
    SDL_RenderFillRect(ren, &r);
    SDL_SetRenderDrawColor(ren, border.r, border.g, border.b, border.a);
    SDL_RenderDrawRect(ren, &r);
}

static bool pointInRect(int x, int y, SDL_Rect r) {
    return (x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h);
}

static void setMsg(GameState& g, const char* l1, const char* l2 = "") {
    snprintf(g.line1, sizeof(g.line1), "%s", l1);
    snprintf(g.line2, sizeof(g.line2), "%s", l2);
}

static void dealGlasses(GameState& g) {
    int base = g.difficulty == 1 ? 2 : 1;
    int pool[3] = { base, base + 1, (rand() % 2 == 0) ? (base + 2) : 4 };
    for (int i = 2; i > 0; i--) {
        int j = rand() % (i + 1);
        int tmp = pool[i]; pool[i] = pool[j]; pool[j] = tmp;
    }
    for (int i = 0; i < 3; i++) {
        g.glasses[i].proof = pool[i];
        g.glasses[i].empty = false;
        g.glasses[i].revealed = false;
    }
    g.cursor = 0;
    g.chosenGlass = -1;
    g.phase = PHASE_PICK_GLASS;
}

static void saveGame(const GameState& g) {
    FILE* f = fopen(SAVE_PATH, "w");
    if (!f) return;
    fprintf(f,
        "{\n"
        "  \"round\": %d,\n"
        "  \"coins\": %d,\n"
        "  \"difficulty\": %d,\n"
        "  \"pCandles\": %d,\n"
        "  \"fCandles\": %d,\n"
        "  \"cardInspect\": %d,\n"
        "  \"cardSober\": %d,\n"
        "  \"cardBoost\": %d\n"
        "}\n",
        g.round, g.coins, g.difficulty,
        g.pCandles, g.fCandles,
        g.cardInspect, g.cardSober, g.cardBoost);
    fclose(f);
}

static bool loadGame(GameState& g) {
    FILE* f = fopen(SAVE_PATH, "r");
    if (!f) return false;
    char buf[512];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    buf[n] = '\0';
    fclose(f);

    auto readInt = [&](const char* key, int def) -> int {
        const char* p = strstr(buf, key);
        if (!p) return def;
        p = strchr(p, ':');
        return p ? atoi(p + 1) : def;
    };

    g.round       = readInt("\"round\"", 1);
    g.coins       = readInt("\"coins\"", 0);
    g.difficulty  = readInt("\"difficulty\"", 0);
    g.pCandles    = readInt("\"pCandles\"", 3);
    g.fCandles    = readInt("\"fCandles\"", 3);
    g.cardInspect = readInt("\"cardInspect\"", 2);
    g.cardSober   = readInt("\"cardSober\"", 1);
    g.cardBoost   = readInt("\"cardBoost\"", 1);
    g.pDrunk = 0; g.pMaxDrunk = g.difficulty == 1 ? 6 : 8;
    g.fDrunk = 0; g.fMaxDrunk = g.difficulty == 1 ? 7 : 6;
    g.playerWonGame = false;
    dealGlasses(g);
    setMsg(g, "Partida cargada. Tu turno: elige un vaso.", "Usa Cruceta/Tactil y A para seleccionar.");
    return true;
}

static void startNewGame(GameState& g, int difficulty) {
    g.round = 1;
    g.coins = 0;
    g.difficulty = difficulty;
    g.pCandles = 3;
    g.fCandles = 3;
    g.pDrunk = 0;
    g.fDrunk = 0;
    g.pMaxDrunk = (difficulty == 1) ? 6 : 8;
    g.fMaxDrunk = (difficulty == 1) ? 7 : 6;
    g.cardInspect = 2;
    g.cardSober = 1;
    g.cardBoost = 1;
    g.playerWonGame = false;
    dealGlasses(g);
    setMsg(g, "Femme: \"Tres vasos, una vida. Elige tu primero, carino.\"",
              "Elige un vaso con Izq/Der o tocandolo, luego pulsa A.");
    saveGame(g);
}

static int glassesLeft(const GameState& g) {
    int c = 0;
    for (int i = 0; i < 3; i++) if (!g.glasses[i].empty) c++;
    return c;
}

static void moveCursorValidGlass(GameState& g, int dir) {
    for (int step = 0; step < 3; step++) {
        g.cursor = (g.cursor + dir + 3) % 3;
        if (!g.glasses[g.cursor].empty) break;
    }
}

static const char* proofLabel(int proof, bool revealed) {
    if (!revealed) return "???";
    if (proof == 1) return "Suave (+1)";
    if (proof == 2) return "Medio (+2)";
    if (proof == 3) return "Fuerte (+3)";
    return "Spiritum (+4)";
}

static Screen resolveDrink(GameState& g, int idx, bool targetIsPlayer) {
    Glass& gl = g.glasses[idx];
    gl.empty = true;
    gl.revealed = true;
    int dmg = gl.proof;

    if (targetIsPlayer) {
        g.pDrunk += dmg;
        char l1[128];
        snprintf(l1, sizeof(l1), "Bebiste un trago de +%d de alcohol!", dmg);
        setMsg(g, l1, g.pDrunk >= g.pMaxDrunk ? "No aguantas mas... pierdes una vela!" : "Aun sigues en pie.");
    } else {
        g.fDrunk += dmg;
        char l1[128];
        snprintf(l1, sizeof(l1), "Femme bebio un trago de +%d de alcohol!", dmg);
        setMsg(g, l1, g.fDrunk >= g.fMaxDrunk ? "Femme pierde el equilibrio y una vela!" : "Femme: \"Nada mal, quiero mas...\"");
    }

    if (g.pDrunk >= g.pMaxDrunk) {
        g.pCandles--;
        g.pDrunk = 0;
        g.fDrunk = 0;
        if (g.pCandles <= 0) {
            g.playerWonGame = false;
            remove(SAVE_PATH);
            return SCR_GAMEOVER;
        }
        g.phase = PHASE_ROUND_CLEAR;
        saveGame(g);
        return SCR_PLAY;
    }

    if (g.fDrunk >= g.fMaxDrunk) {
        g.fCandles--;
        g.coins += 15 + g.round * 5;
        g.pDrunk = 0;
        g.fDrunk = 0;
        if (g.fCandles <= 0) {
            g.playerWonGame = true;
            remove(SAVE_PATH);
            return SCR_GAMEOVER;
        }
        g.round++;
        g.cardInspect++;
        g.phase = PHASE_ROUND_CLEAR;
        saveGame(g);
        return SCR_PLAY;
    }

    if (glassesLeft(g) == 0) {
        g.round++;
        g.coins += 10;
        dealGlasses(g);
        setMsg(g, "Ronda completada: nuevos vasos en la barra.", "Elige tu proximo trago.");
        saveGame(g);
        return SCR_PLAY;
    }

    if (targetIsPlayer) {
        g.phase = PHASE_FEMME_TURN;
        g.femmeTimer = 55;
    } else {
        g.phase = PHASE_PICK_GLASS;
        moveCursorValidGlass(g, 1);
    }
    return SCR_PLAY;
}

static void drawMeter(SDL_Renderer* ren, int x, int y, int w, int h, int val, int maxVal, SDL_Color fill) {
    fillRoundBox(ren, { x, y, w, h }, { 20, 12, 22, 255 }, { 140, 80, 110, 255 });
    if (maxVal <= 0) return;
    int fw = (val * (w - 4)) / maxVal;
    if (fw > w - 4) fw = w - 4;
    if (fw > 0) {
        SDL_Rect inner = { x + 2, y + 2, fw, h - 4 };
        SDL_SetRenderDrawColor(ren, fill.r, fill.g, fill.b, fill.a);
        SDL_RenderFillRect(ren, &inner);
    }
}

static void drawCandles(SDL_Renderer* ren, int x, int y, int count, int total, SDL_Color litColor) {
    for (int i = 0; i < total; i++) {
        SDL_Rect body = { x + i * 28, y + 10, 14, 24 };
        if (i < count) {
            fillRoundBox(ren, body, { 245, 228, 210, 255 }, { 120, 80, 80, 255 });
            SDL_Rect flame = { x + i * 28 + 3, y, 8, 10 };
            SDL_SetRenderDrawColor(ren, litColor.r, litColor.g, litColor.b, 255);
            SDL_RenderFillRect(ren, &flame);
        } else {
            fillRoundBox(ren, body, { 55, 35, 45, 255 }, { 85, 60, 72, 255 });
        }
    }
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
    for (const char* t : tables) if (packFileExists(t)) found++;
    return found;
}

int main(int argc, char* argv[]) {
    srand((unsigned int)time(nullptr));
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
    TTF_Font* fontBig   = loadGameFont("Data/Fonts/Amarante-Regular.ttf", 40);
    if (!fontBig) fontBig = fontTitle;
    TTF_Font* fontMenu  = loadGameFont("Data/Fonts/Oswald-Medium.ttf", 28);
    if (!fontMenu) fontMenu = loadGameFont("Data/Fonts/Jupiteroid-Regular.ttf", 26);
    TTF_Font* fontSmall = loadGameFont("Data/Fonts/Jupiteroid-Regular.ttf", 20);

    const bool hasManifest = packFileExists("manifest.json");
    const bool hasMovieEN  = packFileExists("Movies/Logo/T_PRERENDER_OP_EN.mp4");
    const int textCount    = countTextTables();

    Screen scr = SCR_MENU;
    GameState g = {};
    int menuSel = 0;
    int cfgSel = 0;
    int difficulty = 0;
    const char* menuStatus = "Cruceta / Joy-Con / Tactil  |  A: Elegir  |  +: Salir";
    char packInfo[160];
    snprintf(packInfo, sizeof(packInfo),
             "Pack: %s  |  JSON: %d/17  |  OP MP4: %s  |  Fuente: %s",
             hasManifest ? "OK" : "NO", textCount,
             hasMovieEN ? "OK" : "NO", fontTitle ? "Amarante OK" : "NO");

    const SDL_Rect menuRects[4] = {
        { 490, 340, 300, 52 },
        { 490, 408, 300, 52 },
        { 490, 476, 300, 52 },
        { 490, 544, 300, 52 }
    };
    const char* menuItems[4] = {
        "Nueva partida", "Continuar", "Configuracion", "Salir del juego"
    };

    const SDL_Rect glassRects[3] = {
        { 270, 290, 190, 165 },
        { 545, 290, 190, 165 },
        { 820, 290, 190, 165 }
    };
    const SDL_Rect targetRects[2] = {
        { 340, 340, 270, 70 },
        { 670, 340, 270, 70 }
    };
    const SDL_Rect cardRects[3] = {
        { 190, 560, 270, 74 },
        { 505, 560, 270, 74 },
        { 820, 560, 270, 74 }
    };

    bool prevTouch = false;
    bool running = true;

    while (appletMainLoop() && running) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);

        HidTouchScreenState touch = {0};
        bool touchDown = false;
        int tx = -1, ty = -1;
        if (hidGetTouchScreenStates(&touch, 1) && touch.count > 0) {
            tx = touch.touches[0].x;
            ty = touch.touches[0].y;
            if (!prevTouch) touchDown = true;
            prevTouch = true;
        } else {
            prevTouch = false;
        }

        if (kDown & HidNpadButton_Plus) running = false;

        // ==================== MENU ====================
        if (scr == SCR_MENU) {
            if (kDown & (HidNpadButton_Down | HidNpadButton_StickLDown)) menuSel = (menuSel + 1) % 4;
            if (kDown & (HidNpadButton_Up   | HidNpadButton_StickLUp))   menuSel = (menuSel + 3) % 4;

            bool confirm = (kDown & HidNpadButton_A) != 0;
            if (touchDown) {
                for (int i = 0; i < 4; i++) {
                    if (pointInRect(tx, ty, menuRects[i])) {
                        menuSel = i;
                        confirm = true;
                    }
                }
            }

            if (confirm) {
                if (menuSel == 0) {
                    startNewGame(g, difficulty);
                    scr = SCR_PLAY;
                } else if (menuSel == 1) {
                    if (loadGame(g)) scr = SCR_PLAY;
                    else menuStatus = "No hay partida guardada todavia. Pulsa Nueva partida.";
                } else if (menuSel == 2) {
                    cfgSel = 0;
                    scr = SCR_CONFIG;
                } else if (menuSel == 3) {
                    running = false;
                }
            }

            SDL_SetRenderDrawColor(ren, 28, 12, 26, 255);
            SDL_RenderClear(ren);
            SDL_SetRenderDrawColor(ren, 120, 62, 92, 255);
            SDL_Rect outer = { 28, 24, 1224, 672 };
            SDL_RenderDrawRect(ren, &outer);

            drawText(ren, fontTitle, "DRUNKEN GODDESS", 640, 110, { 232, 82, 148, 255 });
            drawText(ren, fontTitle, "REFLUX",          640, 182, { 245, 224, 236, 255 });
            drawText(ren, fontSmall, "Reflux NX v0.3  -  Jugable en libnx", 640, 264, { 188, 158, 174, 255 });

            for (int i = 0; i < 4; i++) {
                bool sel = (i == menuSel);
                bool dim = (i == 1 && !fileExists(SAVE_PATH));
                fillRoundBox(ren, menuRects[i],
                    sel ? SDL_Color{ 145, 32, 76, 255 } : SDL_Color{ 18, 10, 18, 230 },
                    sel ? SDL_Color{ 245, 165, 200, 255 } : SDL_Color{ 92, 52, 72, 255 });
                drawText(ren, fontMenu, menuItems[i],
                    menuRects[i].x + menuRects[i].w / 2, menuRects[i].y + 8,
                    dim ? SDL_Color{ 120, 90, 105, 255 } :
                    sel ? SDL_Color{ 255, 245, 250, 255 } : SDL_Color{ 215, 120, 155, 255 });
            }

            drawText(ren, fontSmall, menuStatus, 640, 624, { 235, 210, 220, 255 });
            drawText(ren, fontSmall, packInfo,   640, 656, { 170, 220, 180, 255 });
        }

        // ==================== CONFIG ====================
        else if (scr == SCR_CONFIG) {
            if (kDown & HidNpadButton_B) scr = SCR_MENU;
            if (kDown & (HidNpadButton_Down | HidNpadButton_StickLDown)) cfgSel = (cfgSel + 1) % 3;
            if (kDown & (HidNpadButton_Up   | HidNpadButton_StickLUp))   cfgSel = (cfgSel + 2) % 3;

            bool act = (kDown & HidNpadButton_A) != 0;
            SDL_Rect cRects[3] = {
                { 390, 270, 500, 64 },
                { 390, 354, 500, 64 },
                { 390, 438, 500, 64 }
            };
            if (touchDown) {
                for (int i = 0; i < 3; i++) {
                    if (pointInRect(tx, ty, cRects[i])) { cfgSel = i; act = true; }
                }
            }
            if (act) {
                if (cfgSel == 0) difficulty = 1 - difficulty;
                else if (cfgSel == 1) { remove(SAVE_PATH); menuStatus = "Guardado borrado."; }
                else if (cfgSel == 2) scr = SCR_MENU;
            }

            SDL_SetRenderDrawColor(ren, 26, 12, 24, 255);
            SDL_RenderClear(ren);
            SDL_SetRenderDrawColor(ren, 120, 62, 92, 255);
            SDL_Rect outer = { 28, 24, 1224, 672 };
            SDL_RenderDrawRect(ren, &outer);

            drawText(ren, fontBig, "CONFIGURACION", 640, 140, { 232, 82, 148, 255 });
            char dBuf[64];
            snprintf(dBuf, sizeof(dBuf), "Dificultad: %s", difficulty == 0 ? "Normal" : "Infierno");
            const char* cLabels[3] = { dBuf, "Borrar partida guardada", "Volver al menu" };
            for (int i = 0; i < 3; i++) {
                bool sel = (i == cfgSel);
                fillRoundBox(ren, cRects[i],
                    sel ? SDL_Color{ 145, 32, 76, 255 } : SDL_Color{ 20, 12, 22, 255 },
                    sel ? SDL_Color{ 245, 165, 200, 255 } : SDL_Color{ 95, 55, 75, 255 });
                drawText(ren, fontMenu, cLabels[i], 640, cRects[i].y + 14, { 245, 230, 240, 255 });
            }
            drawText(ren, fontSmall, "B: Volver  |  A: Cambiar  |  +: Salir", 640, 640, { 190, 160, 178, 255 });
        }

        // ==================== PLAY ====================
        else if (scr == SCR_PLAY) {
            if (kDown & HidNpadButton_B) {
                if (g.phase == PHASE_PICK_TARGET) {
                    g.phase = PHASE_PICK_GLASS;
                    setMsg(g, "Elige otro vaso o usa una carta.", "");
                } else {
                    saveGame(g);
                    scr = SCR_MENU;
                }
            }

            if (g.phase == PHASE_PICK_GLASS) {
                if (kDown & (HidNpadButton_Right | HidNpadButton_StickLRight)) moveCursorValidGlass(g, 1);
                if (kDown & (HidNpadButton_Left  | HidNpadButton_StickLLeft))  moveCursorValidGlass(g, -1);

                bool pick = (kDown & HidNpadButton_A) != 0;
                if (touchDown) {
                    for (int i = 0; i < 3; i++) {
                        if (!g.glasses[i].empty && pointInRect(tx, ty, glassRects[i])) {
                            g.cursor = i; pick = true;
                        }
                    }
                    if (pointInRect(tx, ty, cardRects[0]) && g.cardInspect > 0) {
                        g.cardInspect--; g.glasses[g.cursor].revealed = true;
                        setMsg(g, "Carta: Inspeccionar", "Viste el grado de alcohol del vaso seleccionado.");
                    } else if (pointInRect(tx, ty, cardRects[1]) && g.cardSober > 0) {
                        g.cardSober--; g.pDrunk -= 3; if (g.pDrunk < 0) g.pDrunk = 0;
                        setMsg(g, "Carta: Agua fria (-3)", "Bajaste tu nivel de ebriedad.");
                    } else if (pointInRect(tx, ty, cardRects[2]) && g.cardBoost > 0) {
                        g.cardBoost--; g.glasses[g.cursor].proof += 2;
                        setMsg(g, "Carta: Doble shot (+2)", "Potenciaste el vaso seleccionado.");
                    }
                }
                if ((kDown & HidNpadButton_L) && g.cardInspect > 0 && !g.glasses[g.cursor].empty) {
                    g.cardInspect--; g.glasses[g.cursor].revealed = true;
                    setMsg(g, "Carta: Inspeccionar", "Viste el grado de alcohol del vaso seleccionado.");
                }
                if ((kDown & HidNpadButton_X) && g.cardSober > 0) {
                    g.cardSober--; g.pDrunk -= 3; if (g.pDrunk < 0) g.pDrunk = 0;
                    setMsg(g, "Carta: Agua fria (-3)", "Bajaste tu nivel de ebriedad.");
                }
                if ((kDown & HidNpadButton_R) && g.cardBoost > 0 && !g.glasses[g.cursor].empty) {
                    g.cardBoost--; g.glasses[g.cursor].proof += 2;
                    setMsg(g, "Carta: Doble shot (+2)", "Potenciaste el vaso seleccionado.");
                }

                if (pick && !g.glasses[g.cursor].empty) {
                    g.chosenGlass = g.cursor;
                    g.cursor = 1; // Por defecto: darselo a Femme
                    g.phase = PHASE_PICK_TARGET;
                    setMsg(g, "Quien se bebe este vaso?", "Izq: Tu mismo  |  Der: Darselo a Femme  |  B: Cancelar");
                }
            }
            else if (g.phase == PHASE_PICK_TARGET) {
                if (kDown & (HidNpadButton_Left | HidNpadButton_StickLLeft))  g.cursor = 0;
                if (kDown & (HidNpadButton_Right | HidNpadButton_StickLRight)) g.cursor = 1;
                bool confirm = (kDown & HidNpadButton_A) != 0;
                if (touchDown) {
                    if (pointInRect(tx, ty, targetRects[0])) { g.cursor = 0; confirm = true; }
                    if (pointInRect(tx, ty, targetRects[1])) { g.cursor = 1; confirm = true; }
                }
                if (confirm) {
                    scr = resolveDrink(g, g.chosenGlass, g.cursor == 0);
                }
            }
            else if (g.phase == PHASE_FEMME_TURN) {
                if (--g.femmeTimer <= 0) {
                    int idx = -1;
                    for (int i = 0; i < 3; i++) if (!g.glasses[i].empty) { idx = i; break; }
                    if (idx >= 0) {
                        bool givePlayer = (rand() % 100) < 60;
                        scr = resolveDrink(g, idx, givePlayer);
                    } else {
                        dealGlasses(g);
                    }
                }
            }
            else if (g.phase == PHASE_ROUND_CLEAR) {
                if ((kDown & HidNpadButton_A) || touchDown) {
                    dealGlasses(g);
                    setMsg(g, "Nueva ronda en la barra.", "Elige un vaso para continuar.");
                }
            }

            // Render mesa del bar
            SDL_SetRenderDrawColor(ren, 24, 10, 22, 255);
            SDL_RenderClear(ren);
            SDL_SetRenderDrawColor(ren, 115, 58, 86, 255);
            SDL_Rect outer = { 20, 18, 1240, 684 };
            SDL_RenderDrawRect(ren, &outer);

            // HUD Superior (Jugador vs Femme)
            char hudTop[128];
            snprintf(hudTop, sizeof(hudTop), "RONDA %d   |   MONEDAS: %d   |   %s",
                     g.round, g.coins, g.difficulty == 0 ? "NORMAL" : "INFIERNO");
            drawText(ren, fontSmall, hudTop, 640, 34, { 235, 200, 145, 255 });

            drawText(ren, fontMenu, "TU", 120, 74, { 160, 225, 255, 255 }, false);
            drawMeter(ren, 120, 112, 340, 26, g.pDrunk, g.pMaxDrunk, { 95, 205, 245, 255 });
            char pTxt[64]; snprintf(pTxt, sizeof(pTxt), "Ebriedad: %d/%d", g.pDrunk, g.pMaxDrunk);
            drawText(ren, fontSmall, pTxt, 120, 146, { 220, 220, 235, 255 }, false);
            drawCandles(ren, 355, 72, g.pCandles, 3, { 120, 220, 255, 255 });

            drawText(ren, fontMenu, "FEMME SOULE", 820, 74, { 245, 110, 170, 255 }, false);
            drawMeter(ren, 820, 112, 340, 26, g.fDrunk, g.fMaxDrunk, { 232, 72, 138, 255 });
            char fTxt[64]; snprintf(fTxt, sizeof(fTxt), "Ebriedad: %d/%d", g.fDrunk, g.fMaxDrunk);
            drawText(ren, fontSmall, fTxt, 820, 146, { 240, 205, 220, 255 }, false);
            drawCandles(ren, 1055, 72, g.fCandles, 3, { 255, 110, 160, 255 });

            // Caja de diálogo
            fillRoundBox(ren, { 120, 188, 1040, 82 }, { 14, 8, 16, 230 }, { 130, 70, 100, 255 });
            drawText(ren, fontMenu, g.line1, 640, 198, { 255, 238, 245, 255 });
            drawText(ren, fontSmall, g.line2, 640, 236, { 205, 175, 190, 255 });

            // Vasos o selector de objetivo
            if (g.phase == PHASE_PICK_TARGET) {
                fillRoundBox(ren, targetRects[0],
                    g.cursor == 0 ? SDL_Color{ 45, 115, 160, 255 } : SDL_Color{ 22, 18, 30, 255 },
                    g.cursor == 0 ? SDL_Color{ 180, 235, 255, 255 } : SDL_Color{ 90, 70, 95, 255 });
                drawText(ren, fontMenu, "Beber yo mismo", targetRects[0].x + 135, targetRects[0].y + 18, { 255, 255, 255, 255 });

                fillRoundBox(ren, targetRects[1],
                    g.cursor == 1 ? SDL_Color{ 155, 36, 82, 255 } : SDL_Color{ 22, 18, 30, 255 },
                    g.cursor == 1 ? SDL_Color{ 255, 185, 215, 255 } : SDL_Color{ 90, 70, 95, 255 });
                drawText(ren, fontMenu, "Darselo a Femme", targetRects[1].x + 135, targetRects[1].y + 18, { 255, 255, 255, 255 });
            } else {
                for (int i = 0; i < 3; i++) {
                    bool sel = (g.phase == PHASE_PICK_GLASS && i == g.cursor && !g.glasses[i].empty);
                    SDL_Color bg = g.glasses[i].empty ? SDL_Color{ 20, 14, 20, 180 } :
                                   sel ? SDL_Color{ 115, 34, 68, 255 } : SDL_Color{ 36, 18, 34, 255 };
                    SDL_Color bd = sel ? SDL_Color{ 255, 195, 220, 255 } : SDL_Color{ 110, 68, 92, 255 };
                    fillRoundBox(ren, glassRects[i], bg, bd);

                    char title[32]; snprintf(title, sizeof(title), "VASO %d", i + 1);
                    drawText(ren, fontMenu, title, glassRects[i].x + 95, glassRects[i].y + 16, { 245, 230, 240, 255 });
                    if (g.glasses[i].empty) {
                        drawText(ren, fontSmall, "Vacio", glassRects[i].x + 95, glassRects[i].y + 82, { 130, 110, 120, 255 });
                    } else {
                        // Dibujo simple de copa
                        SDL_Rect drink = { glassRects[i].x + 65, glassRects[i].y + 62, 60, 56 };
                        SDL_Color col = g.glasses[i].revealed ?
                            (g.glasses[i].proof >= 3 ? SDL_Color{ 235, 65, 110, 255 } : SDL_Color{ 95, 210, 195, 255 }) :
                            SDL_Color{ 165, 95, 155, 255 };
                        fillRoundBox(ren, drink, col, { 255, 235, 245, 255 });
                        drawText(ren, fontSmall, proofLabel(g.glasses[i].proof, g.glasses[i].revealed),
                                 glassRects[i].x + 95, glassRects[i].y + 128, { 245, 230, 210, 255 });
                    }
                }
            }

            if (g.phase == PHASE_ROUND_CLEAR) {
                fillRoundBox(ren, { 410, 480, 460, 54 }, { 145, 32, 76, 255 }, { 255, 195, 220, 255 });
                drawText(ren, fontMenu, "Pulsa A / Toca para siguiente ronda", 640, 490, { 255, 255, 255, 255 });
            }

            // Cartas de truco abajo
            char c0[48], c1[48], c2[48];
            snprintf(c0, sizeof(c0), "[L] Inspeccionar (%d)", g.cardInspect);
            snprintf(c1, sizeof(c1), "[X] Agua fria -3 (%d)", g.cardSober);
            snprintf(c2, sizeof(c2), "[R] Doble shot +2 (%d)", g.cardBoost);
            const char* cTitles[3] = { c0, c1, c2 };
            int cCounts[3] = { g.cardInspect, g.cardSober, g.cardBoost };
            for (int i = 0; i < 3; i++) {
                fillRoundBox(ren, cardRects[i],
                    cCounts[i] > 0 ? SDL_Color{ 48, 22, 46, 255 } : SDL_Color{ 22, 14, 22, 200 },
                    cCounts[i] > 0 ? SDL_Color{ 210, 145, 185, 255 } : SDL_Color{ 75, 50, 65, 255 });
                drawText(ren, fontSmall, cTitles[i], cardRects[i].x + 135, cardRects[i].y + 24,
                         cCounts[i] > 0 ? SDL_Color{ 255, 238, 245, 255 } : SDL_Color{ 125, 100, 115, 255 });
            }

            drawText(ren, fontSmall, "A: Elegir  |  B: Menu/Guardar  |  +: Salir", 640, 656, { 185, 158, 174, 255 });
        }

        // ==================== GAMEOVER ====================
        else if (scr == SCR_GAMEOVER) {
            if ((kDown & (HidNpadButton_A | HidNpadButton_B)) || touchDown) {
                scr = SCR_MENU;
            }
            SDL_SetRenderDrawColor(ren, 22, 8, 20, 255);
            SDL_RenderClear(ren);
            SDL_SetRenderDrawColor(ren, 140, 65, 98, 255);
            SDL_Rect outer = { 28, 24, 1224, 672 };
            SDL_RenderDrawRect(ren, &outer);

            drawText(ren, fontTitle, g.playerWonGame ? "VICTORIA!" : "CAISTE...", 640, 200,
                     g.playerWonGame ? SDL_Color{ 150, 245, 195, 255 } : SDL_Color{ 245, 90, 125, 255 });
            char sum[128];
            snprintf(sum, sizeof(sum), "Rondas: %d   |   Monedas: %d", g.round, g.coins);
            drawText(ren, fontMenu, sum, 640, 320, { 245, 230, 240, 255 });
            drawText(ren, fontSmall,
                     g.playerWonGame ? "Femme: \"Esta bien, ganaste... por ahora.\""
                                     : "Femme: \"Te dije que no aguantabas, carino.\"",
                     640, 388, { 232, 165, 195, 255 });
            drawText(ren, fontMenu, "Pulsa A o toca para volver al menu", 640, 500, { 220, 210, 225, 255 });
        }

        SDL_RenderPresent(ren);
    }

    if (fontTitle) TTF_CloseFont(fontTitle);
    if (fontBig)   TTF_CloseFont(fontBig);
    if (fontMenu)  TTF_CloseFont(fontMenu);
    if (fontSmall) TTF_CloseFont(fontSmall);
    TTF_Quit();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
