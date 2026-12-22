// Étagère : on glisse des fichiers (ou du texte) sur l'île pour les mettre
// de côté, puis on les reprend en les faisant glisser ailleurs (comme le
// « Files Tray » de NotchNook). Un clic sur un élément l'ouvre.
#include "app.h"
#include "widgets.h"

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <string>

#if defined(_WIN32)
#include <windows.h>
#include <ole2.h>
#include <shlobj.h>
#include <shellapi.h>
#else
#include <GLFW/glfw3.h>
#include <filesystem>
#include "linux_compat.h"
#include "linux_desktop.h"
#endif

namespace
{
int pressedItem = -1;
POINT pressedAt {};

#if defined(_WIN32)
HWND islandWindow = nullptr;

std::wstring widen(const std::string& text)
{
    if (text.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
    return out;
}

std::string narrow(const wchar_t* text)
{
    if (!text) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<std::size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), n, nullptr, nullptr);
    return out;
}

bool has_format(IDataObject* data, CLIPFORMAT format)
{
    FORMATETC fmt { format, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    return data && data->QueryGetData(&fmt) == S_OK;
}

// Cible de dépôt : l'île s'ouvre sur l'étagère pendant le glissement.
class DropTarget : public IDropTarget
{
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override
    {
        if (riid == IID_IUnknown || riid == IID_IDropTarget) { *out = static_cast<IDropTarget*>(this); AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return refs > 1 ? --refs : 1; }

    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data, DWORD, POINTL, DWORD* effect) override
    {
        accepted = has_format(data, CF_HDROP) || has_format(data, CF_UNICODETEXT);
        *effect = accepted ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        if (accepted && !dragging)
        {
            app.shelfDragOver = true;
            app.tab = Tab::eShelf;
            app.expandRequested = true;
            app.rebuildRequested = true;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* effect) override
    {
        *effect = accepted ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() override
    {
        app.shelfDragOver = false;
        app.rebuildRequested = true;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* data, DWORD, POINTL, DWORD* effect) override
    {
        app.shelfDragOver = false;
        *effect = DROPEFFECT_NONE;
        if (dragging) return S_OK; // l'élément revient sur l'étagère : rien à faire
        FORMATETC files { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        FORMATETC text { CF_UNICODETEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM medium {};
        if (data->GetData(&files, &medium) == S_OK)
        {
            HDROP drop = static_cast<HDROP>(GlobalLock(medium.hGlobal));
            if (drop)
            {
                const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
                for (UINT i = 0; i < count; ++i)
                {
                    wchar_t path[MAX_PATH] {};
                    if (!DragQueryFileW(drop, i, path, MAX_PATH)) continue;
                    App::ShelfItem item;
                    item.path = narrow(path);
                    std::wstring name = path;
                    const std::size_t slash = name.find_last_of(L"\\/");
                    item.name = narrow(slash == std::wstring::npos ? name.c_str() : name.c_str() + slash + 1);
                    const bool known = std::any_of(app.shelf.begin(), app.shelf.end(),
                        [&](const App::ShelfItem& existing) { return !existing.text && existing.path == item.path; });
                    if (!known) app.shelf.push_back(item);
                }
                GlobalUnlock(medium.hGlobal);
            }
            ReleaseStgMedium(&medium);
            *effect = DROPEFFECT_COPY;
        }
        else if (data->GetData(&text, &medium) == S_OK)
        {
            if (const wchar_t* value = static_cast<const wchar_t*>(GlobalLock(medium.hGlobal)))
            {
                App::ShelfItem item;
                item.text = true;
                item.path = narrow(value);
                std::string preview = item.path.substr(0, 60);
                for (char& c : preview) if (c == '\r' || c == '\n' || c == '\t') c = ' ';
                item.name = preview;
                app.shelf.push_back(item);
                GlobalUnlock(medium.hGlobal);
            }
            ReleaseStgMedium(&medium);
            *effect = DROPEFFECT_COPY;
        }
        app.tab = Tab::eShelf;
        app.expandRequested = true;
        app.rebuildRequested = true;
        return S_OK;
    }
    bool dragging = false; // un élément de l'étagère est en train d'en sortir
private:
    ULONG refs = 1;
    bool accepted = false;
};

class DropSource : public IDropSource
{
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override
    {
        if (riid == IID_IUnknown || riid == IID_IDropSource) { *out = static_cast<IDropSource*>(this); AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escape, DWORD keys) override
    {
        if (escape) return DRAGDROP_S_CANCEL;
        if (!(keys & MK_LBUTTON)) return DRAGDROP_S_DROP;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; }
};

DropTarget target;
DropSource source;

// Données à glisser : le fichier (comme depuis l'Explorateur) ou le texte.
IDataObject* make_data(const App::ShelfItem& item)
{
    IDataObject* data = nullptr;
    if (!item.text)
    {
        PIDLIST_ABSOLUTE full = nullptr;
        if (FAILED(SHParseDisplayName(widen(item.path).c_str(), nullptr, &full, 0, nullptr)) || !full) return nullptr;
        PIDLIST_ABSOLUTE parent = ILClone(full);
        ILRemoveLastID(parent);
        PCUITEMID_CHILD child = ILFindLastID(full);
        SHCreateDataObject(parent, 1, &child, nullptr, IID_IDataObject, reinterpret_cast<void**>(&data));
        ILFree(parent);
        ILFree(full);
        return data;
    }
    if (FAILED(SHCreateDataObject(nullptr, 0, nullptr, nullptr, IID_IDataObject, reinterpret_cast<void**>(&data))) || !data) return nullptr;
    const std::wstring text = widen(item.path);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
    if (memory)
    {
        std::copy(text.c_str(), text.c_str() + text.size() + 1, static_cast<wchar_t*>(GlobalLock(memory)));
        GlobalUnlock(memory);
        FORMATETC fmt { CF_UNICODETEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM medium {};
        medium.tymed = TYMED_HGLOBAL;
        medium.hGlobal = memory;
        if (FAILED(data->SetData(&fmt, &medium, TRUE))) GlobalFree(memory);
    }
    return data;
}

void drag_out(int index)
{
    if (index < 0 || index >= static_cast<int>(app.shelf.size())) return;
    IDataObject* data = make_data(app.shelf[static_cast<std::size_t>(index)]);
    if (!data) return;
    DWORD effect = DROPEFFECT_NONE;
    target.dragging = true;
    const HRESULT result = DoDragDrop(data, &source, DROPEFFECT_COPY | DROPEFFECT_MOVE, &effect);
    target.dragging = false;
    data->Release();
    // Repris (déposé ailleurs) : il quitte l'étagère.
    if (result == DRAGDROP_S_DROP && effect != DROPEFFECT_NONE && index < static_cast<int>(app.shelf.size()))
    {
        app.shelf.erase(app.shelf.begin() + index);
    }
    app.rebuildRequested = true;
}

void open_item(int index)
{
    if (index < 0 || index >= static_cast<int>(app.shelf.size())) return;
    const App::ShelfItem& item = app.shelf[static_cast<std::size_t>(index)];
    if (!item.text) ShellExecuteW(nullptr, L"open", widen(item.path).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
#else
// Linux : ouverture avec l'application par défaut (xdg-open).
void open_item(int index)
{
    if (index < 0 || index >= static_cast<int>(app.shelf.size())) return;
    const App::ShelfItem& item = app.shelf[static_cast<std::size_t>(index)];
    if (item.text) return;
    std::string quoted = "'";
    for (char c : item.path) quoted += c == '\'' ? std::string("'\\''") : std::string(1, c);
    quoted += "'";
#if defined(__APPLE__)
    const std::string command = "open " + quoted + " >/dev/null 2>&1 &";
#else
    const std::string command = "xdg-open " + quoted + " >/dev/null 2>&1 &";
#endif
    if (std::system(command.c_str()) != 0) {}
}

// Glisser-déposer : le glissement est deviné (bouton appuyé hors de l'îlot,
// puis curseur sur l'îlot) ; le dépôt arrive par le moteur (XDND).
int draggedItem = -1;          // élément en train de sortir de l'étagère
bool pressStartedOutside = false;
bool wasDown = false;
#endif

bool is_image(const std::string& name)
{
    std::string lower = name;
    for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const char* ext : { ".png", ".jpg", ".jpeg", ".bmp", ".gif", ".webp" })
    {
        const std::string e = ext;
        if (lower.size() > e.size() && lower.compare(lower.size() - e.size(), e.size(), e) == 0) return true;
    }
    return false;
}

std::string extension(const std::string& name)
{
    const std::size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot + 1 >= name.size() || name.size() - dot > 6) return {};
    std::string e = name.substr(dot + 1);
    for (char& c : e) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return e;
}
} // namespace

#if !defined(_WIN32)
// Fichiers déposés sur la fenêtre. (Le composant de dépôt du moteur repeint la
// forme qui le porte : on lit donc directement l'événement.)
namespace
{
GLFWdropfun previousDrop = nullptr;

void on_drop(GLFWwindow* window, int count, const char** paths)
{
    for (int i = 0; i < count; ++i)
    {
        const std::filesystem::path path(paths[i]);
        App::ShelfItem item;
        item.path = path.string();
        item.name = path.filename().string();
        const bool known = std::any_of(app.shelf.begin(), app.shelf.end(),
            [&](const App::ShelfItem& existing) { return !existing.text && existing.path == item.path; });
        if (!known && !item.name.empty()) app.shelf.push_back(item);
    }
    app.shelfDragOver = false;
    app.tab = Tab::eShelf;
    app.expandRequested = true;
    app.rebuildRequested = true;
    if (previousDrop) previousDrop(window, count, paths);
}
} // namespace
#endif

void shelf_initialise()
{
#if defined(_WIN32)
    islandWindow = static_cast<HWND>(glfw_native_window_handle(app.window->native_window()));
    if (islandWindow) RegisterDragDrop(islandWindow, &target);
#else
    previousDrop = glfwSetDropCallback(app.window->native_window(), on_drop);
#endif
}

void shelf_shutdown()
{
#if defined(_WIN32)
    if (islandWindow) RevokeDragDrop(islandWindow);
#endif
}

// Glisser un élément hors de l'étagère : démarre dès que la souris bouge.
void shelf_update()
{
#if !defined(_WIN32)
    const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    POINT cursor {};
    GetCursorPos(&cursor);
    const glm::vec2 origin = island_screen_origin();
    const float factor = std::max(app.scale, 0.1f);
    const float lx = (static_cast<float>(cursor.x) - origin.x) / factor;
    const float ly = (static_cast<float>(cursor.y) - origin.y) / factor;
    const glm::vec2 size = island_target_size();
    const bool overIsland = lx >= -10.0f && ly >= -10.0f && lx <= size.x + 10.0f && ly <= size.y + 10.0f;
    if (down && !wasDown) pressStartedOutside = !overIsland;
    // Un fichier glissé depuis une autre fenêtre arrive sur l'îlot : on ouvre l'étagère.
    if (down && pressStartedOutside && overIsland && !app.shelfDragOver)
    {
        app.shelfDragOver = true;
        app.tab = Tab::eShelf;
        app.expandRequested = true;
        app.rebuildRequested = true;
    }
#if defined(__linux__)
    // Un élément est en train de sortir vers une autre application.
    if (draggedItem >= 0)
    {
        const DragState state = desktop_drag_update();
        if (state == DragState::eRunning) { wasDown = down; return; }
        // Déposé ailleurs : il quitte l'étagère.
        if (state == DragState::eDropped && draggedItem < static_cast<int>(app.shelf.size()))
            app.shelf.erase(app.shelf.begin() + draggedItem);
        draggedItem = -1;
        pressedItem = -1;
        pressStartedOutside = false;
        wasDown = down;
        app.rebuildRequested = true;
        return;
    }
    if (down && pressedItem >= 0 && pressedItem < static_cast<int>(app.shelf.size()) &&
        (std::abs(cursor.x - pressedAt.x) > 5 || std::abs(cursor.y - pressedAt.y) > 5))
    {
        const App::ShelfItem& item = app.shelf[static_cast<std::size_t>(pressedItem)];
        const int index = pressedItem;
        pressedItem = -1; // plus un clic : il ne s'ouvrira pas au relâchement
        if (desktop_drag_begin(item.text, item.path)) draggedItem = index;
        wasDown = down;
        return;
    }
#endif
    if (!down && wasDown)
    {
        if (app.shelfDragOver) { app.shelfDragOver = false; app.rebuildRequested = true; }
        // Simple clic sur un élément : l'ouvrir.
        if (pressedItem >= 0) open_item(pressedItem);
        pressedItem = -1;
    }
    wasDown = down;
#endif
#if defined(_WIN32)
    if (pressedItem < 0) return;
    if (!(GetAsyncKeyState(VK_LBUTTON) & 0x8000))
    {
        const int index = pressedItem;
        pressedItem = -1;
        open_item(index); // simple clic : ouvrir
        return;
    }
    POINT cursor {};
    GetCursorPos(&cursor);
    if (std::abs(cursor.x - pressedAt.x) > 5 || std::abs(cursor.y - pressedAt.y) > 5)
    {
        const int index = pressedItem;
        pressedItem = -1;
        drag_out(index);
    }
#endif
}

void build_shelf(UiWindowContext& view)
{
    const glm::vec2 size = sizes::kShelfSize;
    const float top = 54.0f;
    const float zoneH = size.y - top - 16.0f;
    if (app.shelf.empty() || app.shelfDragOver)
    {
        // Zone de dépôt en pointillés (tirets dessinés).
        const float left = 22.0f;
        const float w = size.x - left * 2.0f;
        const std::string line = app.shelfDragOver ? colours::accent() : colours::fg(0x40);
        for (float x = left + 8.0f; x < left + w - 8.0f; x += 14.0f)
        {
            iblock(view, line, 1.0f).at(UiAlignment::eTopLeft).offset(x, top).size(8.0f, 2.0f).layer(2);
            iblock(view, line, 1.0f).at(UiAlignment::eTopLeft).offset(x, top + zoneH - 2.0f).size(8.0f, 2.0f).layer(2);
        }
        for (float y = top + 8.0f; y < top + zoneH - 8.0f; y += 14.0f)
        {
            iblock(view, line, 1.0f).at(UiAlignment::eTopLeft).offset(left, y).size(2.0f, 8.0f).layer(2);
            iblock(view, line, 1.0f).at(UiAlignment::eTopLeft).offset(left + w - 2.0f, y).size(2.0f, 8.0f).layer(2);
        }
        if (app.iconShelf.valid())
        {
            const entt::entity icon = view.ui.media(app.iconShelf, { 28.0f, 28.0f });
            view.ui.place(icon).inside(app.island).at(UiAlignment::eTopCenter).offset(0.0f, top + zoneH * 0.5f - 30.0f).size(28.0f, 28.0f).layer(2);
            ui_tint_icon_media(view.ui.scene(), icon, app.shelfDragOver ? colours::accent() : colours::fg(0x99));
        }
        weight(view, itext(view, tr(app.shelfDragOver ? "L\xC3\xA2" "che pour d\xC3\xA9poser" : "Glisse des fichiers ici pour les garder sous la main"),
            13.5f, app.shelfDragOver ? colours::accent() : colours::secondary()).at(UiAlignment::eTopCenter)
            .offset(0.0f, top + zoneH * 0.5f + 6.0f).layer(2), 550.0f);
        return;
    }
    // Les éléments : vignette (image) ou document avec son extension, nom dessous.
    const float tile = 84.0f;
    const float gap = 10.0f;
    const int maxTiles = static_cast<int>((size.x - 40.0f + gap) / (tile + gap));
    const int count = std::min(static_cast<int>(app.shelf.size()), maxTiles);
    const float startX = (size.x - (static_cast<float>(count) * (tile + gap) - gap)) * 0.5f;
    for (int i = 0; i < count; ++i)
    {
        const App::ShelfItem& item = app.shelf[static_cast<std::size_t>(i)];
        const float x = startX + static_cast<float>(i) * (tile + gap);
        UiButtonOptions options = pill_button(colours::fg(0x0F), colours::fg(0x1F), colours::text());
        options.cornerRadius = 14.0f;
        const int index = i;
        const UiControlHandle button = ui_create_text_button(view.ui, view.fontAtlas, "", { tile, zoneH }, 2, 0, std::move(options));
        // Appui : on retient l'élément ; s'il bouge, il sort de l'étagère.
        if (ButtonInputComponent* input = view.ui.registry().try_get<ButtonInputComponent>(button.root))
        {
            input->onPress = [index](const PointerInputEvent&) {
                pressedItem = index;
                GetCursorPos(&pressedAt);
            };
        }
        view.ui.place(button.root).inside(app.island).at(UiAlignment::eTopLeft).offset(x, top).size(tile, zoneH).layer(2);
        const float art = 50.0f;
        if (!item.text && is_image(item.name))
        {
            Media2DLoadOptions thumb {};
            thumb.rasterWidth = 160;
            thumb.rasterHeight = 160;
            const Media2DHandle image = view.engine.load_media_2d(item.path, thumb);
            if (image.valid())
            {
                const entt::entity e = view.ui.media(image, { art, art });
                view.ui.place(e).inside(button.root).at(UiAlignment::eTopCenter).offset(0.0f, 12.0f).size(art, art).layer(3);
            }
        }
        else
        {
            // Document : page claire avec le coin plié et l'extension.
            const entt::entity page = view.block(item.text ? colours::accent(0.85f) : std::string("#F2F2F7FF"), 6.0f)
                .inside(button.root).at(UiAlignment::eTopCenter).offset(0.0f, 12.0f).size(art * 0.78f, art).layer(3).entity();
            view.ui.registry().emplace_or_replace<InputTransparent2DComponent>(page);
            const std::string label = item.text ? std::string("Aa") : extension(item.name);
            if (!label.empty())
            {
                const UiPlacement p = view.text(label, 10.5f, item.text ? "#FFFFFFFF" : "#3A3A3CFF");
                UiPlacement placed = p;
                placed.inside(page).at(UiAlignment::eCenter).layer(4);
                weight(view, placed, 700.0f);
                view.ui.registry().emplace_or_replace<InputTransparent2DComponent>(placed.entity());
            }
        }
        UiPlacement name = view.text(fit_text(view.fontAtlas, item.name, 11.5f, tile - 12.0f), 11.5f, colours::text());
        name.inside(button.root).at(UiAlignment::eTopCenter).offset(0.0f, 12.0f + art + 10.0f).layer(3);
        view.ui.registry().emplace_or_replace<InputTransparent2DComponent>(name.entity());
        // × pour retirer sans reprendre.
        UiButtonOptions remove = pill_button(colours::fg(0x33), colours::fg(0x4D), colours::text());
        remove.cornerRadius = 9.0f;
        remove.onClick = [index](const PointerInputEvent&) {
            if (index < static_cast<int>(app.shelf.size())) app.shelf.erase(app.shelf.begin() + index);
            app.rebuildRequested = true;
        };
        const UiControlHandle close = ui_create_text_button(view.ui, view.fontAtlas, "", { 18.0f, 18.0f }, 4, 0, std::move(remove));
        view.ui.place(close.root).inside(button.root).at(UiAlignment::eTopRight).offset(-5.0f, 5.0f).size(18.0f, 18.0f).layer(4);
        if (app.iconClose.valid())
        {
            const entt::entity x = view.ui.media(app.iconClose, { 7.0f, 7.0f });
            view.ui.place(x).inside(close.root).at(UiAlignment::eCenter).size(7.0f, 7.0f).layer(5);
            ui_tint_icon_media(view.ui.scene(), x, colours::fg(0xE6));
        }
    }
    if (static_cast<int>(app.shelf.size()) > count)
    {
        itext(view, "+" + std::to_string(app.shelf.size() - static_cast<std::size_t>(count)), 12.0f, colours::secondary())
            .at(UiAlignment::eTopRight).offset(-18.0f, top - 18.0f).layer(2);
    }
    // Tout vider.
    UiButtonOptions clear = pill_button(colours::fg(0x14), colours::fg(0x24), colours::fg(0xCC));
    clear.cornerRadius = 13.0f;
    clear.fontSize = 12.5f;
    clear.onClick = [](const PointerInputEvent&) { app.shelf.clear(); app.rebuildRequested = true; };
    add_button(view, tr("Tout retirer"), { 90.0f, 26.0f }, UiAlignment::eTopRight, { -52.0f, 16.0f }, std::move(clear));
}
