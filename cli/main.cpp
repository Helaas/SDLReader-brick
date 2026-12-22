#include "app.h"
#include "file_browser.h"
#include "options_manager.h"
#include "path_utils.h"
#include "renderer.h"
#include "supported_file_types.h"
#include "h700_input.h"
#include "platform_runtime.h"
#include <SDL.h>
#include <SDL_ttf.h>
#include <iostream>
#include <memory>

#if (defined(TRIMUI_PLATFORM) || defined(PLATFORM_MLP1) || defined(PLATFORM_XYLEM)) && defined(__GLIBC__)
#include <malloc.h>
#define PIN_MMAP_THRESHOLD 1
#endif

void cleanupSDL(SDL_Window* window, SDL_Renderer* renderer)
{
    closeH700Input();
    if (renderer)
    {
        SDL_DestroyRenderer(renderer);
    }
    if (window)
    {
        SDL_DestroyWindow(window);
    }
    TTF_Quit();
    SDL_Quit();
}

int main(int argc, char* argv[])
{
#ifdef PIN_MMAP_THRESHOLD
    // Page buffers run to tens of MB. glibc raises its mmap threshold to 32MB once the first one
    // is freed, moving later buffers onto the heap, where freed space stays resident and the
    // reader creeps toward the OOM killer. A fixed threshold keeps them mmapped, so freeing a
    // buffer gives the memory back.
    mallopt(M_MMAP_THRESHOLD, 1024 * 1024);
#endif

#ifdef PLATFORM_NEXTUI
    if (!hasSupportedNextUIPlatform())
    {
        std::cerr << "Unsupported NextUI platform; PLATFORM must be tg5040, tg5050, my355, or h700" << std::endl;
        return 1;
    }
#endif

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    int returnCode = 0;

    int defaultWindowWidth;
    int defaultWindowHeight;
#ifdef PLATFORM_XYLEM
    // Xylem queries the active display size after SDL_Init; fall back to the board panel size.
#ifdef PLATFORM_RGDSPLUS
    defaultWindowWidth = 1024;
    defaultWindowHeight = 768;
#else
    defaultWindowWidth = 960;
    defaultWindowHeight = 720;
#endif
#elif defined(PLATFORM_MLP1)
    // MLP1 physical panel is 720x960 portrait; Weston transform=rotate-90 makes it 960x720 logical
    defaultWindowWidth = 960;
    defaultWindowHeight = 720;
#elif defined(TRIMUI_PLATFORM)
    if (isMy355Platform())
    {
        defaultWindowWidth = 640;
        defaultWindowHeight = 480;
    }
    else
    {
        defaultWindowWidth = 800;
        defaultWindowHeight = 600;
    }
#else
    // Desktop builds start at 2x the TG5040's 4:3 layout so the thumbnail grid
    defaultWindowWidth = 1280;
    defaultWindowHeight = 960;
#endif

    bool browseMode = false;
    bool forceShowImagesInFileBrowser = false;
    bool startFileBrowserInThumbnailView = false;
    std::string documentPath;
    auto printUsage = [argv]()
    {
        std::cerr << "Usage: " << argv[0] << " <document_file>" << std::endl;
        std::cerr << "       " << argv[0] << " --browse [--show-filebrowser-images] [--filebrowser-thumbnail-view]" << std::endl;
        std::cerr << "Supported formats: " << SupportedFileTypes::getSupportedFormatHelpText() << std::endl;
    };

    for (int i = 1; i < argc; ++i)
    {
        std::string arg = argv[i];
        if (arg == "--browse" || arg == "-b")
        {
            browseMode = true;
        }
        else if (arg == "--show-filebrowser-images")
        {
            forceShowImagesInFileBrowser = true;
        }
        else if (arg == "--filebrowser-thumbnail-view")
        {
            startFileBrowserInThumbnailView = true;
        }
        else if (!arg.empty() && arg.front() == '-')
        {
            std::cerr << "Unknown option: " << arg << std::endl;
            printUsage();
            return 1;
        }
        else if (documentPath.empty())
        {
            documentPath = arg;
        }
        else
        {
            std::cerr << "Only one document path may be provided." << std::endl;
            printUsage();
            return 1;
        }
    }

    std::string browseOnlyOptions;
    auto appendBrowseOnlyOption = [&browseOnlyOptions](const char* option)
    {
        if (!browseOnlyOptions.empty())
        {
            browseOnlyOptions += ", ";
        }
        browseOnlyOptions += option;
    };
    if (forceShowImagesInFileBrowser)
    {
        appendBrowseOnlyOption("--show-filebrowser-images");
    }
    if (startFileBrowserInThumbnailView)
    {
        appendBrowseOnlyOption("--filebrowser-thumbnail-view");
    }

    if (!browseMode && !browseOnlyOptions.empty())
    {
        std::cerr << "The following options require --browse: " << browseOnlyOptions << std::endl;
        printUsage();
        return 1;
    }

    if (browseMode && !documentPath.empty())
    {
        std::cerr << "A document path cannot be combined with --browse." << std::endl;
        printUsage();
        return 1;
    }

    if (!browseMode && documentPath.empty())
    {
        printUsage();
        return 1;
    }

    Uint32 sdl_flags = Renderer::getRequiredSDLInitFlags();
    if (SDL_Init(sdl_flags) < 0)
    {
        std::cerr << "SDL could not initialize! SDL_Error: " << SDL_GetError() << std::endl;
        cleanupSDL(window, renderer);
        return 1;
    }

    if (TTF_Init() == -1)
    {
        std::cerr << "SDL_ttf could not initialize! TTF_Error: " << TTF_GetError() << std::endl;
        cleanupSDL(window, renderer);
        return 1;
    }

    if (isH700Platform())
    {
        SDL_DisplayMode mode{};
        if (SDL_GetDesktopDisplayMode(0, &mode) == 0)
        {
            defaultWindowWidth = mode.w;
            defaultWindowHeight = mode.h;
        }
        initializeH700Input();
    }

#ifdef PLATFORM_XYLEM
    {
        SDL_DisplayMode mode{};
        if (SDL_GetDesktopDisplayMode(0, &mode) == 0 && mode.w > 0 && mode.h > 0)
        {
            defaultWindowWidth = mode.w;
            defaultWindowHeight = mode.h;
        }
    }
#endif

    window = SDL_CreateWindow(
        "SDLReader C++",
        SDL_WINDOWPOS_UNDEFINED,
        SDL_WINDOWPOS_UNDEFINED,
        defaultWindowWidth,
        defaultWindowHeight,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!window)
    {
        std::cerr << "Window could not be created! SDL_Error: " << SDL_GetError() << std::endl;
        cleanupSDL(window, renderer);
        return 1;
    }

    renderer = SDL_CreateRenderer(
        window,
        -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer)
    {
        std::cerr << "Renderer could not be created! SDL_Error: " << SDL_GetError() << std::endl;
        cleanupSDL(window, renderer);
        return 1;
    }

    // Main loop: If browse mode, keep returning to file browser after closing document
    // Use unique_ptr to avoid stack overflow - FileBrowser has large members
    auto browser = std::make_unique<FileBrowser>();
    bool continueRunning = true;
    while (continueRunning)
    {
        std::cout << "Main: Loop iteration - browseMode=" << browseMode
                  << ", documentPath=" << (documentPath.empty() ? "empty" : documentPath) << std::endl;

        // If browse mode or no document path, run file browser
        if (browseMode || documentPath.empty())
        {
            std::cout << "Starting file browser..." << std::endl;

            // Load config to get last browse directory
            OptionsManager optionsManager;
            FontConfig config = optionsManager.loadConfig();
            std::string startPath = config.lastBrowseDirectory.empty() ? getDefaultLibraryRoot() : config.lastBrowseDirectory;
#ifdef PLATFORM_XYLEM
            // The folder may be from Leaf 0.14, whose cards sat under /media. That
            // folder exists here too and is empty, and the browser can't leave it.
            const std::string root = getDefaultLibraryRoot();
            if (startPath != root && startPath.rfind(root.back() == '/' ? root : root + "/", 0) != 0)
            {
                startPath = root;
            }
#endif
            FileBrowserLaunchOptions browserLaunchOptions;
            browserLaunchOptions.showImagesInFileBrowser = config.showImagesInFileBrowser || forceShowImagesInFileBrowser;
            browserLaunchOptions.startInThumbnailView = startFileBrowserInThumbnailView;

            if (!browser->initialize(window, renderer, startPath, browserLaunchOptions))
            {
                std::cerr << "Failed to initialize file browser" << std::endl;
                cleanupSDL(window, renderer);
                return 1;
            }

            // Run browser and get selected file (cleanup happens automatically inside run())
            documentPath = browser->run();

            // Save last browsed directory back to config
            std::string lastDir = browser->getLastDirectory();
            if (!lastDir.empty())
            {
                config.lastBrowseDirectory = lastDir;
                optionsManager.saveConfig(config);
            }

            // If user cancelled (empty path), exit
            if (documentPath.empty())
            {
                std::cout << "No file selected, exiting." << std::endl;
                continueRunning = false;
                continue;
            }

            std::cout << "Selected file: " << documentPath << std::endl;
        }

        // Now open the document
        std::cout << "Main: Opening document: " << documentPath << std::endl;
        std::cout.flush();
        try
        {
            App app(documentPath, window, renderer, AppLaunchOptions{forceShowImagesInFileBrowser});
            std::cout << "Main: App instance created, calling run()" << std::endl;
            std::cout.flush();
            app.run();
        }
        catch (const std::runtime_error& e)
        {
            std::cerr << "Application Error: " << e.what() << std::endl;
            std::cerr.flush();
            returnCode = 1;
        }
        catch (const std::exception& e)
        {
            std::cerr << "An unexpected error occurred: " << e.what() << std::endl;
            std::cerr.flush();
            returnCode = 1;
        }
        catch (...)
        {
            std::cerr << "Unknown exception caught!" << std::endl;
            std::cerr.flush();
            returnCode = 1;
        }

        // After app closes, if not in browse mode, exit the loop
        if (!browseMode)
        {
            continueRunning = false;
        }
        else
        {
            // Clear document path to force browser to show on next iteration
            std::cout << "Main: Browse mode active, returning to file browser" << std::endl;
            documentPath.clear();
        }
    }

    cleanupSDL(window, renderer);

    return returnCode;
}
