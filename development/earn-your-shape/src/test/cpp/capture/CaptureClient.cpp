// Capture only the client area of the owned Autotest SE process. The caller
// supplies its original FILETIME, full executable path and a fresh PNG path.
// This is a window capture for illustrations. It has no render-frame fence.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace winrt;
using winrt::Windows::Graphics::SizeInt32;
namespace graphics = winrt::Windows::Graphics::DirectX;
using namespace winrt::Windows::Graphics::Capture;
using namespace winrt::Windows::Graphics::Imaging;
using namespace winrt::Windows::Storage;
namespace fs = std::filesystem;

namespace {
struct Window {
    DWORD pid;
    HWND handle{};
    unsigned count{};
};

void require(bool ok, const char* reason)
{
    if (!ok) throw std::runtime_error(reason);
}

BOOL CALLBACK collect(HWND hwnd, LPARAM param)
{
    auto& target = *reinterpret_cast<Window*>(param);
    DWORD pid{};
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != target.pid || !IsWindowVisible(hwnd) || IsIconic(hwnd) || GetWindow(hwnd, GW_OWNER)) return TRUE;
    RECT client{};
    if (GetClientRect(hwnd, &client) && client.right >= 960 && client.bottom >= 540) {
        target.handle = hwnd;
        ++target.count;
    }
    return TRUE;
}

BitmapBounds clientArea(HWND window, SizeInt32 size, bool full)
{
    RECT client{}, surface{};
    POINT origin{};
    require(GetClientRect(window, &client) && ClientToScreen(window, &origin), "client bounds unavailable");
    const auto matches = [&] {
        return surface.right - surface.left == size.Width && surface.bottom - surface.top == size.Height;
    };
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &surface, sizeof(surface))) || !matches())
        require(GetWindowRect(window, &surface) && matches(), "ambiguous window frame");
    const auto x = origin.x - surface.left, y = origin.y - surface.top;
    require(x >= 0 && y >= 0 && x + client.right <= size.Width && y + client.bottom <= size.Height,
        "client area outside window");
    if (full)
        return {static_cast<unsigned>(x), static_cast<unsigned>(y),
            static_cast<unsigned>(client.right), static_cast<unsigned>(client.bottom)};
    // The same central 4:5 viewport for every state, without desktop borders
    // or corner counters. Keep one client pixel per output pixel.
    const auto unit = (client.bottom - 8) / 5;
    const auto width = 4 * unit, height = 5 * unit;
    require(unit > 0 && width < client.right, "client too narrow for a portrait");
    return {static_cast<unsigned>(x + (client.right - width) / 2),
        static_cast<unsigned>(y + (client.bottom - height) / 2),
        static_cast<unsigned>(width), static_cast<unsigned>(height)};
}
} // namespace

int wmain(int argc, wchar_t** argv) try {
    init_apartment(apartment_type::multi_threaded);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const bool full = argc == 6 && std::wstring_view(argv[5]) == L"--full-client";
    require((argc == 5 || full) && GraphicsCaptureSession::IsSupported(),
        "expected pid birth game.exe output.png [--full-client]");
    Window target{std::stoul(argv[1])};
    const auto birth = std::stoull(argv[2]);
    const auto game = fs::canonical(argv[3]);
    const auto dest = fs::absolute(argv[4]);
    require(!_wcsicmp(game.filename().c_str(), L"SkyrimSE.exe"), "only Skyrim SE supported");
    require(dest.extension() == L".png" && !fs::exists(dest) && fs::is_directory(dest.parent_path()), "new file only");
    winrt::handle process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, target.pid)};
    require(bool(process), "process not ready");
    wchar_t image[32768];
    DWORD length = 32768;
    FILETIME start{}, end{}, kernel{}, user{};
    require(QueryFullProcessImageNameW(process.get(), 0, image, &length) && !_wcsicmp(image, game.c_str()) &&
        GetProcessTimes(process.get(), &start, &end, &kernel, &user) &&
        ((static_cast<uint64_t>(start.dwHighDateTime) << 32) | start.dwLowDateTime) == birth, "wrong game");
    EnumWindows(collect, reinterpret_cast<LPARAM>(&target));
    require(target.count == 1, "no unique visible game window");
    auto interop = get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    GraphicsCaptureItem item{nullptr};
    check_hresult(interop->CreateForWindow(target.handle, guid_of<GraphicsCaptureItem>(), put_abi(item)));
    const auto size = item.Size();
    require(size.Width >= 960 && size.Height >= 540 && size.Width <= 8192 && size.Height <= 8192, "invalid capture area");
    const auto area = clientArea(target.handle, size, full);
    com_ptr<ID3D11Device> d3d;
    check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        nullptr, 0, D3D11_SDK_VERSION, d3d.put(), nullptr, nullptr));
    com_ptr<::IInspectable> device;
    check_hresult(CreateDirect3D11DeviceFromDXGIDevice(d3d.as<IDXGIDevice>().get(), device.put()));
    auto pool = Direct3D11CaptureFramePool::CreateFreeThreaded(device.as<graphics::Direct3D11::IDirect3DDevice>(),
        graphics::DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, size);
    auto session = pool.CreateCaptureSession(item);
    session.IsCursorCaptureEnabled(false);
    session.StartCapture();
    const auto deadline = GetTickCount64() + 2100;
    Direct3D11CaptureFrame frame{nullptr};
    do {
        Sleep(16);
        frame = pool.TryGetNextFrame();
    } while (!frame && GetTickCount64() < deadline);
    require(frame && frame.ContentSize() == size, "missed frame or size changed");
    const auto pixels = SoftwareBitmap::CreateCopyFromSurfaceAsync(frame.Surface(), BitmapAlphaMode::Ignore).get();
    frame.Close();
    session.Close();
    pool.Close();
    DWORD still{};
    require(GetWindowThreadProcessId(target.handle, &still) && still == target.pid &&
        WaitForSingleObject(process.get(), 0) == WAIT_TIMEOUT && clientArea(target.handle, size, full) == area,
        "window changed during capture");
    auto folder = StorageFolder::GetFolderFromPathAsync(dest.parent_path().c_str()).get();
    auto file = folder.CreateFileAsync(dest.filename().c_str(), CreationCollisionOption::FailIfExists).get();
    auto stream = file.OpenAsync(FileAccessMode::ReadWrite).get();
    auto encoder = BitmapEncoder::CreateAsync(BitmapEncoder::PngEncoderId(), stream).get();
    encoder.SetSoftwareBitmap(pixels);
    encoder.BitmapTransform().Bounds(area);
    encoder.FlushAsync().get();
    stream.Close();
    std::cout << area.Width << "x" << area.Height << " captured" << std::endl;
    return 0;
} catch (const winrt::hresult_error& error) {
    std::wcerr << error.message().c_str() << std::endl;
    return 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << std::endl;
    return 1;
}
