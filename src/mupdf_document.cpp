#include "mupdf_document.h"
#include "mupdf_locking.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <cstdlib>
#include <chrono>

struct MuPdfDocument::PageScaleInfo
{
    fz_display_list* displayList{nullptr};
    fz_rect bounds{};
    fz_matrix transform{};
    fz_irect bbox{};
    int width{0};
    int height{0};
    float baseScale{1.0f};
    float downsampleScale{1.0f};
};

namespace
{
// The handhelds have about 600MB free once the reader is running, so the budget has to cover
// both stores, the page caches and everything else the process holds.
#if defined(TRIMUI_PLATFORM) || defined(PLATFORM_MLP1) || defined(PLATFORM_XYLEM)
constexpr size_t MAIN_STORE_BYTES = 128u << 20;
constexpr size_t PRERENDER_STORE_BYTES = 64u << 20;
constexpr size_t MAX_RGB_CACHE_ENTRIES = 6;
constexpr size_t RGB_CACHE_BUDGET_BYTES = 64u << 20;

// ScreenScraper manuals use 1440x1080pt pages, so 350% zoom asks for a 5040x3780 render: 76MB as
// ARGB, with several such buffers alive at once across the caches, the async render and the
// texture. Renders are capped at 32MB and the renderer stretches them to the zoomed size. The
// scans behind these pages are around 70ppi, so the cap costs no real detail.
constexpr int MAX_RENDER_DIMENSION = 4096;
constexpr double MAX_RENDER_PIXELS = 8.0 * 1024 * 1024;

// Prerendered neighbours only pay off at reading sizes. At high zoom each one is a full page
// buffer that the next page turn resets anyway.
constexpr double MAX_PRERENDER_PIXELS = 4.0 * 1024 * 1024;
#else
constexpr size_t MAIN_STORE_BYTES = 256u << 20;
constexpr size_t PRERENDER_STORE_BYTES = 256u << 20;
constexpr size_t MAX_RGB_CACHE_ENTRIES = 20;
constexpr size_t RGB_CACHE_BUDGET_BYTES = 512u << 20;

// Zero leaves render size limited only by the max render size.
constexpr int MAX_RENDER_DIMENSION = 0;
constexpr double MAX_RENDER_PIXELS = 0;
constexpr double MAX_PRERENDER_PIXELS = 0;
#endif

// A display list keeps its page's compressed images in memory, so retaining one per page would
// pin the whole document.
constexpr int MAX_DISPLAY_LISTS = 8;

// Factor (at most 1) that shrinks a render of scaledWidth x scaledHeight to fit the max render
// size and the platform's render budget.
float computeDownsampleScale(int scaledWidth, int scaledHeight, float baseScale, int maxWidth, int maxHeight)
{
    float downsampleScale = 1.0f;
    if (scaledWidth > maxWidth || scaledHeight > maxHeight)
    {
        float scaleX = static_cast<float>(maxWidth) / std::max(scaledWidth, 1);
        float scaleY = static_cast<float>(maxHeight) / std::max(scaledHeight, 1);
        downsampleScale = std::min(scaleX, scaleY);

        if (baseScale > 1.5f)
        {
            float extraDetail = std::min(baseScale - 1.5f, 0.5f) * 0.1f;
            downsampleScale = std::min(downsampleScale * (1.0f + extraDetail), 1.0f);
        }
    }

    if (MAX_RENDER_DIMENSION > 0)
    {
        float longestSide = std::max(scaledWidth, scaledHeight) * downsampleScale;
        if (longestSide > MAX_RENDER_DIMENSION)
        {
            downsampleScale *= MAX_RENDER_DIMENSION / longestSide;
        }
    }

    if (MAX_RENDER_PIXELS > 0)
    {
        double pixels = static_cast<double>(scaledWidth) * scaledHeight * downsampleScale * downsampleScale;
        if (pixels > MAX_RENDER_PIXELS)
        {
            downsampleScale *= static_cast<float>(std::sqrt(MAX_RENDER_PIXELS / pixels));
        }
    }

    return downsampleScale;
}
} // namespace

MuPdfDocument::MuPdfDocument()
    : Document()
{
    // Initialize MuPDF context with limited store size to prevent corruption
    m_ctx = std::unique_ptr<fz_context, ContextDeleter>(fz_new_context(nullptr, getSharedMuPdfLocks(), MAIN_STORE_BYTES));
}

MuPdfDocument::~MuPdfDocument()
{
    std::cout.flush();

    m_asyncShutdown = true;
    cancelPrerendering();
    stopPageCountThread();
    joinAsyncRenderThread();

    {
        std::lock_guard<std::mutex> lock(m_cacheMutex);
        m_cache.clear();
        m_argbCache.clear();
        m_dimensionCache.clear();
    }

    // Display lists are dropped through m_ctx, so they have to go before the contexts.
    m_pageCount.store(0);
    resetDisplayCache();

    m_doc.reset();
    m_prerenderDoc.reset();
    m_ctx.reset();
    m_prerenderCtx.reset();

    std::cout.flush();
}


bool MuPdfDocument::open(const std::string& filePath)
{
    return open(filePath, false);
}

// Internal version with context reuse option
bool MuPdfDocument::open(const std::string& filePath, bool reuseContexts)
{
    stopPageCountThread();

    if (!reuseContexts)
    {
        close();
    }
    else
    {
        // Only close documents, keep contexts
        m_doc.reset();
        m_prerenderDoc.reset();
    }

    // Store file path for potential reopening
    m_filePath = filePath;

    // PDF pages should always render on a white canvas even in dark themes
    m_isPdfDocument = false;
    m_isReflowableDocument = false;
    m_pageCountEstimated.store(false);
    try
    {
        std::filesystem::path path(filePath);
        std::string ext = path.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        m_isPdfDocument = (ext == ".pdf");
        m_isReflowableDocument = (ext == ".epub" || ext == ".mobi");
    }
    catch (...)
    {
        m_isPdfDocument = false;
        m_isReflowableDocument = false;
    }

    fz_context* ctx = nullptr;
    if (!reuseContexts || !m_ctx)
    {
        ctx = fz_new_context(nullptr, getSharedMuPdfLocks(), MAIN_STORE_BYTES);
        if (!ctx)
        {
            std::cerr << "Cannot create MuPDF context\n";
            return false;
        }
        m_ctx.reset(ctx);
        fz_register_document_handlers(ctx);
    }
    else
    {
        ctx = m_ctx.get();
    }

    // Apply user CSS before opening document if it was set
    if (!m_userCSS.empty())
    {
        fz_try(ctx)
        {
            fz_set_user_css(ctx, m_userCSS.c_str());
            std::cout << "Applied CSS before opening document: " << m_userCSS << std::endl;
        }
        fz_catch(ctx)
        {
            std::cerr << "Failed to set user CSS before opening: " << fz_caught_message(ctx) << std::endl;
        }
    }

    // Create separate context for prerendering to avoid race conditions
    fz_context* prerenderCtx = nullptr;
    fz_var(prerenderCtx);
    if (!reuseContexts || !m_prerenderCtx)
    {
        prerenderCtx = fz_new_context(nullptr, getSharedMuPdfLocks(), PRERENDER_STORE_BYTES);
        if (!prerenderCtx)
        {
            std::cerr << "Cannot create prerender MuPDF context\n";
            return false;
        }
        m_prerenderCtx.reset(prerenderCtx);
        fz_register_document_handlers(prerenderCtx);
    }
    else
    {
        prerenderCtx = m_prerenderCtx.get();
    }

    // Apply user CSS to prerender context as well
    if (!m_userCSS.empty())
    {
        fz_try(prerenderCtx)
        {
            fz_set_user_css(prerenderCtx, m_userCSS.c_str());
        }
        fz_catch(prerenderCtx)
        {
            std::cerr << "Failed to set user CSS in prerender context: " << fz_caught_message(prerenderCtx) << std::endl;
        }
    }

    fz_document* doc = nullptr;
    fz_var(doc);

    fz_try(ctx)
    {
        doc = fz_open_document(ctx, filePath.c_str());
    }
    fz_catch(ctx)
    {
        const char* fzError = fz_caught_message(ctx);
        std::string errorMsg = "Failed to open document: " + filePath;
        if (fzError && strlen(fzError) > 0)
        {
            errorMsg += " (MuPDF error: " + std::string(fzError) + ")";
        }
        std::cerr << errorMsg << "\n";
        return false;
    }

    m_doc = std::unique_ptr<fz_document, DocumentDeleter>(doc, DocumentDeleter{ctx});

    // Also open document in prerender context
    fz_document* prerenderDocPtr = nullptr;
    fz_var(prerenderDocPtr);

    fz_try(prerenderCtx)
    {
        prerenderDocPtr = fz_open_document(prerenderCtx, filePath.c_str());
    }
    fz_catch(prerenderCtx)
    {
        std::cerr << "Failed to open document in prerender context: " << filePath << "\n";
        return false;
    }

    m_prerenderDoc = std::unique_ptr<fz_document, DocumentDeleter>(prerenderDocPtr, DocumentDeleter{prerenderCtx});

    m_pageCountFinal.store(false);
    m_pageCountThreadActive.store(false);
    m_pageCountEstimated.store(false);

    int initialPageCount = 0;
    if (m_isReflowableDocument)
    {
        // Estimate page count for reflowable formats (EPUB/MOBI) using file size to avoid blocking UI.
        // Different base estimates to account for compression and layout density.
        int bytesPerPage = 3000; // default for EPUB/MOBI

        try
        {
            auto fileSize = std::filesystem::file_size(filePath);
            initialPageCount = std::max(1, static_cast<int>((fileSize + bytesPerPage - 1) / bytesPerPage));
            // Small buffer to avoid underestimation
            initialPageCount = static_cast<int>(initialPageCount * 1.1);
        }
        catch (...)
        {
            initialPageCount = 400; // fallback estimate
        }

        m_pageCountEstimated.store(true);
    }
    else
    {
        initialPageCount = fz_count_pages(ctx, doc);
        m_pageCountFinal.store(true);
        m_pageCountEstimated.store(false);
    }

    m_pageCount.store(initialPageCount);

    m_asyncShutdown = false;
    resetDisplayCache();

    {
        std::lock_guard<std::mutex> cacheLock(m_cacheMutex);
        m_cache.clear();
        m_argbCache.clear();
    }

    if (m_isReflowableDocument)
    {
        startAsyncPageCount();
    }

    return true;
}

void MuPdfDocument::ensurePageCountAtLeast(int minCount)
{
    if (minCount <= 0 || m_pageCountFinal.load())
    {
        return;
    }

    int current = m_pageCount.load();
    if (minCount > current)
    {
        m_pageCount.store(minCount);
        std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
        if (static_cast<int>(m_pageDisplayData.size()) < minCount)
        {
            m_pageDisplayData.resize(static_cast<size_t>(minCount));
        }
    }
}

void MuPdfDocument::startAsyncPageCount()
{
    if (m_pageCountThreadActive.load())
    {
        return;
    }

    if (m_pageCountThread.joinable())
    {
        m_pageCountThread.join();
    }

    if (m_asyncShutdown.load())
    {
        return;
    }

    m_pageCountThreadActive.store(true);
    m_pageCountThread = std::thread([this]()
                                    {
        if (m_asyncShutdown.load())
        {
            m_pageCountThreadActive.store(false);
            return;
        }

        std::string path = m_filePath;
        if (path.empty())
        {
            m_pageCountThreadActive.store(false);
            return;
        }

        // Capture the current user CSS so the async page count uses the same
        // styling as the main rendering context.  Without this, reflowable
        // documents (EPUB/MOBI) would be laid out with MuPDF defaults and the
        // resulting page count would not match the actual rendered pages.
        std::string css = m_userCSS;

        int resolvedCount = 0;
        fz_context* localCtx = fz_new_context(nullptr, getSharedMuPdfLocks(), 64 << 20);
        if (!localCtx)
        {
            m_pageCountThreadActive.store(false);
            return;
        }
        fz_register_document_handlers(localCtx);

        // Apply user CSS to the local context so fz_count_pages() lays out
        // the document with the same font size / margins as the main context.
        if (!css.empty())
        {
            fz_try(localCtx)
            {
                fz_set_user_css(localCtx, css.c_str());
            }
            fz_catch(localCtx)
            {
                // Non-fatal: proceed with default styling
                std::cerr << "Async page count: failed to set user CSS" << std::endl;
            }
        }

        fz_document* localDoc = nullptr;
        fz_var(localDoc);
        fz_var(resolvedCount);
        fz_try(localCtx)
        {
            localDoc = fz_open_document(localCtx, path.c_str());
            resolvedCount = fz_count_pages(localCtx, localDoc);
        }
        fz_catch(localCtx)
        {
            const char* msg = fz_caught_message(localCtx);
            if (msg && std::strlen(msg) > 0)
            {
                std::cerr << "Async page count failed: " << msg << std::endl;
            }
        }

        if (resolvedCount > 0 && !m_asyncShutdown.load())
        {
            finalizePageCount(resolvedCount);
        }

        fz_drop_document(localCtx, localDoc);
        fz_drop_context(localCtx);

        m_pageCountThreadActive.store(false); });
}

void MuPdfDocument::stopPageCountThread()
{
    if (m_pageCountThread.joinable())
    {
        m_pageCountThreadActive.store(false);
        m_pageCountThread.join();
    }
}

void MuPdfDocument::finalizePageCount(int newCount)
{
    int clamped = std::max(newCount, 1);
    m_pageCount.store(clamped);

    {
        std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
        if (static_cast<int>(m_pageDisplayData.size()) < clamped)
        {
            m_pageDisplayData.resize(static_cast<size_t>(clamped));
        }
    }

    m_pageCountFinal.store(true);
    m_pageCountEstimated.store(false);
}

bool MuPdfDocument::reopenWithCSS(const std::string& css)
{
    if (m_filePath.empty())
    {
        std::cerr << "Cannot reopen document: no file path stored" << std::endl;
        return false;
    }

    std::cout << "Reopening document with new CSS: " << css << std::endl;

    // Store the file path before any operations
    std::string savedPath = m_filePath;

    // Stop any background operations before we touch shared state
    cancelPrerendering();
    stopPageCountThread();

    std::unique_lock<std::mutex> renderLock(m_renderMutex);
    std::unique_lock<std::mutex> prerenderLock(m_prerenderMutex);

    {
        std::lock_guard<std::mutex> cacheLock(m_cacheMutex);
        m_cache.clear();
        m_argbCache.clear();
    }

    // Close existing documents but keep contexts alive to avoid TG5040 crash
    resetDisplayCache();
    m_doc.reset();
    m_prerenderDoc.reset();

    // Update CSS on existing contexts
    m_userCSS = css;

    if (m_ctx)
    {
        fz_try(m_ctx.get())
        {
            fz_set_user_css(m_ctx.get(), css.c_str());
        }
        fz_catch(m_ctx.get())
        {
            std::cerr << "Failed to update CSS on main context: " << fz_caught_message(m_ctx.get()) << std::endl;
        }
    }

    if (m_prerenderCtx)
    {
        fz_try(m_prerenderCtx.get())
        {
            fz_set_user_css(m_prerenderCtx.get(), css.c_str());
        }
        fz_catch(m_prerenderCtx.get())
        {
            std::cerr << "Failed to update CSS on prerender context: " << fz_caught_message(m_prerenderCtx.get()) << std::endl;
        }
    }

    // Reopen documents using existing contexts (reuseContexts=true)
    bool result = open(savedPath, true);

    if (!result)
    {
        std::cerr << "Failed to reopen document with new CSS" << std::endl;
    }

    return result;
}

std::vector<unsigned char> MuPdfDocument::renderPage(int pageNumber, int& width, int& height, int zoom)
{
    if (!m_ctx || !m_doc)
    {
        throw std::runtime_error("Document not open");
    }

    int currentPageCount = m_pageCount.load();
    if (pageNumber < 0)
    {
        throw std::runtime_error("Invalid page number: " + std::to_string(pageNumber));
    }

    if (pageNumber >= currentPageCount)
    {
        if (m_pageCountFinal.load())
        {
            throw std::runtime_error("Invalid page number: " + std::to_string(pageNumber));
        }
        ensurePageCountAtLeast(pageNumber + 1);
    }

    auto key = std::make_pair(pageNumber, zoom);

    {
        std::lock_guard<std::mutex> cacheLock(m_cacheMutex);
        auto it = m_cache.find(key);
        if (it != m_cache.end())
        {
            auto& [buffer, cachedWidth, cachedHeight] = it->second;
            width = cachedWidth;
            height = cachedHeight;
            return buffer;
        }
    }

    ArgbBufferPtr argbData = renderPageARGB(pageNumber, width, height, zoom);
    std::vector<unsigned char> rgbBuffer(static_cast<size_t>(width) * static_cast<size_t>(height) * 3);

    if (argbData)
    {
        const auto& pixels = *argbData;
        for (int i = 0; i < width * height; ++i)
        {
            uint32_t argb = pixels[static_cast<size_t>(i)];
            rgbBuffer[static_cast<size_t>(i) * 3] = static_cast<unsigned char>((argb >> 16) & 0xFF);
            rgbBuffer[static_cast<size_t>(i) * 3 + 1] = static_cast<unsigned char>((argb >> 8) & 0xFF);
            rgbBuffer[static_cast<size_t>(i) * 3 + 2] = static_cast<unsigned char>(argb & 0xFF);
        }
    }

    {
        std::lock_guard<std::mutex> cacheLock(m_cacheMutex);
        m_cache[key] = std::make_tuple(rgbBuffer, width, height);
        trimRgbCacheLocked(pageNumber, zoom);
    }

    return rgbBuffer;
}

MuPdfDocument::ArgbBufferPtr MuPdfDocument::renderPageARGB(int pageNumber, int& width, int& height, int zoom)
{
    std::lock_guard<std::mutex> renderLock(m_renderMutex);

    if (!m_ctx || !m_doc)
    {
        throw std::runtime_error("Document not open");
    }

    int currentPageCount = m_pageCount.load();
    if (pageNumber < 0)
    {
        throw std::runtime_error("Invalid page number: " + std::to_string(pageNumber));
    }

    if (pageNumber >= currentPageCount)
    {
        if (m_pageCountFinal.load())
        {
            throw std::runtime_error("Invalid page number: " + std::to_string(pageNumber));
        }
        ensurePageCountAtLeast(pageNumber + 1);
    }

    auto key = std::make_pair(pageNumber, zoom);

    {
        std::lock_guard<std::mutex> cacheLock(m_cacheMutex);
        auto it = m_argbCache.find(key);
        if (it != m_argbCache.end())
        {
            auto& [buffer, cachedWidth, cachedHeight] = it->second;
            width = cachedWidth;
            height = cachedHeight;
            return buffer;
        }
    }

    fz_context* ctx = m_ctx.get();
    if (!ctx)
    {
        throw std::runtime_error("MuPDF context is null");
    }

    try
    {
        ensureDisplayList(pageNumber);
    }
    catch (const std::exception& e)
    {
        if (!m_pageCountFinal.load())
        {
            finalizePageCount(std::max(pageNumber, 1));
        }
        throw;
    }

    PageScaleInfo scaleInfo = computePageScaleInfoLocked(pageNumber, zoom);

    if (!scaleInfo.displayList)
    {
        throw std::runtime_error("Display list missing for page " + std::to_string(pageNumber));
    }

    fz_pixmap* pix = nullptr;
    fz_device* dev = nullptr;
    fz_var(pix);
    fz_var(dev);
    std::vector<uint32_t> argbBuffer;

    fz_try(ctx)
    {
        pix = fz_new_pixmap_with_bbox(ctx, fz_device_rgb(ctx), scaleInfo.bbox, nullptr, 1);
        if (!pix)
        {
            fz_throw(ctx, FZ_ERROR_GENERIC, "Failed to allocate pixmap for page %d", pageNumber);
        }

        // PDF content expects a white canvas; other formats can inherit themed backgrounds
        unsigned char clearValue = 255;
        if (!m_isPdfDocument)
        {
            clearValue = static_cast<unsigned char>((m_bgR + m_bgG + m_bgB) / 3);
        }
        fz_clear_pixmap_with_value(ctx, pix, clearValue);

        dev = fz_new_draw_device(ctx, fz_identity, pix);
        if (!dev)
        {
            fz_drop_pixmap(ctx, pix);
            pix = nullptr;
            fz_throw(ctx, FZ_ERROR_GENERIC, "Failed to create draw device for page %d", pageNumber);
        }

        // Clip rectangle must be in device space, otherwise high zoom levels clip content.
        fz_rect clipRect = scaleInfo.bounds;
        clipRect = fz_transform_rect(clipRect, scaleInfo.transform);
        fz_run_display_list(ctx, scaleInfo.displayList, dev, scaleInfo.transform, clipRect, nullptr);
        fz_close_device(ctx, dev);
        fz_drop_device(ctx, dev);
        dev = nullptr;

        width = scaleInfo.width;
        height = scaleInfo.height;

        argbBuffer.resize(static_cast<size_t>(width) * static_cast<size_t>(height));
        const unsigned char* samples = fz_pixmap_samples(ctx, pix);
        int stride = fz_pixmap_stride(ctx, pix);

        if (!samples || stride <= 0 || stride < width * 4)
        {
            if (pix)
            {
                fz_drop_pixmap(ctx, pix);
                pix = nullptr;
            }
            fz_throw(ctx, FZ_ERROR_GENERIC, "Invalid pixmap data for page %d (samples=%p, stride=%d, width=%d)",
                     pageNumber, static_cast<const void*>(samples), stride, width);
        }

        for (int y = 0; y < height; ++y)
        {
            const unsigned char* srcRow = samples + static_cast<size_t>(y) * stride;
            for (int x = 0; x < width; ++x)
            {
                const unsigned char* srcPixel = srcRow + static_cast<size_t>(x) * 4;
                uint32_t r = static_cast<uint32_t>(srcPixel[0]);
                uint32_t g = static_cast<uint32_t>(srcPixel[1]);
                uint32_t b = static_cast<uint32_t>(srcPixel[2]);
                uint32_t a = static_cast<uint32_t>(srcPixel[3]);
                argbBuffer[static_cast<size_t>(y) * width + x] = (a << 24) | (r << 16) | (g << 8) | b;
            }
        }
        fz_drop_pixmap(ctx, pix);
        pix = nullptr;
    }
    fz_catch(ctx)
    {
        if (dev)
            fz_drop_device(ctx, dev);
        if (pix)
            fz_drop_pixmap(ctx, pix);

        const char* muErr = fz_caught_message(ctx);
        std::string message = "Error rendering page " + std::to_string(pageNumber);
        if (muErr && strlen(muErr) > 0)
        {
            message += ": ";
            message += muErr;
        }
        std::cerr << "MuPdfDocument: " << message << std::endl;
        throw std::runtime_error(message);
    }

    ArgbBufferPtr bufferPtr = std::make_shared<std::vector<uint32_t>>(std::move(argbBuffer));

    {
        std::lock_guard<std::mutex> cacheLock(m_cacheMutex);
#ifdef TRIMUI_PLATFORM
        if (m_argbCache.size() >= 2)
        {
#else
        if (m_argbCache.size() >= 5)
        {
#endif
            m_argbCache.erase(m_argbCache.begin());
        }

        m_argbCache[key] = std::make_tuple(bufferPtr, width, height);
    }

    return bufferPtr;
}

bool MuPdfDocument::tryGetCachedPageARGB(int pageNumber, int scale, ArgbBufferPtr& buffer, int& width, int& height)
{
    auto key = std::make_pair(pageNumber, scale);

    std::vector<unsigned char> rgbCopy;

    {
        std::lock_guard<std::mutex> lock(m_cacheMutex);
        auto argbIt = m_argbCache.find(key);
        if (argbIt != m_argbCache.end())
        {
            auto& [cachedBuffer, cachedWidth, cachedHeight] = argbIt->second;
            buffer = cachedBuffer;
            width = cachedWidth;
            height = cachedHeight;
            return static_cast<bool>(buffer);
        }

        auto rgbIt = m_cache.find(key);
        if (rgbIt != m_cache.end())
        {
            rgbCopy = std::get<0>(rgbIt->second);
            width = std::get<1>(rgbIt->second);
            height = std::get<2>(rgbIt->second);
        }
        else
        {
            return false;
        }
    }

    if (rgbCopy.empty() || width <= 0 || height <= 0)
    {
        return false;
    }

    auto converted = std::make_shared<std::vector<uint32_t>>(static_cast<size_t>(width) * static_cast<size_t>(height));
    const unsigned char* src = rgbCopy.data();
    for (size_t i = 0; i < converted->size(); ++i)
    {
        (*converted)[i] = (0xFFu << 24) | (static_cast<uint32_t>(src[i * 3]) << 16) |
                          (static_cast<uint32_t>(src[i * 3 + 1]) << 8) | static_cast<uint32_t>(src[i * 3 + 2]);
    }

    {
        std::lock_guard<std::mutex> lock(m_cacheMutex);
#ifdef TRIMUI_PLATFORM
        if (m_argbCache.size() >= 2)
        {
#else
        if (m_argbCache.size() >= 5)
        {
#endif
            m_argbCache.erase(m_argbCache.begin());
        }

        m_argbCache[key] = std::make_tuple(converted, width, height);
    }

    buffer = std::move(converted);
    return static_cast<bool>(buffer);
}

void MuPdfDocument::requestPageRenderAsync(int page, int scale)
{
    if (!m_ctx || !m_doc)
    {
        return;
    }

    if (m_asyncShutdown)
    {
        return;
    }

    auto key = std::make_pair(page, scale);

    {
        std::lock_guard<std::mutex> cacheLock(m_cacheMutex);
        if (m_argbCache.find(key) != m_argbCache.end())
        {
            return;
        }
    }

    std::unique_lock<std::mutex> lock(m_asyncRenderMutex);
    if (m_asyncShutdown)
    {
        return;
    }

    // Drop older requests for the same page so we only render the newest scale.
    if (!m_asyncRenderQueue.empty())
    {
        m_asyncRenderQueue.erase(std::remove_if(m_asyncRenderQueue.begin(), m_asyncRenderQueue.end(),
                                                [page](const std::pair<int, int>& pending)
                                                {
                                                    return pending.first == page;
                                                }),
                                 m_asyncRenderQueue.end());
    }

    if (isRenderableQueued(key))
    {
        return;
    }

    m_asyncRenderQueue.push_back(key);

    if (!m_asyncWorkerRunning.load())
    {
        m_asyncWorkerRunning = true;
        if (!m_asyncRenderThread.joinable())
        {
            m_asyncRenderThread = std::thread(&MuPdfDocument::asyncRenderWorker, this);
        }
    }

    lock.unlock();
    m_asyncRenderCv.notify_one();
}
int MuPdfDocument::getPageWidthNative(int pageNumber)
{
    if (!m_ctx || !m_doc)
        return 0;

    std::lock_guard<std::mutex> renderLock(m_renderMutex);
    try
    {
        ensureDisplayList(pageNumber);
    }
    catch (const std::exception& e)
    {
        if (!m_pageCountFinal.load())
        {
            finalizePageCount(std::max(pageNumber, 1));
        }
        std::cerr << e.what() << std::endl;
        return 0;
    }

    std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
    if (pageNumber < 0 || pageNumber >= static_cast<int>(m_pageDisplayData.size()))
        return 0;

    const auto& entry = m_pageDisplayData[pageNumber];
    if (!entry.displayList)
        return 0;

    return std::max(1, static_cast<int>(std::round(entry.bounds.x1 - entry.bounds.x0)));
}

int MuPdfDocument::getPageHeightNative(int pageNumber)
{
    if (!m_ctx || !m_doc)
        return 0;

    std::lock_guard<std::mutex> renderLock(m_renderMutex);
    try
    {
        ensureDisplayList(pageNumber);
    }
    catch (const std::exception& e)
    {
        if (!m_pageCountFinal.load())
        {
            finalizePageCount(std::max(pageNumber, 1));
        }
        std::cerr << e.what() << std::endl;
        return 0;
    }

    std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
    if (pageNumber < 0 || pageNumber >= static_cast<int>(m_pageDisplayData.size()))
        return 0;

    const auto& entry = m_pageDisplayData[pageNumber];
    if (!entry.displayList)
        return 0;

    return std::max(1, static_cast<int>(std::round(entry.bounds.y1 - entry.bounds.y0)));
}

std::pair<int, int> MuPdfDocument::getPageDimensionsEffective(int pageNumber, int zoom)
{
    auto key = std::make_pair(pageNumber, zoom);

    {
        std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
        auto it = m_dimensionCache.find(key);
        if (it != m_dimensionCache.end())
        {
            return it->second;
        }
    }

    if (!m_ctx || !m_doc)
        return {0, 0};

    std::lock_guard<std::mutex> renderLock(m_renderMutex);

    try
    {
        ensureDisplayList(pageNumber);
        PageScaleInfo info = computePageScaleInfoLocked(pageNumber, zoom);
        return {info.width, info.height};
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << std::endl;
        return {0, 0};
    }
}

int MuPdfDocument::getPageWidthEffective(int pageNumber, int zoom)
{
    auto dims = getPageDimensionsEffective(pageNumber, zoom);
    return dims.first;
}

int MuPdfDocument::getPageHeightEffective(int pageNumber, int zoom)
{
    auto dims = getPageDimensionsEffective(pageNumber, zoom);
    return dims.second;
}

int MuPdfDocument::getPageCount() const
{
    return m_pageCount.load();
}

void MuPdfDocument::setMaxRenderSize(int width, int height)
{
    auto roundUpToBucket = [](int value) -> int
    {
        constexpr int GRANULARITY = 128;
        if (value <= 0)
            return 0;
        return ((value + GRANULARITY - 1) / GRANULARITY) * GRANULARITY;
    };

    int desiredWidth = roundUpToBucket(width);
    int desiredHeight = roundUpToBucket(height);

    if (desiredWidth <= 0 || desiredHeight <= 0)
    {
        return;
    }

    if (desiredWidth <= m_maxWidth && desiredHeight <= m_maxHeight)
    {
        // Retain the larger headroom to avoid thrashing caches during zoom out.
        return;
    }

    bool changed = false;
    if (desiredWidth > m_maxWidth)
    {
        m_maxWidth = desiredWidth;
        changed = true;
    }
    if (desiredHeight > m_maxHeight)
    {
        m_maxHeight = desiredHeight;
        changed = true;
    }

    if (!changed)
    {
        return;
    }

    {
        std::lock_guard<std::mutex> cacheLock(m_cacheMutex);
        m_cache.clear();
        m_argbCache.clear();
    }

    {
        std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
        m_dimensionCache.clear();
    }
}

void MuPdfDocument::close()
{
    cancelPrerendering();
    stopPageCountThread();
    joinAsyncRenderThread();

    {
        std::lock_guard<std::mutex> lock(m_cacheMutex);
        m_cache.clear();
        m_argbCache.clear();
    }

    {
        std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
        m_dimensionCache.clear();
    }

    m_pageCount.store(0);
    m_pageCountFinal.store(false);
    m_pageCountEstimated.store(false);
    m_pageCountThreadActive.store(false);
    m_isPdfDocument = false;
    m_isReflowableDocument = false;

    // Display lists are dropped through m_ctx, so they have to go before the contexts.
    resetDisplayCache();

    m_doc.reset();
    m_prerenderDoc.reset();
    m_ctx.reset();
    m_prerenderCtx.reset();
}

void MuPdfDocument::clearCache()
{
    {
        std::lock_guard<std::mutex> lock(m_cacheMutex);
        m_cache.clear();
        m_argbCache.clear();
    }
    {
        std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
        m_dimensionCache.clear();
    }
}

void MuPdfDocument::cancelPrerendering()
{
    m_prerenderGeneration.fetch_add(1, std::memory_order_relaxed);

    if (m_prerenderThread.joinable())
    {
        m_prerenderActive = false;
        m_prerenderThread.join();
    }

    {
        std::lock_guard<std::mutex> lock(m_asyncRenderMutex);
        m_asyncRenderQueue.clear();
    }
}

void MuPdfDocument::prerenderPage(int pageNumber, int scale)
{
    uint64_t generation = m_prerenderGeneration.load(std::memory_order_relaxed);
    prerenderPageInternal(pageNumber, scale, generation);
}

void MuPdfDocument::prerenderAdjacentPages(int currentPage, int scale)
{
    uint64_t generation = m_prerenderGeneration.load(std::memory_order_relaxed);
    prerenderAdjacentPagesInternal(currentPage, scale, generation);
}

void MuPdfDocument::prerenderAdjacentPagesAsync(int currentPage, int scale)
{
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastPrerenderTime).count();
    if (elapsed < PRERENDER_COOLDOWN_MS)
    {
        return;
    }

    if (m_prerenderActive)
    {
        return;
    }

    if (m_prerenderThread.joinable())
    {
        m_prerenderActive = false;
        m_prerenderThread.join();
    }

    m_lastPrerenderTime = now;
    m_prerenderActive = true;

    uint64_t generation = m_prerenderGeneration.fetch_add(1, std::memory_order_relaxed) + 1;

    m_prerenderThread = std::thread([this, currentPage, scale, generation]()
                                    {
        try
        {
            prerenderAdjacentPagesInternal(currentPage, scale, generation);
        }
        catch (const std::exception& e)
        {
            std::cerr << "Background prerendering failed: " << e.what() << std::endl;
        }

        m_prerenderActive = false; });
}

void MuPdfDocument::setUserCSSBeforeOpen(const std::string& css)
{
    // Store CSS to be applied when document is opened
    m_userCSS = css;
    std::cout << "CSS set for application before document opening: " << css << std::endl;
}

void MuPdfDocument::resetDisplayCache()
{
    std::lock_guard<std::mutex> lock(m_pageDataMutex);
    m_pageDisplayData.clear();
    int pageCount = m_pageCount.load();
    if (pageCount > 0)
    {
        m_pageDisplayData.resize(static_cast<size_t>(pageCount));
    }
    m_dimensionCache.clear();
}

void MuPdfDocument::ensureDisplayList(int pageNumber)
{
    {
        std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
        if (pageNumber >= 0 && pageNumber < static_cast<int>(m_pageDisplayData.size()) && m_pageDisplayData[pageNumber].displayList)
        {
            return;
        }
    }

    fz_context* ctx = m_ctx.get();
    fz_document* doc = m_doc.get();
    if (!ctx || !doc)
    {
        throw std::runtime_error("MuPDF context or document is null while building display list");
    }

    fz_page* page = nullptr;
    fz_display_list* list = nullptr;
    fz_device* device = nullptr;
    fz_rect bounds{};

    fz_try(ctx)
    {
        page = fz_load_page(ctx, doc, pageNumber);
        if (!page)
        {
            fz_throw(ctx, FZ_ERROR_GENERIC, "Failed to load page %d", pageNumber);
        }

        bounds = fz_bound_page(ctx, page);

        list = fz_new_display_list(ctx, bounds);
        if (!list)
        {
            fz_throw(ctx, FZ_ERROR_GENERIC, "Failed to allocate display list for page %d", pageNumber);
        }

        device = fz_new_list_device(ctx, list);
        if (!device)
        {
            fz_drop_display_list(ctx, list);
            list = nullptr;
            fz_throw(ctx, FZ_ERROR_GENERIC, "Failed to create list device for page %d", pageNumber);
        }

        fz_run_page(ctx, page, device, fz_identity, nullptr);
        fz_close_device(ctx, device);
        fz_drop_device(ctx, device);
        device = nullptr;

        fz_drop_page(ctx, page);
        page = nullptr;
    }
    fz_catch(ctx)
    {
        if (device)
            fz_drop_device(ctx, device);
        if (list)
            fz_drop_display_list(ctx, list);
        if (page)
            fz_drop_page(ctx, page);

        const char* muErr = fz_caught_message(ctx);
        std::string message = "Failed to build display list for page " + std::to_string(pageNumber);
        if (muErr && strlen(muErr) > 0)
        {
            message += ": ";
            message += muErr;
        }
        throw std::runtime_error(message);
    }
    std::unique_ptr<fz_display_list, DisplayListDeleter> listPtr(list, DisplayListDeleter{ctx});

    {
        std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
        if (pageNumber >= static_cast<int>(m_pageDisplayData.size()))
        {
            int requiredSize = std::max(m_pageCount.load(), pageNumber + 1);
            m_pageDisplayData.resize(static_cast<size_t>(requiredSize));
        }

        auto& entry = m_pageDisplayData[pageNumber];
        if (!entry.displayList)
        {
            entry.displayList = std::move(listPtr);
            entry.bounds = bounds;
        }
        // If another thread already populated the entry, listPtr will fall out of scope and release resources.

        evictDistantDisplayListsLocked(pageNumber);
    }
}

void MuPdfDocument::evictDistantDisplayListsLocked(int keepPage)
{
    int retained = 0;
    for (const auto& entry : m_pageDisplayData)
    {
        if (entry.displayList)
        {
            ++retained;
        }
    }

    while (retained > MAX_DISPLAY_LISTS)
    {
        int farthestPage = -1;
        int farthestDistance = -1;
        for (int page = 0; page < static_cast<int>(m_pageDisplayData.size()); ++page)
        {
            int distance = std::abs(page - keepPage);
            if (m_pageDisplayData[page].displayList && distance > farthestDistance)
            {
                farthestPage = page;
                farthestDistance = distance;
            }
        }

        m_pageDisplayData[farthestPage].displayList.reset();
        --retained;
    }
}

void MuPdfDocument::trimRgbCacheLocked(int keepPage, int keepScale)
{
    size_t cachedBytes = 0;
    for (const auto& entry : m_cache)
    {
        cachedBytes += std::get<0>(entry.second).size();
    }

    while (!m_cache.empty() && (m_cache.size() > MAX_RGB_CACHE_ENTRIES || cachedBytes > RGB_CACHE_BUDGET_BYTES))
    {
        // Every zoom step caches under a new scale, so renders at other scales go before
        // distant pages at the current one.
        auto farthest = m_cache.begin();
        int farthestDistance = -1;
        for (auto it = m_cache.begin(); it != m_cache.end(); ++it)
        {
            int distance = std::abs(it->first.first - keepPage);
            if (it->first.second != keepScale)
            {
                distance += std::numeric_limits<int>::max() / 2;
            }
            if (distance > farthestDistance)
            {
                farthest = it;
                farthestDistance = distance;
            }
        }

        cachedBytes -= std::get<0>(farthest->second).size();
        m_cache.erase(farthest);
    }
}

MuPdfDocument::PageScaleInfo MuPdfDocument::computePageScaleInfoLocked(int pageNumber, int zoom)
{
    PageScaleInfo info{};
    info.baseScale = std::max(zoom, 1) / 100.0f;

    std::pair<int, int> dimensionKey = std::make_pair(pageNumber, zoom);

    {
        std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
        if (pageNumber >= 0 && pageNumber < static_cast<int>(m_pageDisplayData.size()))
        {
            info.displayList = m_pageDisplayData[pageNumber].displayList.get();
            info.bounds = m_pageDisplayData[pageNumber].bounds;
        }
    }

    if (!info.displayList)
    {
        throw std::runtime_error("Display list missing for page " + std::to_string(pageNumber));
    }

    int nativeWidth = static_cast<int>(std::round(info.bounds.x1 - info.bounds.x0));
    int nativeHeight = static_cast<int>(std::round(info.bounds.y1 - info.bounds.y0));
    nativeWidth = std::max(nativeWidth, 1);
    nativeHeight = std::max(nativeHeight, 1);

    int scaledWidth = static_cast<int>(std::round(nativeWidth * info.baseScale));
    int scaledHeight = static_cast<int>(std::round(nativeHeight * info.baseScale));

    info.downsampleScale = computeDownsampleScale(scaledWidth, scaledHeight, info.baseScale, m_maxWidth, m_maxHeight);

    float finalScale = info.baseScale * info.downsampleScale;
    info.transform = fz_scale(finalScale, finalScale);

    fz_rect transformed = info.bounds;
    transformed = fz_transform_rect(transformed, info.transform);

    info.bbox = fz_round_rect(transformed);
    info.width = std::max(1, info.bbox.x1 - info.bbox.x0);
    info.height = std::max(1, info.bbox.y1 - info.bbox.y0);

    {
        std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
        m_dimensionCache[dimensionKey] = {info.width, info.height};
    }

    return info;
}

void MuPdfDocument::joinAsyncRenderThread()
{
    {
        std::lock_guard<std::mutex> lock(m_asyncRenderMutex);
        m_asyncShutdown = true;
        m_asyncRenderQueue.clear();
    }
    m_asyncRenderCv.notify_all();

    if (m_asyncRenderThread.joinable())
    {
        m_asyncRenderThread.join();
    }

    m_asyncWorkerRunning = false;
}

bool MuPdfDocument::isRenderableQueued(const std::pair<int, int>& key)
{
    for (const auto& pending : m_asyncRenderQueue)
    {
        if (pending == key)
        {
            return true;
        }
    }
    return false;
}

bool MuPdfDocument::renderPageARGBWithPrerenderContext(int pageNumber, int zoom, std::vector<uint32_t>& buffer,
                                                       int& width, int& height)
{
    std::unique_lock<std::mutex> lock(m_prerenderMutex);

    if (!m_prerenderCtx || !m_prerenderDoc)
    {
        return false;
    }

    fz_context* ctx = m_prerenderCtx.get();
    fz_document* doc = m_prerenderDoc.get();

    fz_page* page = nullptr;
    fz_device* dev = nullptr;
    fz_pixmap* pix = nullptr;
    fz_var(page);
    fz_var(dev);
    fz_var(pix);
    std::vector<uint32_t> localBuffer;
    bool ok = true;
    fz_var(ok);

    fz_try(ctx)
    {
        page = fz_load_page(ctx, doc, pageNumber);
        if (!page)
        {
            fz_throw(ctx, FZ_ERROR_GENERIC, "Failed to load page %d", pageNumber);
        }
        fz_rect bounds = fz_bound_page(ctx, page);

        float baseScale = std::max(zoom, 1) / 100.0f;
        int nativeWidth = std::max(1, static_cast<int>(std::round(bounds.x1 - bounds.x0)));
        int nativeHeight = std::max(1, static_cast<int>(std::round(bounds.y1 - bounds.y0)));

        int scaledWidth = std::max(1, static_cast<int>(std::round(nativeWidth * baseScale)));
        int scaledHeight = std::max(1, static_cast<int>(std::round(nativeHeight * baseScale)));

        float downsampleScale = computeDownsampleScale(scaledWidth, scaledHeight, baseScale, m_maxWidth, m_maxHeight);

        float finalScale = baseScale * downsampleScale;
        fz_matrix transform = fz_scale(finalScale, finalScale);
        fz_rect transformed = fz_transform_rect(bounds, transform);
        fz_irect bbox = fz_round_rect(transformed);

        width = std::max(1, bbox.x1 - bbox.x0);
        height = std::max(1, bbox.y1 - bbox.y0);

        pix = fz_new_pixmap_with_bbox(ctx, fz_device_rgb(ctx), bbox, nullptr, 1);
        if (!pix)
        {
            fz_throw(ctx, FZ_ERROR_GENERIC, "Failed to allocate pixmap for page %d", pageNumber);
        }

        // Match the primary render path: keep PDFs on a white canvas
        unsigned char clearValue = 255;
        if (!m_isPdfDocument)
        {
            clearValue = static_cast<unsigned char>((m_bgR + m_bgG + m_bgB) / 3);
        }
        fz_clear_pixmap_with_value(ctx, pix, clearValue);

        dev = fz_new_draw_device(ctx, fz_identity, pix);
        if (!dev)
        {
            fz_drop_pixmap(ctx, pix);
            pix = nullptr;
            fz_throw(ctx, FZ_ERROR_GENERIC, "Failed to create draw device for page %d", pageNumber);
        }

        fz_run_page(ctx, page, dev, transform, nullptr);
        fz_close_device(ctx, dev);
        fz_drop_device(ctx, dev);
        dev = nullptr;

        localBuffer.resize(static_cast<size_t>(width) * static_cast<size_t>(height));
        const unsigned char* samples = fz_pixmap_samples(ctx, pix);
        int stride = fz_pixmap_stride(ctx, pix);

        if (!samples || stride <= 0 || stride < width * 4)
        {
            if (pix)
            {
                fz_drop_pixmap(ctx, pix);
                pix = nullptr;
            }
            if (page)
            {
                fz_drop_page(ctx, page);
                page = nullptr;
            }
            fz_throw(ctx, FZ_ERROR_GENERIC, "Invalid pixmap data for page %d (samples=%p, stride=%d, width=%d)",
                     pageNumber, static_cast<const void*>(samples), stride, width);
        }

        for (int y = 0; y < height; ++y)
        {
            const unsigned char* srcRow = samples + static_cast<size_t>(y) * stride;
            for (int x = 0; x < width; ++x)
            {
                const unsigned char* srcPixel = srcRow + static_cast<size_t>(x) * 4;
                uint32_t r = static_cast<uint32_t>(srcPixel[0]);
                uint32_t g = static_cast<uint32_t>(srcPixel[1]);
                uint32_t b = static_cast<uint32_t>(srcPixel[2]);
                uint32_t a = static_cast<uint32_t>(srcPixel[3]);
                localBuffer[static_cast<size_t>(y) * width + x] = (a << 24) | (r << 16) | (g << 8) | b;
            }
        }
        fz_drop_pixmap(ctx, pix);
        pix = nullptr;
        fz_drop_page(ctx, page);
        page = nullptr;
    }
    fz_catch(ctx)
    {
        ok = false;

        if (dev)
            fz_drop_device(ctx, dev);
        if (pix)
            fz_drop_pixmap(ctx, pix);
        if (page)
            fz_drop_page(ctx, page);
    }

    lock.unlock();

    if (!ok)
    {
        return false;
    }

    buffer = std::move(localBuffer);

    return true;
}

void MuPdfDocument::asyncRenderWorker()
{
    while (true)
    {
        std::pair<int, int> task{-1, 0};

        {
            std::unique_lock<std::mutex> lock(m_asyncRenderMutex);
            m_asyncRenderCv.wait(lock, [this]()
                                 { return m_asyncShutdown || !m_asyncRenderQueue.empty(); });

            if ((m_asyncShutdown && m_asyncRenderQueue.empty()))
            {
                m_asyncWorkerRunning = false;
                return;
            }

            task = m_asyncRenderQueue.front();
            m_asyncRenderQueue.pop_front();
        }

        if (task.first < 0)
        {
            continue;
        }

        auto key = std::make_pair(task.first, task.second);

        {
            std::lock_guard<std::mutex> cacheLock(m_cacheMutex);
            if (m_argbCache.find(key) != m_argbCache.end())
            {
                continue; // Already cached, skip expensive render
            }
        }

        std::vector<uint32_t> asyncBuffer;
        int tmpW = 0;
        int tmpH = 0;

        if (!renderPageARGBWithPrerenderContext(task.first, task.second, asyncBuffer, tmpW, tmpH))
        {
            continue;
        }

        if (asyncBuffer.empty() || tmpW <= 0 || tmpH <= 0)
        {
            continue;
        }

        auto bufferPtr = std::make_shared<std::vector<uint32_t>>(std::move(asyncBuffer));

        {
            std::lock_guard<std::mutex> cacheLock(m_cacheMutex);
#ifdef TRIMUI_PLATFORM
            if (m_argbCache.size() >= 2)
            {
#else
            if (m_argbCache.size() >= 5)
            {
#endif
                m_argbCache.erase(m_argbCache.begin());
            }

            m_argbCache[key] = std::make_tuple(bufferPtr, tmpW, tmpH);
        }

        {
            std::lock_guard<std::mutex> dataLock(m_pageDataMutex);
            m_dimensionCache[key] = {tmpW, tmpH};
        }
    }
}

bool MuPdfDocument::isPrerenderRequestStale(uint64_t generationToken) const
{
    return generationToken != m_prerenderGeneration.load(std::memory_order_relaxed);
}

void MuPdfDocument::prerenderPageInternal(int pageNumber, int scale, uint64_t generationToken)
{
    if (isPrerenderRequestStale(generationToken))
    {
        return;
    }

    // Original body from prerenderPage with added stale checks
    // Validate page number
    int knownCount = m_pageCount.load();
    if (pageNumber < 0)
    {
        return;
    }

    if (pageNumber >= knownCount)
    {
        if (!m_pageCountFinal.load())
        {
            return; // Don't prerender beyond known range until count resolves
        }
        return;
    }

    auto key = std::make_pair(pageNumber, scale);
    {
        std::lock_guard<std::mutex> lock(m_cacheMutex);
        if (m_cache.find(key) != m_cache.end() || m_argbCache.find(key) != m_argbCache.end())
        {
            return; // Already cached
        }
    }

    std::lock_guard<std::mutex> prerenderLock(m_prerenderMutex);

    if (!m_prerenderCtx || !m_prerenderDoc || isPrerenderRequestStale(generationToken))
    {
        return;
    }

    fz_context* ctx = m_prerenderCtx.get();
    fz_document* doc = m_prerenderDoc.get();

    try
    {
        float baseScale = scale / 100.0f;
        float downsampleScale = 1.0f;
        fz_var(downsampleScale);
        double renderPixels = 0;
        fz_var(renderPixels);

        fz_page* tempPage = nullptr;
        fz_var(tempPage);
        bool prerenderBoundsError = false;
        fz_var(prerenderBoundsError);

        fz_try(ctx)
        {
            tempPage = fz_load_page(ctx, doc, pageNumber);
            if (!tempPage)
            {
                fz_throw(ctx, FZ_ERROR_GENERIC, "Failed to load page for prerender");
            }

            if (isPrerenderRequestStale(generationToken))
            {
                fz_drop_page(ctx, tempPage);
                tempPage = nullptr;
                fz_throw(ctx, FZ_ERROR_GENERIC, "Prerender request stale");
            }

            fz_rect bounds = fz_bound_page(ctx, tempPage);
            int nativeWidth = static_cast<int>((bounds.x1 - bounds.x0) * baseScale);
            int nativeHeight = static_cast<int>((bounds.y1 - bounds.y0) * baseScale);

            downsampleScale = computeDownsampleScale(nativeWidth, nativeHeight, baseScale, m_maxWidth, m_maxHeight);
            renderPixels = static_cast<double>(nativeWidth) * nativeHeight * downsampleScale * downsampleScale;
            fz_drop_page(ctx, tempPage);
            tempPage = nullptr;
        }
        fz_catch(ctx)
        {
            if (tempPage)
                fz_drop_page(ctx, tempPage);
            prerenderBoundsError = true;
        }

        if (prerenderBoundsError || isPrerenderRequestStale(generationToken))
        {
            return;
        }

        if (MAX_PRERENDER_PIXELS > 0 && renderPixels > MAX_PRERENDER_PIXELS)
        {
            return;
        }

        fz_matrix transform = fz_scale(baseScale * downsampleScale, baseScale * downsampleScale);
        fz_pixmap* pix = nullptr;
        fz_var(pix);
        std::vector<unsigned char> buffer;

        bool prerenderError = false;
        std::string prerenderErrorMsg;
        const char* prerenderMuPdfMsg = nullptr;
        fz_var(prerenderError);
        fz_var(prerenderMuPdfMsg);

        fz_try(ctx)
        {
            fz_page* page = fz_load_page(ctx, doc, pageNumber);
            fz_var(page);
            if (!page)
            {
                fz_throw(ctx, FZ_ERROR_GENERIC, "Failed to load page %d for prerendering", pageNumber);
            }

            if (isPrerenderRequestStale(generationToken))
            {
                fz_drop_page(ctx, page);
                fz_throw(ctx, FZ_ERROR_GENERIC, "Prerender request stale");
            }

            pix = fz_new_pixmap_from_page(ctx, page, transform, fz_device_rgb(ctx), 0);
            if (!pix)
            {
                fz_drop_page(ctx, page);
                fz_throw(ctx, FZ_ERROR_GENERIC, "Failed to create pixmap for prerender page %d", pageNumber);
            }

            fz_drop_page(ctx, page);

            int w = fz_pixmap_width(ctx, pix);
            int h = fz_pixmap_height(ctx, pix);

            size_t dataSize = static_cast<size_t>(w) * static_cast<size_t>(h) * 3;
            buffer.resize(dataSize);
            memcpy(buffer.data(), fz_pixmap_samples(ctx, pix), dataSize);

            fz_drop_pixmap(ctx, pix);
            pix = nullptr;

            if (!isPrerenderRequestStale(generationToken))
            {
                std::lock_guard<std::mutex> lock(m_cacheMutex);
                m_cache[key] = std::make_tuple(buffer, w, h);
                trimRgbCacheLocked(pageNumber, scale);
            }
        }
        fz_catch(ctx)
        {
            if (pix)
                fz_drop_pixmap(ctx, pix);
            prerenderError = true;
            prerenderErrorMsg = "Error prerendering page " + std::to_string(pageNumber);
            prerenderMuPdfMsg = fz_caught_message(ctx);
        }

        if (prerenderError)
        {
            bool isStale = prerenderMuPdfMsg && strstr(prerenderMuPdfMsg, "Prerender request stale");
            if (!isStale)
            {
                if (prerenderMuPdfMsg && strlen(prerenderMuPdfMsg) > 0)
                {
                    prerenderErrorMsg += ": " + std::string(prerenderMuPdfMsg);
                }
                std::cerr << "MuPdfDocument: " << prerenderErrorMsg << std::endl;
            }
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << "Exception during prerender of page " << pageNumber << ": " << e.what() << std::endl;
    }
}

void MuPdfDocument::prerenderAdjacentPagesInternal(int currentPage, int scale, uint64_t generationToken)
{
    if (isPrerenderRequestStale(generationToken))
    {
        return;
    }

    int knownCount = m_pageCount.load();

    if (currentPage + 1 < knownCount)
    {
        prerenderPageInternal(currentPage + 1, scale, generationToken);
    }

    if (isPrerenderRequestStale(generationToken))
    {
        return;
    }

    if (currentPage - 1 >= 0)
    {
        prerenderPageInternal(currentPage - 1, scale, generationToken);
    }

    if (isPrerenderRequestStale(generationToken))
    {
        return;
    }

    if (currentPage + 2 < knownCount)
    {
        prerenderPageInternal(currentPage + 2, scale, generationToken);
    }
}
