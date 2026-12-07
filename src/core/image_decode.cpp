// GENERIC (Windows). See image_decode.h.
#include "image_decode.h"

#include "log.h"

#include <windows.h>
#include <wincodec.h>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace shvi::imgdec {
namespace {

enum class Slot { Queued, Ready, Taken, Failed };
struct Entry {
    Slot slot = Slot::Queued;
    Pixels px;
};

struct Worker {
    std::mutex mu;
    std::condition_variable cv;
    std::deque<std::string> queue;
    std::unordered_map<std::string, Entry> entries;
    bool started = false;
};

Worker& W() {
    static Worker* w = new Worker;  // lives as long as the process: the thread never stops
    return *w;
}

template <class T>
void Release(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

bool Decode(IWICImagingFactory* f, const std::string& utf8, Pixels* out) {
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    if (n <= 0) return false;
    std::wstring path(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, path.data(), n);
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICBitmapScaler* scaler = nullptr;
    IWICFormatConverter* conv = nullptr;
    bool ok = false;
    do {
        if (FAILED(f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) break;
        if (FAILED(dec->GetFrame(0, &frame))) break;
        UINT w = 0, h = 0;
        if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || w > 16384 || h > 16384) break;
        IWICBitmapSource* src = frame;
        if (w > kMaxSide || h > kMaxSide) {
            const double s = static_cast<double>(kMaxSide) / static_cast<double>(w > h ? w : h);
            UINT sw = static_cast<UINT>(w * s + 0.5), sh = static_cast<UINT>(h * s + 0.5);
            sw = sw ? sw : 1;
            sh = sh ? sh : 1;
            if (FAILED(f->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(frame, sw, sh, WICBitmapInterpolationModeFant))) break;
            src = scaler;
            w = sw;
            h = sh;
        }
        if (FAILED(f->CreateFormatConverter(&conv)) ||
            FAILED(conv->Initialize(src, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
            break;
        out->w = w;
        out->h = h;
        out->rgba.resize(static_cast<std::size_t>(w) * h * 4);
        if (FAILED(conv->CopyPixels(nullptr, w * 4, static_cast<UINT>(out->rgba.size()), out->rgba.data()))) break;
        ok = true;
    } while (false);
    Release(conv);
    Release(scaler);
    Release(frame);
    Release(dec);
    if (!ok) *out = Pixels{};
    return ok;
}

void Run() {
    Worker& w = W();
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWICImagingFactory* f = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)))) {
        SHVI_LOG("images: Windows Imaging Component unavailable; menu pictures off");
        f = nullptr;
    }
    for (;;) {
        std::string path;
        {
            std::unique_lock<std::mutex> lock(w.mu);
            w.cv.wait(lock, [&] { return !w.queue.empty(); });
            path = std::move(w.queue.front());
            w.queue.pop_front();
        }
        Pixels px;
        const bool ok = f && Decode(f, path, &px);
        if (!ok) SHVI_LOG("images: could not read %s", path.c_str());
        std::lock_guard<std::mutex> lock(w.mu);
        Entry& e = w.entries[path];
        e.slot = ok ? Slot::Ready : Slot::Failed;
        e.px = std::move(px);
    }
    // not reached; kept for symmetry
    // f->Release(); if (SUCCEEDED(co)) CoUninitialize();
    (void)co;
}

}  // namespace

State Request(const std::string& utf8Path, Pixels* out) {
    Worker& w = W();
    std::lock_guard<std::mutex> lock(w.mu);
    if (!w.started) {
        w.started = true;
        std::thread(Run).detach();
    }
    auto it = w.entries.find(utf8Path);
    if (it == w.entries.end() || it->second.slot == Slot::Taken) {
        w.entries[utf8Path].slot = Slot::Queued;
        w.queue.push_back(utf8Path);
        w.cv.notify_one();
        return State::Pending;
    }
    switch (it->second.slot) {
        case Slot::Ready:
            *out = std::move(it->second.px);
            it->second.px = Pixels{};
            it->second.slot = Slot::Taken;
            return State::Ready;
        case Slot::Failed: return State::Failed;
        default: return State::Pending;
    }
}

}  // namespace shvi::imgdec
