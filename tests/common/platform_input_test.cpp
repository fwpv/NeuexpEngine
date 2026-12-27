#include "app/platform.h"
#include "platform_test_diagnostics.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <X11/keysym.h>
#include <X11/XKBlib.h>
#include <X11/Xlib.h>
#include <X11/Xproto.h>
#include <X11/Xutil.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifndef _WIN32
// Подменяется результат XIM; обычные нажатия проходят через Xutf8LookupString.
namespace
{
std::string pendingCommit;
bool commitArmed = false;
bool filterNextKey = false;
bool legacyRepeat = false;
bool failLockState = false;
int ungrabPointerCalls = 0;

// Поиск затрагивает чужие окна: они могут исчезнуть после XQueryTree.
// Подмена обработчика действует только во время поиска и только для BadWindow
// от чтения свойств/дерева на тестовом соединении. Остальные ошибки не скрываются.
class WindowLookupErrors
{
public:
    explicit WindowLookupErrors(Display* display)
        : display(display)
    {
        XSync(display, False);
        previous = XSetErrorHandler(handle);
        active = this;
    }

    ~WindowLookupErrors()
    {
        XSync(display, False);
        XSetErrorHandler(previous);
        active = nullptr;
    }

    WindowLookupErrors(const WindowLookupErrors&) = delete;
    WindowLookupErrors& operator=(const WindowLookupErrors&) = delete;

private:
    static int handle(Display* display, XErrorEvent* error)
    {
        if (display == active->display && error->error_code == BadWindow
            && (error->request_code == X_GetProperty || error->request_code == X_QueryTree)) {
            return 0;
        }
        return active->previous(display, error);
    }

    Display* display;
    XErrorHandler previous = nullptr;
    inline static WindowLookupErrors* active = nullptr;
};
}
extern "C" Status __real_XkbGetState(Display*, unsigned int, XkbStatePtr);
extern "C" Status __wrap_XkbGetState(Display* display, unsigned int device, XkbStatePtr state)
{
    return failLockState ? BadAlloc : __real_XkbGetState(display, device, state);
}

// Моделируем переназначения без изменения раскладки рабочего стола.
extern "C" unsigned int __real_XkbKeysymToModifiers(Display*, KeySym);
extern "C" unsigned int __wrap_XkbKeysymToModifiers(Display* display, KeySym symbol)
{
    switch (symbol) {
        case XK_Alt_L: case XK_Alt_R: return Mod1Mask;
        case XK_Meta_L: return Mod1Mask | Mod4Mask;
        case XK_Meta_R: return Mod3Mask;
        case XK_Mode_switch: return Mod5Mask;
        case XK_ISO_Level3_Shift: case XK_Super_L: case XK_Super_R: return 0;
        default: return __real_XkbKeysymToModifiers(display, symbol);
    }
}

extern "C" int __real_XUngrabPointer(Display*, Time);
extern "C" int __wrap_XUngrabPointer(Display* display, Time time)
{
    ++ungrabPointerCalls;
    return __real_XUngrabPointer(display, time);
}
// Уведомления XKB поступают в тестовое окно без изменения блокировок рабочего стола.
extern "C" int __real_XNextEvent(Display*, XEvent*);
extern "C" int __wrap_XNextEvent(Display* display, XEvent* event)
{
    const int result = __real_XNextEvent(display, event);
    if (event->type == ClientMessage
        && event->xclient.message_type == XInternAtom(display, "ENGINE_TEST_LOCK_STATE", False)) {
        int opcode = 0;
        int eventBase = 0;
        int errorBase = 0;
        int major = XkbMajorVersion;
        int minor = XkbMinorVersion;
        XkbQueryExtension(display, &opcode, &eventBase, &errorBase, &major, &minor);
        XkbEvent keyboardEvent = {};
        keyboardEvent.state.type = eventBase;
        keyboardEvent.state.display = display;
        keyboardEvent.state.xkb_type = XkbStateNotify;
        keyboardEvent.state.device = XkbUseCoreKbd;
        keyboardEvent.state.changed = XkbModifierLockMask;
        keyboardEvent.state.locked_mods = static_cast<unsigned int>(event->xclient.data.l[0]);
        static_assert(sizeof(keyboardEvent) <= sizeof(*event));
        std::memcpy(event, &keyboardEvent, sizeof(keyboardEvent));
    }
    return result;
}

extern "C" Bool __real_XkbSetDetectableAutoRepeat(Display*, Bool, Bool*);
extern "C" Bool __wrap_XkbSetDetectableAutoRepeat(Display* display, Bool detectable, Bool* supported)
{
    if (legacyRepeat) {
        *supported = False;
        return False;
    }
    return __real_XkbSetDetectableAutoRepeat(display, detectable, supported);
}

extern "C" Bool __real_XFilterEvent(XEvent*, Window);
extern "C" Bool __wrap_XFilterEvent(XEvent* event, Window window)
{
    if (filterNextKey && event->type == KeyPress) {
        filterNextKey = false;
        return True;
    }
    return __real_XFilterEvent(event, window);
}
extern "C" int __real_Xutf8LookupString(XIC, XKeyPressedEvent*, char*, int, KeySym*, Status*);
extern "C" int __wrap_Xutf8LookupString(XIC context, XKeyPressedEvent* event, char* buffer,
    int capacity, KeySym* symbol, Status* status)
{
    if (!commitArmed) {
        return __real_Xutf8LookupString(context, event, buffer, capacity, symbol, status);
    }
    const int length = static_cast<int>(pendingCommit.size());
    if (capacity < length) {
        *status = XBufferOverflow;
        return length;
    }
    std::memcpy(buffer, pendingCommit.data(), pendingCommit.size());
    *status = XLookupChars;
    commitArmed = false;
    return length;
}
#endif

namespace
{
using NeuexpEngine::EventType;
using NeuexpEngine::Key;
using NeuexpEngine::MouseButton;

void require(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void pump()
{
    Platform::Error error;
    require(PlatformTest::checkOperation(Platform::processEvents(error), error), "Event processing failed.");
}

const NeuexpEngine::Event* findEvent(EventType type, Key key = Key::Unknown)
{
    for (const auto& event : Platform::events()) {
        if (event.type == type && (key == Key::Unknown || event.key == key)) {
            return &event;
        }
    }
    return nullptr;
}

struct NativeInput
{
#ifdef _WIN32
    HWND window = nullptr;
    HKL layout = nullptr;
    bool ownsLayout = false;

    NativeInput()
    {
        window = FindWindowW(L"EngineWindow", L"Engine input test");
        require(window != nullptr, "Test window not found.");
        const int count = GetKeyboardLayoutList(0, nullptr);
        std::vector<HKL> layouts(static_cast<std::size_t>(count));
        GetKeyboardLayoutList(count, layouts.data());
        layout = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
        require(layout != nullptr, "US keyboard layout is unavailable.");
        ownsLayout = std::find(layouts.begin(), layouts.end(), layout) == layouts.end();
    }

    ~NativeInput()
    {
        if (ownsLayout) {
            UnloadKeyboardLayout(layout);
        }
    }

    void send(UINT type, WPARAM value = 0, LPARAM data = 0)
    {
        require(PostMessageW(window, type, value, data) != FALSE, "PostMessage failed.");
    }

    void key(unsigned int code, bool down, bool repeat = false)
    {
        // LPARAM клавиатурного сообщения хранит число повторов в битах 0–15,
        // scan code в 16–23, признак E0 в 24, прежнее удержание в 30 и отпускание в 31.
        const UINT scan = MapVirtualKeyExW(code, MAPVK_VK_TO_VSC_EX, layout);
        LPARAM data = 1 | (static_cast<LPARAM>(scan & 0xffU) << 16);
        if ((scan & 0xff00U) == 0xe000U || (code >= VK_PRIOR && code <= VK_DOWN)
            || code == VK_INSERT || code == VK_DELETE || code == VK_DIVIDE) {
            data |= static_cast<LPARAM>(1) << 24;
        }
        if (!down || repeat) {
            data |= static_cast<LPARAM>(1) << 30;
        }
        if (!down) {
            data |= static_cast<LPARAM>(1) << 31;
        }
        send(down ? WM_KEYDOWN : WM_KEYUP, code, data);
    }

    void focus(bool focused)
    {
        // SendMessage проверяет также сообщения, пришедшие между processEvents.
        SendMessageW(window, focused ? WM_SETFOCUS : WM_KILLFOCUS, 0, 0);
    }

    void motion(int x, int y)
    {
        send(WM_MOUSEMOVE, 0, MAKELPARAM(static_cast<WORD>(x), static_cast<WORD>(y)));
    }

    void button(MouseButton button, bool down, int x = 23, int y = 42)
    {
        UINT message = 0;
        WPARAM data = 0;
        switch (button) {
            case MouseButton::Left: message = down ? WM_LBUTTONDOWN : WM_LBUTTONUP; break;
            case MouseButton::Right: message = down ? WM_RBUTTONDOWN : WM_RBUTTONUP; break;
            case MouseButton::Middle: message = down ? WM_MBUTTONDOWN : WM_MBUTTONUP; break;
            default:
                message = down ? WM_XBUTTONDOWN : WM_XBUTTONUP;
                data = MAKEWPARAM(0, button == MouseButton::Back ? XBUTTON1 : XBUTTON2);
                break;
        }
        send(message, data, MAKELPARAM(static_cast<WORD>(x), static_cast<WORD>(y)));
    }

    void wheel(bool horizontal, int amount)
    {
        POINT position = { 23, 42 };
        require(ClientToScreen(window, &position) != FALSE, "ClientToScreen failed.");
        send(horizontal ? WM_MOUSEHWHEEL : WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(amount * WHEEL_DELTA)),
            MAKELPARAM(static_cast<WORD>(position.x), static_cast<WORD>(position.y)));
    }

    void flush()
    {
    }
#else
    Display* display = nullptr;
    Window window = None;

    Window findWindow(Window root, const char* expectedTitle)
    {
        // Тест однопоточный; рекурсия выполняется под одним временным обработчиком.
        WindowLookupErrors lookupErrors(display);
        return findWindowInTree(root, expectedTitle);
    }

    Window findWindowInTree(Window root, const char* expectedTitle)
    {
        // WM_NAME хранится как UTF8_STRING, включая ASCII-заголовки.
        XTextProperty title = {};
        const bool titleRead = XGetWMName(display, root, &title) != 0;
        const Atom utf8 = XInternAtom(display, "UTF8_STRING", False);
        const std::size_t expectedLength = std::strlen(expectedTitle);
        const bool found = titleRead && title.value && title.encoding == utf8
            && title.format == 8 && title.nitems == expectedLength
            && std::memcmp(title.value, expectedTitle, expectedLength) == 0;
        if (title.value) { XFree(title.value); }
        if (found) { return root; }
        Window parent = None;
        Window actualRoot = None;
        Window* children = nullptr;
        unsigned int count = 0;
        Window result = None;
        if (XQueryTree(display, root, &actualRoot, &parent, &children, &count)) {
            for (unsigned int index = 0; index < count && result == None; ++index) {
                result = findWindowInTree(children[index], expectedTitle);
            }
        }
        if (children) { XFree(children); }
        return result;
    }

    explicit NativeInput(const char* expectedTitle = "Engine input test")
    {
        display = XOpenDisplay(nullptr);
        require(display != nullptr, "Could not open test display.");
        try {
            window = findWindow(DefaultRootWindow(display), expectedTitle);
            require(window != None, "Test window not found.");
        } catch (...) {
            // Деструктор NativeInput не вызывается, если его конструктор выбросил исключение.
            XCloseDisplay(display);
            display = nullptr;
            throw;
        }
    }

    ~NativeInput()
    {
        if (display) {
            XCloseDisplay(display);
        }
    }

    void send(XEvent& event, long mask)
    {
        event.xany.display = display;
        event.xany.window = window;
        require(XSendEvent(display, window, False, mask, &event) != 0, "XSendEvent failed.");
    }

    void key(unsigned int symbol, bool down, bool = false, unsigned int state = 0)
    {
        XEvent event = {};
        event.xkey.type = down ? KeyPress : KeyRelease;
        event.xkey.keycode = XKeysymToKeycode(display, symbol);
        require(event.xkey.keycode != 0, "Requested key is absent in the test keyboard mapping.");
        event.xkey.state = state;
        event.xkey.root = DefaultRootWindow(display);
        event.xkey.same_screen = True;
        // Разные времена отличают короткое нажатие от старой пары autorepeat.
        static Time time = 1;
        event.xkey.time = time++;
        send(event, down ? KeyPressMask : KeyReleaseMask);
    }

    void focus(bool focused)
    {
        XEvent event = {};
        event.xfocus.type = focused ? FocusIn : FocusOut;
        event.xfocus.mode = NotifyNormal;
        event.xfocus.detail = NotifyNonlinear;
        send(event, FocusChangeMask);
    }

    void motion(int x, int y)
    {
        XEvent event = {};
        event.xmotion.type = MotionNotify;
        event.xmotion.x = x;
        event.xmotion.y = y;
        event.xmotion.same_screen = True;
        send(event, PointerMotionMask);
    }

    void nativeButton(unsigned int code, bool down, int x, int y)
    {
        XEvent event = {};
        event.xbutton.type = down ? ButtonPress : ButtonRelease;
        event.xbutton.button = code;
        event.xbutton.x = x;
        event.xbutton.y = y;
        event.xbutton.same_screen = True;
        send(event, down ? ButtonPressMask : ButtonReleaseMask);
    }

    void button(MouseButton button, bool down, int x = 23, int y = 42)
    {
        unsigned int code = 0;
        switch (button) {
            case MouseButton::Left: code = 1; break;
            case MouseButton::Middle: code = 2; break;
            case MouseButton::Right: code = 3; break;
            case MouseButton::Back: code = 8; break;
            case MouseButton::Forward: code = 9; break;
            default: break;
        }
        nativeButton(code, down, x, y);
    }

    void wheel(bool horizontal, int amount)
    {
        const unsigned int code = horizontal ? (amount > 0 ? 7U : 6U) : (amount > 0 ? 4U : 5U);
        for (int index = 0; index < std::abs(amount); ++index) {
            nativeButton(code, true, 23, 42);
            nativeButton(code, false, 23, 42);
        }
    }

    void flush()
    {
        XSync(display, False);
    }
#endif

    void frame()
    {
        flush();
        pump();
    }
};

void keyboard(NativeInput& native)
{
    native.focus(true);
    native.frame();
    require(Platform::input().focused(), "Input did not receive focus.");
    std::vector<std::pair<Key, unsigned int>> keys;
    for (int index = 0; index < 26; ++index) {
#ifdef _WIN32
        const unsigned int code = static_cast<unsigned int>('A' + index);
#else
        const unsigned int code = static_cast<unsigned int>('a' + index);
#endif
        keys.emplace_back(static_cast<Key>(static_cast<int>(Key::A) + index), code);
    }
    for (int index = 0; index < 10; ++index) {
        keys.emplace_back(static_cast<Key>(static_cast<int>(Key::Digit0) + index), static_cast<unsigned int>('0' + index));
    }
#ifdef _WIN32
    const std::pair<Key, unsigned int> special[] = {
        {Key::Escape, VK_ESCAPE}, {Key::Enter, VK_RETURN}, {Key::Tab, VK_TAB}, {Key::Backspace, VK_BACK},
        {Key::Space, VK_SPACE}, {Key::LeftShift, VK_LSHIFT}, {Key::RightShift, VK_RSHIFT},
        {Key::LeftControl, VK_LCONTROL}, {Key::RightControl, VK_RCONTROL},
        {Key::LeftAlt, VK_LMENU}, {Key::RightAlt, VK_RMENU}, {Key::LeftSuper, VK_LWIN}, {Key::RightSuper, VK_RWIN},
        {Key::Menu, VK_APPS}, {Key::CapsLock, VK_CAPITAL}, {Key::NumLock, VK_NUMLOCK},
        {Key::ScrollLock, VK_SCROLL}, {Key::PrintScreen, VK_SNAPSHOT}, {Key::Pause, VK_PAUSE},
        {Key::Insert, VK_INSERT}, {Key::Delete, VK_DELETE}, {Key::Home, VK_HOME}, {Key::End, VK_END},
        {Key::PageUp, VK_PRIOR}, {Key::PageDown, VK_NEXT}, {Key::ArrowUp, VK_UP}, {Key::ArrowDown, VK_DOWN},
        {Key::ArrowLeft, VK_LEFT}, {Key::ArrowRight, VK_RIGHT},
        {Key::Minus, VK_OEM_MINUS}, {Key::Equal, VK_OEM_PLUS}, {Key::LeftBracket, VK_OEM_4},
        {Key::RightBracket, VK_OEM_6}, {Key::Backslash, VK_OEM_5}, {Key::Semicolon, VK_OEM_1},
        {Key::Apostrophe, VK_OEM_7}, {Key::Grave, VK_OEM_3}, {Key::Comma, VK_OEM_COMMA},
        {Key::Period, VK_OEM_PERIOD}, {Key::Slash, VK_OEM_2}, {Key::InternationalBackslash, VK_OEM_102},
        {Key::NumpadDecimal, VK_DECIMAL}, {Key::NumpadDivide, VK_DIVIDE},
        {Key::NumpadMultiply, VK_MULTIPLY}, {Key::NumpadSubtract, VK_SUBTRACT}, {Key::NumpadAdd, VK_ADD}
    };
    constexpr unsigned int FunctionBase = VK_F1;
    constexpr unsigned int NumpadBase = VK_NUMPAD0;
    constexpr int FunctionCount = 24;
#else
    const std::pair<Key, unsigned int> special[] = {
        {Key::Escape, XK_Escape}, {Key::Enter, XK_Return}, {Key::Tab, XK_Tab}, {Key::Backspace, XK_BackSpace},
        {Key::Space, XK_space}, {Key::LeftShift, XK_Shift_L}, {Key::RightShift, XK_Shift_R},
        {Key::LeftControl, XK_Control_L}, {Key::RightControl, XK_Control_R},
        {Key::LeftAlt, XK_Alt_L}, {Key::RightAlt, XK_Alt_R}, {Key::LeftSuper, XK_Super_L}, {Key::RightSuper, XK_Super_R},
        {Key::Menu, XK_Menu}, {Key::CapsLock, XK_Caps_Lock}, {Key::NumLock, XK_Num_Lock},
        {Key::ScrollLock, XK_Scroll_Lock}, {Key::PrintScreen, XK_Print}, {Key::Pause, XK_Pause},
        {Key::Insert, XK_Insert}, {Key::Delete, XK_Delete}, {Key::Home, XK_Home}, {Key::End, XK_End},
        {Key::PageUp, XK_Page_Up}, {Key::PageDown, XK_Page_Down}, {Key::ArrowUp, XK_Up}, {Key::ArrowDown, XK_Down},
        {Key::ArrowLeft, XK_Left}, {Key::ArrowRight, XK_Right},
        {Key::Minus, XK_minus}, {Key::Equal, XK_equal}, {Key::LeftBracket, XK_bracketleft},
        {Key::RightBracket, XK_bracketright}, {Key::Backslash, XK_backslash}, {Key::Semicolon, XK_semicolon},
        {Key::Apostrophe, XK_apostrophe}, {Key::Grave, XK_grave}, {Key::Comma, XK_comma},
        {Key::Period, XK_period}, {Key::Slash, XK_slash},
        {Key::NumpadEnter, XK_KP_Enter}, {Key::NumpadDecimal, XK_KP_Delete}, {Key::NumpadDivide, XK_KP_Divide},
        {Key::NumpadMultiply, XK_KP_Multiply}, {Key::NumpadSubtract, XK_KP_Subtract}, {Key::NumpadAdd, XK_KP_Add}
    };
    constexpr unsigned int FunctionBase = XK_F1;
    constexpr unsigned int NumpadBase = XK_KP_0;
    constexpr int FunctionCount = 12;
#endif
    keys.insert(keys.end(), std::begin(special), std::end(special));
    for (int index = 0; index < FunctionCount; ++index) {
        keys.emplace_back(static_cast<Key>(static_cast<int>(Key::F1) + index), FunctionBase + static_cast<unsigned int>(index));
    }
    for (int index = 0; index < 10; ++index) {
        keys.emplace_back(static_cast<Key>(static_cast<int>(Key::Numpad0) + index), NumpadBase + static_cast<unsigned int>(index));
    }
    for (const auto& item : keys) {
        native.key(item.second, true);
        native.frame();
        if (!Platform::isKeyPressed(item.first) || !Platform::isKeyDown(item.first)) {
            std::cerr << "Key mapping failed: expected=" << static_cast<int>(item.first) << " native=" << item.second << '\n';
            if (const auto* received = findEvent(EventType::KeyPressed)) {
                std::cerr << "Received engine key=" << static_cast<int>(received->key) << '\n';
            }
#ifndef _WIN32
            XkbDescPtr keyboard = XkbGetKeyboard(native.display, XkbAllComponentsMask, XkbUseCoreKbd);
            const KeyCode code = XKeysymToKeycode(native.display, item.second);
            if (keyboard && keyboard->names && keyboard->names->keys
                && code >= keyboard->min_key_code && code <= keyboard->max_key_code) {
                std::cerr << "XKB keycode=" << static_cast<unsigned int>(code)
                    << " name=" << std::string(keyboard->names->keys[code].name, XkbKeyNameLength) << '\n';
            }
            if (keyboard) {
                XkbFreeKeyboard(keyboard, XkbAllComponentsMask, True);
            }
#endif
            throw std::runtime_error("Physical key mapping failed.");
        }
        native.key(item.second, false);
        native.frame();
        require(Platform::isKeyReleased(item.first) && !Platform::isKeyDown(item.first), "Native key release was lost.");
    }
    const unsigned int a = keys.front().second;
    native.key(a, true);
    native.key(a, false);
    native.frame();
    require(Platform::isKeyPressed(Key::A) && Platform::isKeyReleased(Key::A) && !Platform::isKeyDown(Key::A),
        "A short native press disappeared between frames.");
    const auto* press = findEvent(EventType::KeyPressed, Key::A);
    const auto* release = findEvent(EventType::KeyReleased, Key::A);
    require(press && release && press < release && press->time <= release->time, "Native transition order was lost.");
    native.key(a, true);
    native.frame();
    native.key(a, true, true);
    native.frame();
    const auto* repeated = findEvent(EventType::KeyPressed, Key::A);
    require(!Platform::isKeyPressed(Key::A) && repeated && repeated->repeat, "Native autorepeat became a press.");
    require(!Platform::isCloseRequested(), "Keyboard input requested application close.");
    native.focus(false);
    native.frame();
    const auto* canceled = findEvent(EventType::KeyReleased, Key::A);
    require(!Platform::isKeyDown(Key::A) && Platform::isKeyReleased(Key::A)
        && canceled && canceled->canceled, "Focus loss did not cancel keyboard input.");
    native.key(a, true);
    native.frame();
    require(!Platform::isKeyDown(Key::A), "Unfocused window accepted a key.");
    native.focus(true);
    native.frame();
    require(!Platform::isKeyDown(Key::A), "Focus regain resurrected a key.");
#ifdef _WIN32
    // Цифровой Enter имеет общий VK_RETURN, но отдельный E0 scan code.
    native.send(WM_KEYDOWN, VK_RETURN, 1 | (static_cast<LPARAM>(0x11c) << 16));
    native.send(WM_KEYUP, VK_RETURN, 1 | (static_cast<LPARAM>(0x11c) << 16) | (static_cast<LPARAM>(3) << 30));
    native.frame();
    require(Platform::isKeyPressed(Key::NumpadEnter) && Platform::isKeyReleased(Key::NumpadEnter), "Numpad Enter was merged with Enter.");
    native.send(WM_KEYDOWN, VK_NUMLOCK, 1 | (static_cast<LPARAM>(0x145) << 16));
    native.send(WM_KEYUP, VK_NUMLOCK, 1 | (static_cast<LPARAM>(0x145) << 16) | (static_cast<LPARAM>(3) << 30));
    native.frame();
    require(Platform::isKeyPressed(Key::NumLock) && !Platform::isKeyPressed(Key::Pause), "Extended NumLock became Pause.");
    native.key(VK_LSHIFT, true);
    native.key(VK_RSHIFT, true);
    native.key(VK_LSHIFT, false);
    native.frame();
    require(Platform::input().modifiers().shift, "Native left Shift release cleared right Shift.");
    native.key(VK_RSHIFT, false);
    native.frame();
    require(!Platform::input().modifiers().shift, "Native Shift stayed down.");
#else
    if (legacyRepeat) {
        native.key(XK_a, true);
        native.frame();
        XEvent repeatPair = {};
        repeatPair.xkey.type = KeyRelease;
        repeatPair.xkey.keycode = XKeysymToKeycode(native.display, XK_a);
        repeatPair.xkey.time = 500;
        native.send(repeatPair, KeyReleaseMask);
        repeatPair.xkey.type = KeyPress;
        native.send(repeatPair, KeyPressMask);
        native.frame();
        const auto* legacyEvent = findEvent(EventType::KeyPressed, Key::A);
        require(!Platform::isKeyReleased(Key::A) && !Platform::isKeyPressed(Key::A)
            && Platform::isKeyDown(Key::A) && legacyEvent && legacyEvent->repeat,
            "Legacy X11 autorepeat became release/press.");
        native.key(XK_a, false);
        native.frame();
    }
#endif
}

#ifndef _WIN32
void lockStateFailure(NativeInput& native)
{
    native.focus(false);
    native.frame();
    require(!Platform::input().focused(), "Input did not lose focus before the failure test.");
    failLockState = true;
    native.focus(true);
    native.flush();
    Platform::Error error;
    require(!Platform::processEvents(error), "Keyboard lock query failure was reported as success.");
    require(error.operation == "XkbGetState" && error.nativeCode == BadAlloc && !error.message.empty(),
        "Keyboard lock query failure lost its diagnostic.");
    require(!Platform::input().focused() && !findEvent(EventType::FocusGained),
        "Failed keyboard lock query published focus with fabricated modifiers.");
    Platform::WindowState window;
    require(Platform::windowState(window, error) && !window.focused,
        "Failed keyboard lock query changed the window focus snapshot.");
    failLockState = false;
    native.focus(true);
    native.frame();
    require(Platform::input().focused() && findEvent(EventType::FocusGained),
        "Focus did not recover after the keyboard lock query failure.");
}
#endif

void mouse(NativeInput& native)
{
    // На Windows TrackMouseEvent следит за реальным курсором и может прислать
    // WM_MOUSELEAVE между кадрами; серия движений должна уложиться в один кадр.
    native.motion(10, 20);
    native.motion(30, 40);
    native.motion(25, 50);
    native.frame();
    const auto& mouse = Platform::input().mouse();
    if (mouse.x != 25 || mouse.y != 50 || mouse.deltaX != 15 || mouse.deltaY != 30) {
        std::cerr << "Mouse: " << mouse.x << ',' << mouse.y << " delta=" << mouse.deltaX << ',' << mouse.deltaY << '\n';
        for (const auto& event : Platform::events()) {
            std::cerr << "Event " << static_cast<int>(event.type) << " xy=" << event.x << ',' << event.y
                << " delta=" << event.deltaX << ',' << event.deltaY << '\n';
        }
    }
    require(mouse.x == 25 && mouse.y == 50 && mouse.deltaX == 15 && mouse.deltaY == 30, "Native mouse movement was lost.");
    for (const auto button : { MouseButton::Left, MouseButton::Right, MouseButton::Middle, MouseButton::Back, MouseButton::Forward }) {
        native.button(button, true);
        native.button(button, false, -15, 500);
        native.frame();
        const auto state = Platform::input().button(button);
        require(state.pressed && state.released && !state.down, "Native mouse button transitions were lost.");
        const auto* release = findEvent(EventType::MouseReleased);
        require(release && release->button == button && !release->canceled && release->x == -15 && release->y == 500,
            "Mouse release outside the window lost its button or signed coordinates.");

        // После снятия захвата MouseEntered или MouseMoved может сообщить реальную позицию курсора.
        const auto* lastPosition = release;
        for (const auto& event : Platform::events()) {
            if (event.type == EventType::MouseReleased || event.type == EventType::MouseEntered
                || event.type == EventType::MouseMoved) {
                lastPosition = &event;
            }
        }
        require(mouse.x == lastPosition->x && mouse.y == lastPosition->y,
            "Mouse snapshot does not match the last position after release.");
    }
    native.wheel(false, 2);
    native.wheel(false, -1);
    native.wheel(true, 1);
    native.frame();
    require(mouse.wheelX == 1 && mouse.wheelY == 1 && mouse.x == 23 && mouse.y == 42, "Wheel axes/units/coordinates differ.");
    native.frame();
    require(mouse.wheelX == 0 && mouse.wheelY == 0 && mouse.deltaX == 0, "Mouse deltas survived a frame.");
    native.button(MouseButton::Left, true);
    native.frame();
#ifndef _WIN32
    const int ungrabCallsBeforeFocusLoss = ungrabPointerCalls;
#endif
    native.focus(false);
    native.frame();
#ifndef _WIN32
    require(ungrabPointerCalls > ungrabCallsBeforeFocusLoss, "Focus loss did not release the X11 pointer grab.");
#endif
    require(!Platform::input().button(MouseButton::Left).down
        && Platform::input().button(MouseButton::Left).released, "Focus loss left a mouse button held.");
    native.focus(true);
    native.frame();
#ifdef _WIN32
    native.motion(23, 42);
    native.button(MouseButton::Left, true);
    native.frame();
    require(GetCapture() == native.window && mouse.inside, "Drag did not capture the pointer inside the window.");
    native.motion(-30, -30);
    native.send(WM_MOUSELEAVE);
    native.frame();
    require(mouse.inside && mouse.x == -30 && mouse.y == -30 && !findEvent(EventType::MouseLeft),
        "Captured motion outside the window caused a false mouse leave.");
    native.motion(23, 42);
    native.frame();
    require(mouse.inside && !findEvent(EventType::MouseEntered), "Captured motion caused a false mouse entry.");
    ReleaseCapture();
    native.frame();
    POINT cursor;
    RECT client;
    require(GetCursorPos(&cursor) && ScreenToClient(native.window, &cursor) && GetClientRect(native.window, &client),
        "Could not check the cursor position after capture.");
    require(mouse.inside == (PtInRect(&client, cursor) != FALSE), "Capture loss left stale mouse presence.");
    require(findEvent(EventType::MouseCaptureLost) && !Platform::input().button(MouseButton::Left).down,
        "Capture loss did not cancel drag.");
    native.send(WM_MOUSEWHEEL, MAKEWPARAM(0, 30), 0);
    native.frame();
    require(mouse.wheelY == 0.25, "High resolution wheel lost fractional steps.");
    // Вход проверяется после явного выхода независимо от положения реального курсора.
    native.motion(-1, -1);
    native.motion(15, 20);
    native.frame();
    // Реальный курсор не перемещается тестом: Windows вправе сразу прислать MouseLeave.
    require(findEvent(EventType::MouseEntered), "Mouse entry was lost.");
    native.motion(16, 20);
    native.send(WM_MOUSELEAVE);
#else
    XEvent crossing = {};
    crossing.xcrossing.type = EnterNotify;
    crossing.xcrossing.mode = NotifyNormal;
    native.send(crossing, EnterWindowMask);
    native.frame();
    require(mouse.inside && findEvent(EventType::MouseEntered), "Mouse entry was lost.");
    crossing.xcrossing.type = LeaveNotify;
    native.send(crossing, LeaveWindowMask);
#endif
    native.frame();
    require(!mouse.inside && findEvent(EventType::MouseLeft), "Mouse leave was lost.");
#ifndef _WIN32
    crossing.xcrossing.type = EnterNotify;
    crossing.xcrossing.mode = NotifyGrab;
    crossing.xcrossing.x = 15;
    crossing.xcrossing.y = 20;
    native.send(crossing, EnterWindowMask);
    native.frame();
    require(!mouse.inside && !findEvent(EventType::MouseEntered), "Pointer grab caused a false mouse entry.");

    // При открытии окна под неподвижным курсором вход может прийти лишь после захвата оконного менеджера.
    crossing.xcrossing.mode = NotifyUngrab;
    native.send(crossing, EnterWindowMask);
    native.frame();
    require(mouse.inside && mouse.x == 15 && mouse.y == 20 && findEvent(EventType::MouseEntered),
        "Mouse entry after the window manager released the pointer was lost.");
    native.frame();
    require(mouse.inside && !findEvent(EventType::MouseEntered), "Mouse entry did not persist without motion.");

    crossing.xcrossing.type = LeaveNotify;
    crossing.xcrossing.mode = NotifyGrab;
    native.send(crossing, LeaveWindowMask);
    native.frame();
    require(mouse.inside && !findEvent(EventType::MouseLeft), "Pointer grab caused a false mouse leave.");
    crossing.xcrossing.mode = NotifyUngrab;
    native.send(crossing, LeaveWindowMask);
    native.frame();
    require(!mouse.inside && findEvent(EventType::MouseLeft), "Mouse leave after pointer release was lost.");
#endif
}

#ifndef _WIN32
void remappedModifiers(NativeInput& native)
{
    const auto check = [&](unsigned int mask, bool alt, bool super) {
        native.key(XK_a, true, false, mask);
        native.frame();
        const auto* press = findEvent(EventType::KeyPressed, Key::A);
        require(press && press->modifiers.alt == alt && press->modifiers.super == super,
            "Incorrect Alt/Super state on an ordinary key after XKB remapping.");
        native.key(XK_a, false);
        native.frame();
    };
    check(Mod1Mask, true, false);
    check(Mod4Mask, false, true);
    check(Mod3Mask, false, true);
    check(Mod5Mask, true, false);
}
#endif

void text(NativeInput& native)
{
#ifdef _WIN32
    native.send(WM_CHAR, 0x416, 1);
    native.send(WM_CHAR, 0xd83d, 1);
    native.send(WM_CHAR, 0xde00, 1);
    native.send(WM_UNICHAR, 0x1f642);
    native.frame();
    if (Platform::input().text() != u8"Ж😀🙂") {
        std::cerr << "Text bytes (focus=" << Platform::input().focused() << "):";
        for (char byte : Platform::input().text()) { std::cerr << ' ' << static_cast<unsigned int>(static_cast<unsigned char>(byte)); }
        std::cerr << '\n';
    }
    require(Platform::input().text() == u8"Ж😀🙂", "UTF-16/UTF-32 conversion failed.");
    require(SendMessageW(native.window, WM_UNICHAR, UNICODE_NOCHAR, 0) == TRUE, "WM_UNICHAR support query failed.");
    native.send(WM_CHAR, 0xd800, 1);
    native.send(WM_CHAR, 'a', 1);
    native.send(WM_CHAR, 0xdc00, 1);
    native.frame();
    require(Platform::input().text() == u8"\ufffda\ufffd", "Invalid UTF-16 was not replaced.");
    native.send(WM_CHAR, 0x65e5, 1);
    native.send(WM_UNICHAR, 0x110000);
    native.send(WM_CHAR, 0xd800, 1);
    native.send(WM_UNICHAR, 'z');
    native.frame();
    require(Platform::input().text() == u8"日\ufffd\ufffdz", "Invalid scalar/mixed text messages were not handled.");
    native.send(WM_CHAR, 'x', 3);
    native.send(WM_CHAR, '\r', 1);
    native.send(WM_CHAR, '\t', 1);
    native.frame();
    require(Platform::input().text() == "xxx", "Character repeat/control handling failed.");
    native.send(WM_UNICHAR, 'x', 3);
    native.send(WM_UNICHAR, 0x1f642, 2);
    native.frame();
    require(Platform::input().text() == u8"xxx🙂🙂", "WM_UNICHAR repeat count was ignored.");
    native.send(WM_CHAR, 0xd800, 1);
    native.frame();
    native.focus(false);
    native.frame();
    native.focus(true);
    native.send(WM_CHAR, 'a', 1);
    native.frame();
    require(Platform::input().text() == "a", "Focus loss retained an incomplete surrogate.");
#else
    filterNextKey = true;
    native.key(XK_a, true);
    native.frame();
    require(!filterNextKey && Platform::isKeyPressed(Key::A) && Platform::input().text().empty(),
        "XIM filtering lost the physical transition or leaked uncommitted text.");
    native.key(XK_a, false);
    native.frame();
    pendingCommit = u8"Ж😀🙂日本語" + std::string(300, 'x');
    commitArmed = true;
    native.key(XK_a, true);
    native.key(XK_a, false);
    native.frame();
    require(Platform::input().text() == pendingCommit && !commitArmed, "XIM Unicode/overflow commit was lost.");
    pendingCommit = u8"Подтверждённый текст";
    commitArmed = true;
    XEvent committed = {};
    committed.xkey.type = KeyPress;
    committed.xkey.keycode = 0;
    native.send(committed, KeyPressMask);
    native.frame();
    require(!commitArmed && Platform::input().text() == pendingCommit,
        "XIM keycode zero did not deliver committed text.");
    require(!findEvent(EventType::KeyPressed) && !findEvent(EventType::KeyReleased),
        "XIM commit became a physical key transition.");
    native.key(XK_a, true);
    native.key(XK_a, false);
    native.frame();
    require(Platform::input().text() == "a", "Native XIM lookup did not produce text.");
    native.key(XK_Return, true);
    native.key(XK_Return, false);
    native.frame();
    require(Platform::input().text().empty(), "Control characters became text.");
#endif
    native.frame();
    require(Platform::input().text().empty(), "Text did not expire.");
}

#ifdef _WIN32
void lockStates(NativeInput& native)
{
    // SetKeyboardState меняет только таблицу потока теста, не системные индикаторы.
    BYTE keys[256] = {};
    require(GetKeyboardState(keys) != FALSE, "Could not read keyboard state.");
    const auto toggle = [&](int key) {
        keys[key] ^= 1;
        require(SetKeyboardState(keys) != FALSE, "Could not change thread keyboard state.");
    };
    const auto checkChange = [&]() {
        const auto& events = Platform::events();
        require(std::count_if(events.begin(), events.end(), [](const auto& event) {
            return event.type == EventType::LockStateChanged;
        }) == 1, "Expected exactly one lock change.");
        const auto& changed = findEvent(EventType::LockStateChanged)->modifiers;
        const auto& current = Platform::input().modifiers();
        require(changed.capsLock == ((keys[VK_CAPITAL] & 1) != 0)
            && changed.numLock == ((keys[VK_NUMLOCK] & 1) != 0)
            && current.capsLock == changed.capsLock && current.numLock == changed.numLock,
            "Lock notification and input snapshot must match Windows.");
    };

    toggle(VK_CAPITAL);
    native.key(VK_CAPITAL, true);
    native.frame();
    checkChange();
    native.key(VK_CAPITAL, true, true);
    native.key(VK_CAPITAL, false);
    native.frame();
    require(!findEvent(EventType::LockStateChanged), "Repeat or release duplicated a lock event.");

    toggle(VK_NUMLOCK);
    native.frame();
    checkChange();
    native.focus(false);
    toggle(VK_CAPITAL);
    toggle(VK_NUMLOCK);
    native.frame();
    require(!findEvent(EventType::LockStateChanged), "Unfocused window published lock changes.");
    native.focus(true);
    native.frame();
    checkChange();
    native.frame();
    require(!findEvent(EventType::LockStateChanged), "Unchanged locks produced another notification.");
}
#else
void lockStates(NativeInput& native)
{
    const auto notify = [&](unsigned int modifiers) {
        XEvent event = {};
        event.xclient.type = ClientMessage;
        event.xclient.message_type = XInternAtom(native.display, "ENGINE_TEST_LOCK_STATE", False);
        event.xclient.format = 32;
        event.xclient.data.l[0] = static_cast<long>(modifiers);
        native.send(event, NoEventMask);
        native.frame();
    };
    const unsigned int numLock = XkbKeysymToModifiers(native.display, XK_Num_Lock);
    require(numLock != 0, "NumLock mask is unavailable.");
    notify(0);
    // Сама физическая клавиша не определяет действие XKB: она могла быть переназначена.
    native.key(XK_Caps_Lock, true);
    native.key(XK_Caps_Lock, false);
    native.frame();
    require(!Platform::input().modifiers().capsLock, "Physical CapsLock fabricated a lock change.");
    notify(LockMask);
    require(Platform::input().modifiers().capsLock && !Platform::input().modifiers().numLock,
        "XKB CapsLock notification was lost.");
    // Снятие блокировки приходит после отпускания, отдельным уведомлением.
    native.key(XK_Caps_Lock, true);
    native.key(XK_Caps_Lock, false);
    native.frame();
    require(Platform::input().modifiers().capsLock, "CapsLock changed before XKB notification.");
    notify(numLock);
    const auto* changed = findEvent(EventType::LockStateChanged);
    require(changed && !changed->modifiers.capsLock && changed->modifiers.numLock
        && !Platform::input().modifiers().capsLock && Platform::input().modifiers().numLock,
        "XKB unlock/NumLock state was not published.");
    native.motion(50, 50);
    native.frame();
    require(Platform::input().modifiers().numLock, "Mouse state overwrote XKB lock state.");
    notify(0);
    require(!Platform::input().modifiers().numLock, "NumLock release notification was lost.");
    XkbStateRec actual = {};
    require(XkbGetState(native.display, XkbUseCoreKbd, &actual) == Success, "Could not read keyboard locks.");
    notify(actual.locked_mods);
}
#endif

void windowEvents(NativeInput& native)
{
    constexpr int ResizedWidth = 450;
    constexpr int ResizedHeight = 320;
    constexpr auto ResizeTimeout = std::chrono::milliseconds(500);
    constexpr auto ResizePollInterval = std::chrono::milliseconds(10);
#ifdef _WIN32
    SendMessageW(native.window, WM_SIZE, SIZE_RESTORED, MAKELPARAM(ResizedWidth, ResizedHeight));
#else
    XResizeWindow(native.display, native.window, ResizedWidth, ResizedHeight);
#endif
    // Изменение размера оконным менеджером асинхронно относительно соединения теста.
    const auto deadline = std::chrono::steady_clock::now() + ResizeTimeout;
    bool resized = false;
    int lastWidth = 0;
    int lastHeight = 0;
    do {
        native.frame();
        for (const auto& event : Platform::events()) {
            if (event.type == EventType::WindowResized) {
                lastWidth = event.width;
                lastHeight = event.height;
                resized = resized || (event.width == ResizedWidth && event.height == ResizedHeight);
            }
        }
        if (resized) {
            break;
        }
        std::this_thread::sleep_for(ResizePollInterval);
    } while (std::chrono::steady_clock::now() < deadline);
    if (!resized) {
        std::cerr << "Resize event timeout: expected=" << ResizedWidth << 'x' << ResizedHeight
            << " last event=" << lastWidth << 'x' << lastHeight << '\n';
    }
    require(resized, "Resize event payload was lost.");
#ifdef _WIN32
    native.send(WM_SIZE, SIZE_MINIMIZED, 0);
#else
    const Atom state = XInternAtom(native.display, "WM_STATE", False);
    const long minimized[] = { IconicState, None };
    XChangeProperty(native.display, native.window, state, state, 32, PropModeReplace,
        reinterpret_cast<const unsigned char*>(minimized), 2);
#endif
    native.frame();
    require(findEvent(EventType::WindowMinimized), "Minimize event was lost.");
#ifdef _WIN32
    native.send(WM_SIZE, SIZE_RESTORED, MAKELPARAM(ResizedWidth, ResizedHeight));
#else
    const long restored[] = { NormalState, None };
    XChangeProperty(native.display, native.window, state, state, 32, PropModeReplace,
        reinterpret_cast<const unsigned char*>(restored), 2);
#endif
    native.frame();
    require(findEvent(EventType::WindowRestored), "Restore event was lost.");
#ifdef _WIN32
    native.send(WM_CLOSE);
#else
    XEvent close = {};
    close.xclient.type = ClientMessage;
    close.xclient.message_type = XInternAtom(native.display, "WM_PROTOCOLS", False);
    close.xclient.format = 32;
    close.xclient.data.l[0] = static_cast<long>(XInternAtom(native.display, "WM_DELETE_WINDOW", False));
    native.send(close, NoEventMask);
#endif
    native.frame();
    require(findEvent(EventType::CloseRequested) && Platform::isCloseRequested(), "Close request event was lost.");
    require(!findEvent(EventType::WindowDestroyed), "Close request destroyed the window automatically.");
#ifdef _WIN32
    require(DestroyWindow(native.window) != FALSE, "External window destruction failed.");
#else
    XDestroyWindow(native.display, native.window);
#endif
    native.frame();
    require(findEvent(EventType::WindowDestroyed) && !Platform::input().focused(), "Window destruction event was lost.");
    native.frame();
    require(Platform::events().empty(), "Destroyed window retained old input events.");
}
}

int main(int argc, char** argv)
{
#ifdef _WIN32
    (void)argc;
    (void)argv;
#else
    legacyRepeat = argc > 1 && std::string(argv[1]) == "legacy-repeat";
#endif
#ifndef _WIN32
    if (!std::getenv("DISPLAY")) {
        std::cout << "Native input tests require an X11 display.\n";
        return 77;
    }
#endif
    Platform::Error failure;
    try {
        require(Platform::events().empty() && !Platform::isKeyDown(Key::A), "Input exists before initialization.");
        Platform::WindowOptions options;
        options.title = "Engine input test";
        options.width = 400;
        options.height = 300;
        if (!Platform::initialize(options, failure)) {
            PlatformTest::reportError(failure);
            throw std::runtime_error("Initialization failed.");
        }
        {
            NativeInput native;
#ifndef _WIN32
            // XDestroyWindow завершится на сервере до следующих запросов этого соединения.
            const Window disappeared = XCreateSimpleWindow(native.display, DefaultRootWindow(native.display),
                0, 0, 1, 1, 0, 0, 0);
            XDestroyWindow(native.display, disappeared);
            require(native.findWindow(disappeared, options.title.c_str()) == None,
                "Destroyed window was not skipped during lookup.");
            const std::string unicodeTitle = u8"Engine input test — Проверка";
            Platform::Error titleError;
            require(PlatformTest::checkOperation(Platform::setWindowTitle(unicodeTitle, titleError), titleError),
                "Could not set Unicode test title.");
            require(native.findWindow(DefaultRootWindow(native.display), unicodeTitle.c_str()) == native.window,
                "Test window not found by its UTF-8 title.");
            require(native.findWindow(DefaultRootWindow(native.display), options.title.c_str()) == None,
                "Window lookup matched the previous title.");
            require(PlatformTest::checkOperation(Platform::setWindowTitle(options.title, titleError), titleError),
                "Could not restore test title.");
#endif
            keyboard(native);
#ifndef _WIN32
            remappedModifiers(native);
#endif
            lockStates(native);
#ifndef _WIN32
            lockStateFailure(native);
#endif
            mouse(native);
            text(native);
            windowEvents(native);
        }
        Platform::shutdown(failure);
        require(failure.operation.empty(), "Shutdown failed.");
        require(Platform::events().empty() && Platform::input().text().empty()
            && !Platform::input().focused() && !Platform::isKeyDown(Key::A), "Shutdown retained input.");
        require(Platform::initialize(options, failure), "Reinitialization failed.");
        require(!Platform::isKeyDown(Key::A), "Reinitialization retained held keys.");
        Platform::shutdown(failure);
        require(failure.operation.empty(), "Second shutdown failed.");
        std::cout << "Native input checks passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        Platform::shutdown(failure);
        PlatformTest::reportError(failure);
        return 1;
    }
}
