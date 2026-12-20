#include "Tate.hpp"
#include "GameWindow.hpp"
#include "AnmManager.hpp"
#include "Player.hpp"
#include "GameErrorContext.hpp"
#include "ScreenEffect.hpp"
#include "SoundPlayer.hpp"
#include "Stage.hpp"
#include "Supervisor.hpp"
#include "ZunMath.hpp"
#include "graphics/FixedFunctionGL.hpp"
#include "graphics/Software.hpp"
#include "graphics/WebGL.hpp"
#include "i18n.hpp"
#include "utils.hpp"

#include "graphics/GLFunc.hpp"
#include "FieldLock.hpp"

#include <SDL2/SDL.h>
#include <SDL2/SDL_timer.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

GameWindow g_GameWindow;
GfxInterface *g_GfxBackend;
i32 g_TickCountToEffectiveFramerate;
f64 g_LastFrameTime;

#define FRAME_TIME (1000. / 60.)
// mister: a frame's time in ms: 1000/60, or the field lock's after the last present (FieldLock.cpp: the frames held at
//   their place in the CRT's field, at its rate, with vsync off)
static f64 s_FrameTime = FRAME_TIME;

static const struct
{
    const char *name;
    GfxInterface *(*TryInit)();
} s_RenderBackends[] = {{"GL 2.1 / GL ES 2.0 / WebGL", WebGL::Create},
                        {"Fixed function GL(ES)", FixedFunctionGL::Init},
                        {"Software fallback (VERY SLOW)", Software::Init}};

// mister: TH06_FRAMESTATS=N (a test hook): every N presented frames, one line on stderr with the frame rate and where
//   the game thread's time went, in ms per frame: calc (the calc chain and sounds), draw (the draw chain and its
//   vertex flush: the GL calls), present (the swap: waits when the driver is behind or vsync is on), and the frames
//   whose work (calc + draw + present) took longer than a 60 Hz frame. Wall: the time between presents.
static u32 s_StatsEvery = 0xFFFFFFFF;
static u64 s_StatsCalc, s_StatsDraw, s_StatsPresent, s_StatsWorkMax, s_StatsFrameWork, s_StatsWallStart;
static u32 s_StatsFrames, s_StatsSlow;
static u64 s_BombWork, s_BombMax, s_BombCalc, s_BombDraw;
static u32 s_BombFrames, s_BombSlow;
static u64 s_FrameCalc, s_FrameDraw;
static u64 StatsNow()
{
    return SDL_GetPerformanceCounter();
}
static double StatsMs(u64 t)
{
    return t * 1000.0 / (double)SDL_GetPerformanceFrequency();
}
static void StatsPresented(u64 presentTime)
{
    s_StatsPresent += presentTime;
    s_StatsFrameWork += presentTime;
    if (g_Player.bombInfo.isInUse)
    {
        // frames with a bomb going, apart as well (also counted in the totals)
        s_BombFrames++;
        s_BombWork += s_StatsFrameWork;
        s_BombCalc += s_FrameCalc;
        s_BombDraw += s_FrameDraw;
        s_BombMax = std::max(s_BombMax, s_StatsFrameWork);
        s_BombSlow += StatsMs(s_StatsFrameWork) > 1000.0 / 60.0;
    }
    s_FrameCalc = s_FrameDraw = 0;
    if (s_StatsFrameWork > s_StatsWorkMax)
    {
        s_StatsWorkMax = s_StatsFrameWork;
    }
    if (StatsMs(s_StatsFrameWork) > 1000.0 / 60.0)
    {
        s_StatsSlow++;
    }
    s_StatsFrameWork = 0;
    if (++s_StatsFrames < s_StatsEvery)
    {
        return;
    }
    const u64 now = StatsNow();
    const double n = s_StatsFrames, wall = StatsMs(now - s_StatsWallStart);
    std::fprintf(stderr,
                 "th06 stats %u frames: %.2f fps, wall %.2f ms/frame, work %.2f ms/frame (calc %.2f, draw %.2f, "
                 "present %.2f), max %.2f, %u over 16.7, sound gaps %u\n",
                 s_StatsFrames, n * 1000.0 / wall, wall / n, StatsMs(s_StatsCalc + s_StatsDraw + s_StatsPresent) / n,
                 StatsMs(s_StatsCalc) / n, StatsMs(s_StatsDraw) / n, StatsMs(s_StatsPresent) / n,
                 StatsMs(s_StatsWorkMax), s_StatsSlow, g_AudioUnderruns.exchange(0));
    std::fprintf(stderr, "th06 stats gl per frame: %.1f draws, %.0f vertices, %.1f binds, %.2f uploads (%.0f pixels)\n",
                 g_GlCounts.draws / n, g_GlCounts.vertices / n, g_GlCounts.binds / n, g_GlCounts.uploads / n,
                 g_GlCounts.uploadPixels / n);
    g_GlCounts = GlCounts();
    if (s_BombFrames)
    {
        std::fprintf(stderr,
                     "th06 stats bomb frames %u of them: work %.2f ms/frame (calc %.2f, draw %.2f), max %.2f, %u over "
                     "16.7\n",
                     s_BombFrames, StatsMs(s_BombWork) / s_BombFrames, StatsMs(s_BombCalc) / s_BombFrames,
                     StatsMs(s_BombDraw) / s_BombFrames, StatsMs(s_BombMax), s_BombSlow);
    }
    s_BombWork = s_BombMax = s_BombCalc = s_BombDraw = 0;
    s_BombFrames = s_BombSlow = 0;
    s_StatsCalc = s_StatsDraw = s_StatsPresent = s_StatsWorkMax = 0;
    s_StatsFrames = s_StatsSlow = 0;
    s_StatsWallStart = now;
}

RenderResult GameWindow::Render()
{
    i32 res;
    f64 slowdown;
    ZunViewport viewport;
    f64 delta;
    u32 curtime;

    if (this->lastActiveAppValue == 0)
    {
        return RENDER_RESULT_KEEP_RUNNING;
    }

    if (this->curFrame == 0)
    {
    RUN_CHAINS:
        u64 statsT0 = StatsNow();
        Tate::BeginFrame();
        if (g_Supervisor.cfg.frameskipConfig <= this->curFrame)
        {
            if (g_Supervisor.RedrawWholeFrame())
            {
                viewport.x = 0;
                viewport.y = 0;
                viewport.width = GAME_WINDOW_WIDTH;
                viewport.height = GAME_WINDOW_HEIGHT;
                viewport.minZ = 0.0;
                viewport.maxZ = 1.0;
                viewport.Set();
                g_GfxBackend->SetClearColor(
                    ((g_Stage.skyFog.color >> 16) & 0xFF) / 255.0f, ((g_Stage.skyFog.color >> 8) & 0xFF) / 255.0f,
                    (g_Stage.skyFog.color & 0xFF) / 255.0f, (g_Stage.skyFog.color >> 24) / 255.0f);
                g_GfxBackend->Clear(CLEAR_COLOR_BUFFER | CLEAR_DEPTH_BUFFER);
                g_AnmManager->SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
                g_Supervisor.viewport.Set();
            }

            g_AnmManager->ClearVertexBuffer();
            g_AnmManager->flushesThisFrame = 0;
            g_Chain.RunDrawChain();
            g_AnmManager->SetCurrentTexture(0);
        }

        g_AnmManager->FlushVertexBuffer();
        u64 statsT1 = StatsNow();
        s_StatsDraw += statsT1 - statsT0;
        s_FrameDraw += statsT1 - statsT0;
        g_Supervisor.viewport.x = 0;
        g_Supervisor.viewport.y = 0;
        g_Supervisor.viewport.width = GAME_WINDOW_WIDTH;
        g_Supervisor.viewport.height = GAME_WINDOW_HEIGHT;
        g_AnmManager->SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
        g_Supervisor.viewport.Set();
        res = g_Chain.RunCalcChain();
        g_SoundPlayer.PlaySounds();
        s_StatsCalc += StatsNow() - statsT1;
        s_FrameCalc += StatsNow() - statsT1;
        s_StatsFrameWork += StatsNow() - statsT0;

        if (res == 0)
        {
            return RENDER_RESULT_EXIT_SUCCESS;
        }
        if (res == -1)
        {
            return RENDER_RESULT_EXIT_ERROR;
        }
        this->curFrame++;
    }

    // mister: test hook TH06_FAST=1: no wait between frames (a PC test runs as fast as it can; the game is the same)
    static const bool fastHook = std::getenv("TH06_FAST") != NULL;
    if ((g_Supervisor.cfg.windowed || g_Supervisor.ShouldRunAt60Fps()) && !fastHook)
    {
        FieldLock::Start();
        if (this->curFrame != 0)
        {
            g_Supervisor.framerateMultiplier = 1.0;
            slowdown = SDL_GetTicks();
            if (slowdown < g_LastFrameTime)
            {
                g_LastFrameTime = slowdown;
            }
            delta = std::fabs(slowdown - g_LastFrameTime);
            if (delta >= s_FrameTime)
            {
                do
                {
                    g_LastFrameTime += s_FrameTime;
                    delta -= s_FrameTime;
                } while (delta >= s_FrameTime);

                if (g_Supervisor.cfg.frameskipConfig < this->curFrame)
                    goto I_HAVE_NO_CLUE_WHY_BUT_I_MUST_JUMP_HERE;
                goto RUN_CHAINS;
            }
            // mister: the wait for the next frame's time sleeps instead of spinning through the main loop (that spin
            //   took a whole CPU from the sound and the GPU driver's threads); woken a millisecond early
            if (s_FrameTime - delta > 2.0)
            {
                SDL_Delay((u32)(s_FrameTime - delta) - 1);
            }
        }
    }
    else
    {
        if (g_Supervisor.cfg.frameskipConfig >= this->curFrame)
        {
            Present();
            goto RUN_CHAINS;
        }

    I_HAVE_NO_CLUE_WHY_BUT_I_MUST_JUMP_HERE:
        Present();
        s_FrameTime = FieldLock::NextFrameSeconds() * 1000.0;
        if (g_Supervisor.framerateMultiplier == 0.f)
        {
            if (2 <= g_TickCountToEffectiveFramerate)
            {
                curtime = SDL_GetTicks();
                if (curtime < g_Supervisor.lastFrameTime)
                {
                    g_Supervisor.lastFrameTime = curtime;
                }
                delta = curtime - g_Supervisor.lastFrameTime;
                delta = (delta * 60.) / 2. / 1000.;
                delta /= (g_Supervisor.cfg.frameskipConfig + 1);
                if (delta >= .865)
                {
                    delta = 1.0;
                }
                else if (delta >= .6)
                {
                    delta = 0.8;
                }
                else
                {
                    delta = 0.5;
                }
                g_Supervisor.effectiveFramerateMultiplier = delta;
                g_Supervisor.lastFrameTime = curtime;
                g_TickCountToEffectiveFramerate = 0;
            }
        }
        else
        {
            g_Supervisor.effectiveFramerateMultiplier = g_Supervisor.framerateMultiplier;
        }
        this->curFrame = 0;
        g_TickCountToEffectiveFramerate = g_TickCountToEffectiveFramerate + 1;
    }
    return RENDER_RESULT_KEEP_RUNNING;
}

// mister: test hooks, set by environment (none: the game as upstream).
//   TH06_RENDERER=webgl|ff|soft  start with that backend only (the MiSTer's Pinedra GL is fixed function: ff)
//   TH06_SHOT=N[,N...]           after frame N (counted at each present) the GL back buffer is saved as
//                                TH06_SHOT_DIR/shot-N.bmp (TH06_SHOT_DIR default: the game folder), before the swap
static u32 s_PresentCount;

static void ShotIfAsked()
{
    const char *list = std::getenv("TH06_SHOT");
    if (list == NULL || g_glFuncTable.glReadPixels == NULL)
    {
        return;
    }
    s_PresentCount++;
    for (const char *p = list; *p != '\0';)
    {
        char *end;
        unsigned long n = std::strtoul(p, &end, 10);
        if (end == p)
        {
            break;
        }
        if (n == s_PresentCount)
        {
            const i32 w = GAME_WINDOW_WIDTH_REAL, h = GAME_WINDOW_HEIGHT_REAL;
            std::vector<u8> rows(w * h * 4), flipped(w * h * 4);
            g_glFuncTable.glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rows.data());
            for (i32 y = 0; y < h; y++)
            {
                std::memcpy(&flipped[y * w * 4], &rows[(h - 1 - y) * w * 4], w * 4);
            }
            SDL_Surface *s =
                SDL_CreateRGBSurfaceWithFormatFrom(flipped.data(), w, h, 32, w * 4, SDL_PIXELFORMAT_ABGR8888);
            const char *dir = std::getenv("TH06_SHOT_DIR");
            char path[512];
            std::snprintf(path, sizeof(path), "%s/shot-%lu.bmp", dir ? dir : ".", n);
            if (s != NULL)
            {
                std::printf("TH06_SHOT %s: %s\n", path, SDL_SaveBMP(s, path) == 0 ? "saved" : SDL_GetError());
                SDL_FreeSurface(s);
            }
        }
        p = *end == ',' ? end + 1 : end;
    }
}

void GameWindow::Present()
{
    u64 statsT0 = StatsNow();
    ShotIfAsked();
    statsT0 = StatsNow(); // a test picture's read-back and save are not the game's time
    // In D3D, this was done after the present call, but SDL makes no guarantees
    // about the color buffer state immediately after a swap, so it has to be moved to be before it
    g_AnmManager->TakeScreenshotIfRequested();
    if (g_Supervisor.unk198 != 0)
    {
        g_Supervisor.unk198--;
    }

    g_GfxBackend->SwapBuffers();
    StatsPresented(StatsNow() - statsT0);

    return;
}

void GameWindow::CreateGameWindow()
{
    SDL_Init(SDL_INIT_GAMECONTROLLER);

    const char *statsEvery = std::getenv("TH06_FRAMESTATS");
    if (statsEvery != NULL && std::atoi(statsEvery) > 0)
    {
        s_StatsEvery = std::atoi(statsEvery);
    }
    s_StatsWallStart = StatsNow();

    const char *only = std::getenv("TH06_RENDERER");
    static const char *const onlyNames[] = {"webgl", "ff", "soft"};
    for (u32 i = 0; i < ARRAY_SIZE(s_RenderBackends); i++)
    {
        if (only != NULL && std::strcmp(only, onlyNames[i]) != 0)
        {
            continue;
        }
        g_GfxBackend = s_RenderBackends[i].TryInit();
        if (g_GfxBackend)
        {
            utils::DebugPrint2("Using renderer backend %s", s_RenderBackends[i].name);
            break;
        }
        utils::DebugPrint2("Renderer creation for backend %s failed", s_RenderBackends[i].name);
    }

    g_GameWindow.lastActiveAppValue = 1;
}

// LRESULT __stdcall GameWindow::WindowProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
// {
//     switch (uMsg)
//     {
//     case 0x3c9:
//         if (g_Supervisor.midiOutput != NULL)
//         {
//             g_Supervisor.midiOutput->UnprepareHeader((LPMIDIHDR)lParam);
//         }
//         break;
//     case WM_ACTIVATEAPP:
//         g_GameWindow.lastActiveAppValue = wParam;
//         if (g_GameWindow.lastActiveAppValue != 0)
//         {
//             g_GameWindow.isAppActive = 0;
//         }
//         else
//         {
//             g_GameWindow.isAppActive = 1;
//         }
//         break;
//     case WM_SETCURSOR:
//         if (!g_Supervisor.cfg.windowed)
//         {
//             if (g_GameWindow.isAppActive != 0)
//             {
//                 SetCursor(LoadCursorA(NULL, IDC_ARROW));
//                 ShowCursor(1);
//             }
//             else
//             {
//                 ShowCursor(0);
//                 SetCursor((HCURSOR)0x0);
//             }
//         }
//         else
//         {
//             SetCursor(LoadCursorA(NULL, IDC_ARROW));
//             ShowCursor(1);
//         }
//
//         return 1;
//     case WM_CLOSE:
//         g_GameWindow.isAppClosing = 1;
//         return 1;
//     }
//     return DefWindowProcA(hWnd, uMsg, wParam, lParam);
// }

ZunResult GameWindow::InitD3dRendering()
{
    if (!g_GfxBackend)
    {
        g_GameErrorContext.Fatal(TH_ERR_D3D_INIT_FAILED);
        return ZUN_ERROR;
    }
    //    u8 using_d3d_hal;
    //    D3DPRESENT_PARAMETERS present_params;
    //    D3DDISPLAYMODE display_mode;
    ZunVec3 eye;
    ZunVec3 at;
    ZunVec3 up;
    f32 half_width;
    f32 half_height;
    f32 aspect_ratio;
    f32 field_of_view_y;
    f32 camera_distance;

    // OpenGL considers textures to be incomplete if the bound texture has no image defined
    // Incomplete textures result in texturing being turned off, but EoSD has places where it
    // uses the texturing engine to color fragments without using the texture itself. The dummy
    // texture is necessary to ensure the texture can't be considered incomplete in these cases.
    g_AnmManager->CreateTextureObject();
    g_AnmManager->dummyTextureHandle = g_AnmManager->currentTextureHandle;
    g_GfxBackend->SetTextureImage(1, 1, PIXEL_RGBA, PIXEL_UNSIGNED_BYTE, NULL);

    //    using_d3d_hal = 1;
    //    std::memset(&present_params, 0, sizeof(D3DPRESENT_PARAMETERS));
    //    g_Supervisor.d3dIface->GetAdapterDisplayMode(D3DADAPTER_DEFAULT, &display_mode);
    if (!g_Supervisor.cfg.windowed)
    {
        if ((((g_Supervisor.cfg.opts >> GCOS_FORCE_16BIT_COLOR_MODE) & 1) == 1))
        {
            //            present_params.BackBufferFormat = D3DFMT_R5G6B5;
            g_Supervisor.cfg.colorMode16bit = 1;
        }
        else if (g_Supervisor.cfg.colorMode16bit == 0xff)
        {
            //            if ((display_mode.Format == D3DFMT_X8R8G8B8) || (display_mode.Format == D3DFMT_A8R8G8B8))
            //            {
            //                present_params.BackBufferFormat = D3DFMT_X8R8G8B8;
            g_Supervisor.cfg.colorMode16bit = 0;
            g_GameErrorContext.Log(TH_ERR_SCREEN_INIT_32BITS);
            //            }
            //            else
            //            {
            //                present_params.BackBufferFormat = D3DFMT_R5G6B5;
            //                g_Supervisor.cfg.colorMode16bit = 1;
            //                GameErrorContext::Log(&g_GameErrorContext, TH_ERR_SCREEN_INIT_16BITS);
            //            }
        }
        //        else if (g_Supervisor.cfg.colorMode16bit == 0)
        //        {
        //            present_params.BackBufferFormat = D3DFMT_X8R8G8B8;
        //        }
        //        else
        //        {
        //            present_params.BackBufferFormat = D3DFMT_R5G6B5;
        //        }
        if (!((g_Supervisor.cfg.opts >> GCOS_FORCE_60FPS) & 1))
        {

            //            present_params.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_ONE;
        }
        else
        {
            //            present_params.FullScreen_RefreshRateInHz = 60;
            //            present_params.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_ONE;
            //            GameErrorContext::Log(&g_GameErrorContext, TH_ERR_SET_REFRESH_RATE_60HZ);
        }

        //        if (g_Supervisor.cfg.frameskipConfig == 0)
        //        {
        //            present_params.SwapEffect = D3DSWAPEFFECT_FLIP;
        //        }
        //        else
        //        {
        //            present_params.SwapEffect = D3DSWAPEFFECT_COPY_VSYNC;
        //        }
    }
    //    else
    //    {
    //        present_params.BackBufferFormat = display_mode.Format;
    //        present_params.SwapEffect = D3DSWAPEFFECT_COPY;
    //        present_params.Windowed = 1;
    //    }
    //    present_params.BackBufferWidth = GAME_WINDOW_WIDTH;
    //    present_params.BackBufferHeight = GAME_WINDOW_HEIGHT;
    //    present_params.EnableAutoDepthStencil = true;
    //    present_params.AutoDepthStencilFormat = D3DFMT_D16;
    //    present_params.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;

    g_Supervisor.vsyncEnabled = 1;

    g_Supervisor.lockableBackbuffer = 1;
    //    memcpy(&g_Supervisor.presentParameters, &present_params, sizeof(D3DPRESENT_PARAMETERS));
    //    for (;;)
    //    {
    //        if (((g_Supervisor.cfg.opts >> GCOS_REFERENCE_RASTERIZER_MODE) & 1) != 0)
    //        {
    //            goto REFERENCE_RASTERIZER_MODE;
    //        }
    //        else
    //        {
    //            if (g_Supervisor.d3dIface->CreateDevice(0, D3DDEVTYPE_HAL, g_GameWindow.window,
    //                                                    D3DCREATE_HARDWARE_VERTEXPROCESSING, &present_params,
    //                                                    &g_Supervisor.d3dDevice) < 0)
    //            {
    //                GameErrorContext::Log(&g_GameErrorContext, TH_ERR_TL_HAL_UNAVAILABLE);
    //                if (g_Supervisor.d3dIface->CreateDevice(0, D3DDEVTYPE_HAL, g_GameWindow.window,
    //                                                        D3DCREATE_SOFTWARE_VERTEXPROCESSING, &present_params,
    //                                                        &g_Supervisor.d3dDevice) < 0)
    //                {
    //                    GameErrorContext::Log(&g_GameErrorContext, TH_ERR_HAL_UNAVAILABLE);
    //                REFERENCE_RASTERIZER_MODE:
    //                    if (g_Supervisor.d3dIface->CreateDevice(0, D3DDEVTYPE_REF, g_GameWindow.window,
    //                                                            D3DCREATE_SOFTWARE_VERTEXPROCESSING, &present_params,
    //                                                            &g_Supervisor.d3dDevice) < 0)
    //                    {
    //                        if (((g_Supervisor.cfg.opts >> GCOS_FORCE_60FPS) & 1) != 0 && !g_Supervisor.vsyncEnabled)
    //                        {
    //                            GameErrorContext::Log(&g_GameErrorContext,
    //                            TH_ERR_CANT_CHANGE_REFRESH_RATE_FORCE_VSYNC);
    //                            present_params.FullScreen_RefreshRateInHz = 0;
    //                            g_Supervisor.vsyncEnabled = 1;
    //                            present_params.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    //                            continue;
    //                        }
    //                        else
    //                        {
    //                            if (present_params.Flags == D3DPRESENTFLAG_LOCKABLE_BACKBUFFER)
    //                            {
    //                                GameErrorContext::Log(&g_GameErrorContext, TH_ERR_BACKBUFFER_NONLOCKED);
    //                                present_params.Flags = 0;
    //                                g_Supervisor.lockableBackbuffer = 0;
    //                                continue;
    //                            }
    //                            else
    //                            {
    //                                GameErrorContext::Fatal(&g_GameErrorContext, TH_ERR_D3D_INIT_FAILED);
    //                                if (g_Supervisor.d3dIface != NULL)
    //                                {
    //                                    g_Supervisor.d3dIface->Release();
    //                                    g_Supervisor.d3dIface = NULL;
    //                                }
    //                                return 1;
    //                            }
    //                        }
    //                    }
    //                    else
    //                    {
    //                        GameErrorContext::Log(&g_GameErrorContext, TH_USING_REF_MODE);
    //                        g_Supervisor.hasD3dHardwareVertexProcessing = 0;
    //                        using_d3d_hal = 0;
    //                    }
    //                }
    //                else
    //                {
    //                    GameErrorContext::Log(&g_GameErrorContext, TH_USING_HAL_MODE);
    //                    g_Supervisor.hasD3dHardwareVertexProcessing = 0;
    //                }
    //            }
    //            else
    //            {
    //                GameErrorContext::Log(&g_GameErrorContext, TH_USING_TL_HAL_MODE);
    //                g_Supervisor.hasD3dHardwareVertexProcessing = 1;
    //            }
    //            break;
    //        }
    //    }

    // Camera set up so that at z = 0.0, world coordinates map exactly to (quadrant 4) window coordinates

    half_width = (float)GAME_WINDOW_WIDTH / 2.0;
    half_height = (float)GAME_WINDOW_HEIGHT / 2.0;
    aspect_ratio = (float)GAME_WINDOW_WIDTH / (float)GAME_WINDOW_HEIGHT;
    field_of_view_y = 0.52359879; // PI / 6.0f
    camera_distance = half_height / ZUN_TANF(field_of_view_y / 2.0f);
    up.x = 0.0;
    up.y = 1.0;
    up.z = 0.0;
    at.x = half_width;
    at.y = -half_height;
    at.z = 0.0;
    eye.x = half_width;
    eye.y = -half_height;
    eye.z = -camera_distance;
    //    D3DXMatrixLookAtLH(&g_Supervisor.viewMatrix, &eye, &at, &up);

    ZunMatrix viewMatrix = createViewMatrix(eye, at, up);
    g_AnmManager->SetTransformMatrix(MATRIX_VIEW, viewMatrix);
    g_Supervisor.viewMatrix = viewMatrix;

    ZunMatrix perspectiveMatrix = perspectiveMatrixFromFOV(field_of_view_y, aspect_ratio, 100.0f, 10000.0f);
    g_AnmManager->SetTransformMatrix(MATRIX_PROJECTION, perspectiveMatrix);
    g_Supervisor.projectionMatrix = perspectiveMatrix;
    g_Supervisor.SetProjectionFrustum(perspectiveMatrix * viewMatrix);

    //    D3DXMatrixPerspectiveFovLH(&g_Supervisor.projectionMatrix, field_of_view_y, aspect_ratio, 100.0, 10000.0);
    //    g_Supervisor.d3dDevice->SetTransform(D3DTS_VIEW, &g_Supervisor.viewMatrix);
    //    g_Supervisor.d3dDevice->SetTransform(D3DTS_PROJECTION, &g_Supervisor.projectionMatrix);
    g_Supervisor.viewport.Get();

    //    g_Supervisor.d3dDevice->GetDeviceCaps(&g_Supervisor.d3dCaps);
    //    if (((((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING) & 1) == 0) &&
    //         ((g_Supervisor.d3dCaps.TextureOpCaps & D3DTEXOPCAPS_ADD) == 0)))
    //    {
    //        GameErrorContext::Log(&g_GameErrorContext, TH_ERR_NO_SUPPORT_FOR_D3DTEXOPCAPS_ADD);
    //        g_Supervisor.cfg.opts = g_Supervisor.cfg.opts | (1 << GCOS_USE_D3D_HW_TEXTURE_BLENDING);
    //    }
    //    if (g_Supervisor.ShouldRunAt60Fps() &&
    //        ((g_Supervisor.d3dCaps.PresentationIntervals & D3DPRESENT_INTERVAL_IMMEDIATE) == 0))
    //    {
    //        GameErrorContext::Log(&g_GameErrorContext, TH_ERR_CANT_FORCE_60FPS_NO_ASYNC_FLIP);
    //        g_Supervisor.cfg.opts = g_Supervisor.cfg.opts & ~(1 << GCOS_FORCE_60FPS);
    //    }
    //    if ((((g_Supervisor.cfg.opts >> GCOS_FORCE_16BIT_COLOR_MODE) & 1) == 0) && (using_d3d_hal != 0))
    //    {
    //        if (g_Supervisor.d3dIface->CheckDeviceFormat(0, D3DDEVTYPE_HAL, present_params.BackBufferFormat, 0,
    //                                                     D3DRTYPE_TEXTURE, D3DFMT_A8R8G8B8) == 0)
    //        {
    //            g_Supervisor.colorMode16Bits = 1;
    //        }
    //        else
    //        {
    //            g_Supervisor.colorMode16Bits = 0;
    //            g_Supervisor.cfg.opts = g_Supervisor.cfg.opts | (1 << GCOS_FORCE_16BIT_COLOR_MODE);
    //            GameErrorContext::Log(&g_GameErrorContext, TH_ERR_D3DFMT_A8R8G8B8_UNSUPPORTED);
    //        }
    //    }
    InitD3dDevice();
    ScreenEffect::SetViewport(0);
    g_GameWindow.isAppClosing = 0;
    g_Supervisor.lastFrameTime = 0;
    g_Supervisor.framerateMultiplier = 0.0;
    return ZUN_SUCCESS;
}

void GameWindow::InitD3dDevice(void)
{
    AnmManager *anm1;
    AnmManager *anm2;
    AnmManager *anm3;
    AnmManager *anm4;

    g_GfxBackend->Enable(CAPS_BLEND);

    g_GfxBackend->SetBlendMode(BLEND_INV_SRC_ALPHA);

    if (((g_Supervisor.cfg.opts >> GCOS_TURN_OFF_DEPTH_TEST) & 1) == 0)
    {
        g_GfxBackend->Enable(CAPS_DEPTH_TEST);
        g_AnmManager->SetDepthMask(true);
        g_AnmManager->SetDepthFunc(DEPTH_FUNC_LEQUAL);
    }

    g_AnmManager->SetFogColor(0xFF'A0'A0'A0);
    g_AnmManager->SetFogRange(1'000.0f, 5'000.0f);

    // All of these are set per texture object in OpenGL (and also most are defaults)
    //    g_Supervisor.d3dDevice->SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
    //    g_Supervisor.d3dDevice->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    //    g_Supervisor.d3dDevice->SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
    //    g_Supervisor.d3dDevice->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT2);
    //    g_Supervisor.d3dDevice->SetTextureStageState(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    //    g_Supervisor.d3dDevice->SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
    //    g_Supervisor.d3dDevice->SetTextureStageState(0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
    if (g_AnmManager != NULL)
    {
        anm1 = g_AnmManager;
        anm1->currentBlendMode = 0xff;
        anm4 = g_AnmManager;
        anm4->currentTextureHandle = 0;
    }
    g_Stage.skyFogNeedsSetup = 1;
    return;
}
