#include "Lang.hpp"
#include <SDL2/SDL.h>
#include <SDL2/SDL_mouse.h>
#include <csignal>
#include <cstdlib>
#include <cstdio>
#ifndef _WIN32
#include <unistd.h>
#endif

#include "AnmManager.hpp"
#include "Chain.hpp"
#include "FileSystem.hpp"
#include "GameErrorContext.hpp"
#include "GameWindow.hpp"
#include "SoundPlayer.hpp"
#include "Stage.hpp"
#include "Supervisor.hpp"
#include "ZunResult.hpp"
#include "i18n.hpp"
#include "utils.hpp"

// mister: SIGUSR2 ends the game at once with 75, the status Pinedra's launcher takes as "its core went away": the
//   MiSTer main program (mister/agpl, MiSTer_TH06) sends it before it loads another core, so the launcher loads
//   nothing over the new core
#ifndef _WIN32
static void EndNow(int)
{
    _exit(75);
}
#endif

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    i32 renderResult = 0;
#ifndef _WIN32
    std::signal(SIGUSR2, EndNow);
    // TH06_END_ON_TERM (th06-mister.sh sets it): SIGTERM ends at once too. Pinedra's driver sends it when the core
    // went away and gives the program 3 s; the game's own quit path (SDL_QUIT) took longer and was killed. Set
    // before SDL_Init, which then leaves it alone
    if (std::getenv("TH06_END_ON_TERM") != NULL)
    {
        std::signal(SIGTERM, EndNow);
    }
#endif
    //    MSG msg;
    //    i32 waste1, waste2, waste3, waste4, waste5, waste6;

    //    if (utils::CheckForRunningGameInstance())
    //    {
    //        g_GameErrorContext.Flush();
    //
    //        return 1;
    //    }

    //    g_Supervisor.hInstance = hInstance;

    if (g_Supervisor.LoadConfig(TH_CONFIG_FILE) != ZUN_SUCCESS)
    {
        g_GameErrorContext.Flush();
        return -1;
    }
    // mister: the Language setting; the translations load on a thread of their own
    Lang::Init();
    if (Lang::RunFitTest())
    {
        return 0;
    }

    //    if (GameWindow::InitD3dInterface())
    //    {
    //        g_GameErrorContext.Flush();
    //        return 1;
    //    }

    //    SystemParametersInfo(SPI_GETSCREENSAVEACTIVE, 0, &g_GameWindow.screenSaveActive, 0);
    //    SystemParametersInfo(SPI_GETLOWPOWERACTIVE, 0, &g_GameWindow.lowPowerActive, 0);
    //    SystemParametersInfo(SPI_GETPOWEROFFACTIVE, 0, &g_GameWindow.powerOffActive, 0);
    //    SystemParametersInfo(SPI_SETSCREENSAVEACTIVE, 0, NULL, SPIF_SENDCHANGE);
    //    SystemParametersInfo(SPI_SETLOWPOWERACTIVE, 0, NULL, SPIF_SENDCHANGE);
    //    SystemParametersInfo(SPI_SETPOWEROFFACTIVE, 0, NULL, SPIF_SENDCHANGE);

restart:
    GameWindow::CreateGameWindow();

    g_AnmManager = new AnmManager();

    if (GameWindow::InitD3dRendering() != ZUN_SUCCESS)
    {
        g_GameErrorContext.Flush();
        return 1;
    }

    g_SoundPlayer.InitializeDSound();
    Controller::GetJoystickCaps();
    Controller::ResetKeyboard();

    if (Supervisor::RegisterChain() != ZUN_SUCCESS)
    {
        goto stop;
    }
    if (!g_Supervisor.cfg.windowed)
    {
        SDL_ShowCursor(SDL_DISABLE);
    }

    g_GameWindow.curFrame = 0;

    while (true)
    {
        SDL_Event e;

        while (SDL_PollEvent(&e))
        {
            if (e.type == SDL_QUIT)
            {
                goto stop;
            }
            // A pad that comes after the start (on the MiSTer, "MiSTer gamepad" may be listed only once the core's
            // input bridge is up) is taken when none is open; the open one going away frees the slot.
            if (e.type == SDL_CONTROLLERDEVICEADDED && g_Supervisor.gameController == NULL)
            {
                g_Supervisor.gameController = SDL_GameControllerOpen(e.cdevice.which);
                std::fprintf(stderr, "th06: pad %s\n",
                             g_Supervisor.gameController ? SDL_GameControllerName(g_Supervisor.gameController)
                                                         : SDL_GetError());
            }
            else if (e.type == SDL_CONTROLLERDEVICEREMOVED && g_Supervisor.gameController != NULL &&
                     SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_Supervisor.gameController)) ==
                         e.cdevice.which)
            {
                SDL_GameControllerClose(g_Supervisor.gameController);
                g_Supervisor.gameController = NULL;
            }
        }

        renderResult = g_GameWindow.Render();
        if (renderResult != 0)
        {
            break;
        }

        //        SDL_Delay(1000.0f / 60.0f);

        //        if (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
        //        {
        //            TranslateMessage(&msg);
        //            DispatchMessage(&msg);
        //        }
        //        else
        //        {
        //            testCoopLevelRes = g_Supervisor.d3dDevice->TestCooperativeLevel();
        //            if (testCoopLevelRes == D3D_OK)
        //            {
        //                renderResult = g_GameWindow.Render();
        //                if (renderResult != 0)
        //                {
        //                    goto stop;
        //                }
        //            }
        //            else if (testCoopLevelRes == D3DERR_DEVICENOTRESET)
        //            {
        //                g_AnmManager->ReleaseSurfaces();
        //                testResetRes = g_Supervisor.d3dDevice->Reset(&g_Supervisor.presentParameters);
        //                if (testResetRes != 0)
        //                {
        //                    goto stop;
        //                }
        //                GameWindow::InitD3dDevice();
        //                g_Supervisor.unk198 = 3;
        //            }
        //        }
    }

stop:
    g_Chain.Release();
    g_SoundPlayer.Release();

    delete g_AnmManager;
    g_AnmManager = NULL;

    if (g_GfxBackend != NULL)
        delete g_GfxBackend;
    SDL_Quit();

    if (renderResult == 2)
    {
        g_GameErrorContext.ResetContext();

        g_GameErrorContext.Log(TH_ERR_OPTION_CHANGED_RESTART);

        if (!g_Supervisor.cfg.windowed)
        {
            SDL_ShowCursor(SDL_ENABLE);
        }

        goto restart;
    }

    FileSystem::WriteDataToFile(TH_CONFIG_FILE, &g_Supervisor.cfg, sizeof(g_Supervisor.cfg));
    //    SystemParametersInfo(SPI_SETSCREENSAVEACTIVE, g_GameWindow.screenSaveActive, NULL, SPIF_SENDCHANGE);
    //    SystemParametersInfo(SPI_SETLOWPOWERACTIVE, g_GameWindow.lowPowerActive, NULL, SPIF_SENDCHANGE);
    //    SystemParametersInfo(SPI_SETPOWEROFFACTIVE, g_GameWindow.powerOffActive, NULL, SPIF_SENDCHANGE);

    SDL_ShowCursor(SDL_ENABLE);
    g_GameErrorContext.Flush();
    return 0;
}
